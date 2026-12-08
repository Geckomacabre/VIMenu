// VX Overlay: VX Patrol v0.1 - a police role-play add-on for the VIctory host (our own design and code, clean room).
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Included once by vx_overlay.cpp after trainer_menu.hpp (uses its channel, player state, spawner and helpers).
// Off unless the settings' [VXPolice] Enabled=1 (ReShade.ini; vimenu.ini in the .asi).
//
// The loop (v0.1): go on duty (wanted off, service pistol + stun gun, a police car), get a "reckless driver" call
// (an ambient car with a driver nearby, made to drive fast), pull it over (or any car in front of you), check ID and
// plate, warn / cite / release, or order the driver out and arrest (hands up, cuff, follow, back seat, book in).
// Some drivers flee: a pursuit that ends in a stop on foot, an arrest, or an escape.
//
// Every native goes through the trainer channel, one call at a time per chain (runner), results read a frame later.
// Argument shapes come from the game's own script calls, quoted at each call. The calls
// marked PROBE have shapes guessed from too few call sites: they run only with the menu's Experimental switch on.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <deque>
#include <iterator>
#include <functional>
#include <string>
#include <vector>
#include "police_data.hpp"

namespace vx::police {

using trainer::f32;
using trainer::as_f32;
using trainer::find;
using trainer::g_ch;
using trainer::g_me;
using trainer::pack;
using trainer::unpack;
using trainer::vec;
using args_t = std::vector<uint64_t>;

// ---------------------------------------------------------------- small helpers

struct ent {
    uint64_t h[2] = {0, 0};
    bool ok() const { return (h[0] | h[1]) != 0; }
    void set(const uint64_t *r) { h[0] = r[0]; h[1] = r[1]; }
    void clear() { h[0] = h[1] = 0; }
    bool operator==(const ent &o) const { return h[0] == o.h[0] && h[1] == o.h[1]; }
};

inline args_t E(const ent &e) { return {e.h[0], e.h[1]}; }
inline args_t EE(const ent &a, const ent &b) { return {a.h[0], a.h[1], b.h[0], b.h[1]}; }
inline uint64_t i32(int v) { return static_cast<uint64_t>(static_cast<int64_t>(v)); }
inline args_t E_or_none(const ent &e) { return e.ok() ? E(e) : args_t{}; }
inline ent me() { ent e; e.h[0] = g_me.ped[0]; e.h[1] = g_me.ped[1]; return e; }
inline ent my_car() { ent e; e.h[0] = g_me.veh[0]; e.h[1] = g_me.veh[1]; return e; }
inline float dist(vec a, vec b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z)); }
inline float dist2d(vec a, vec b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y)); }
// The game's heading: degrees, 0 = north (+y), counter-clockwise (as GTA's scripts use it).
inline vec ahead(vec p, float heading_deg, float d) {
    const float r = heading_deg * 3.14159265f / 180.0f;
    return {p.x - std::sin(r) * d, p.y + std::cos(r) * d, p.z};
}

// A small seeded random source (per persona: the entity handle; for rolls: the tick count).
struct rng {
    uint64_t s;
    explicit rng(uint64_t seed) : s(seed ? seed : 0x9E3779B97F4A7C15ull) {}
    uint32_t next() { s ^= s << 13; s ^= s >> 7; s ^= s << 17; return static_cast<uint32_t>(s >> 11); }
    int range(int lo, int hi) { return lo + static_cast<int>(next() % static_cast<uint32_t>(hi - lo + 1)); }
    bool chance(int pct) { return range(1, 100) <= pct; }
};
inline rng g_roll(GetTickCount64());

// ---------------------------------------------------------------- one chain of calls, run in order

struct step {
    const nat::native *n = nullptr;
    std::function<args_t()> args;
    std::function<void(bool ok, const uint64_t *r)> done; // may be empty
    DWORD wait_ms = 0;                                    // a pause before this step (n may be null: a pure wait)
};

struct runner {
    std::deque<step> q;
    int slot = -1;
    DWORD not_before = 0;
    bool started = false;

    void add(const nat::native *n, std::function<args_t()> a, std::function<void(bool, const uint64_t *)> d = {}, DWORD wait = 0) {
        q.push_back({n, std::move(a), std::move(d), wait});
    }
    void call(const nat::native *n, args_t a) { add(n, [a] { return a; }); }
    void wait(DWORD ms, std::function<void()> then = {}) {
        add(nullptr, {}, [then](bool, const uint64_t *) { if (then) then(); }, ms);
    }
    void then(std::function<void()> f) { add(nullptr, {}, [f](bool, const uint64_t *) { f(); }); }
    bool busy() const { return slot >= 0 || !q.empty(); }
    void cancel() {
        q.clear();
        if (slot >= 0) { g_ch.free(slot); slot = -1; }
        started = false;
    }
    void tick() {
        for (int guard = 0; guard < 4; ++guard) {
            if (slot >= 0) {
                const uint32_t st = g_ch.state(slot);
                if (st != tr::DONE && st != tr::FAILED)
                    return;
                uint64_t r[tr::rets];
                std::memcpy(r, g_ch.rets(slot), sizeof(r));
                g_ch.free(slot);
                slot = -1;
                step s = std::move(q.front());
                q.pop_front();
                started = false;
                if (s.done) s.done(st == tr::DONE, r);
                continue;
            }
            if (q.empty())
                return;
            step &s = q.front();
            const DWORD now = GetTickCount();
            if (!started) { started = true; not_before = now + s.wait_ms; }
            if (now < not_before)
                return;
            if (!s.n) {
                step done = std::move(q.front());
                q.pop_front();
                started = false;
                if (done.done) done.done(true, nullptr);
                continue;
            }
            // A step whose arguments came out empty (its entity is gone) is dropped without a call.
            const args_t a = s.args ? s.args() : args_t{};
            if (a.empty() && s.n->argc > 0) {
                q.pop_front();
                started = false;
                continue;
            }
            // No channel or no free slot: post() gives -1 and the step is tried again next frame.
            const int i = g_ch.post(s.n, a);
            if (i < 0)
                return;
            slot = i;
            return;
        }
    }
};

// ---------------------------------------------------------------- natives used (one place, so a probe can fix a shape)

struct natives_t {
    const nat::native *ped_id, *coords, *heading, *model, *dead, *exists, *in_any_vehicle;
    const nat::native *max_wanted, *clear_wanted, *closest_vehicle, *driver, *seat_ped, *mission, *ped_no_longer, *veh_no_longer;
    const nat::native *wander, *flee, *leave_any, *enter, *warp_in, *keep_task, *block_events, *stand_still, *face;
    const nat::native *hands_up, *cuff, *uncuff, *is_cuffed, *enable_cuffs, *group_index, *group_member, *remove_from_group;
    const nat::native *halt, *stop_halt, *temp_action, *stopped, *blip_coords, *blip_set_coords, *remove_blip, *node_heading;
    const nat::native *delete_vehicle, *is_shooting;
    const nat::native *aim_at, *delete_ped, *rel_hash_get, *rel_hash_set, *rel_between, *disable_wanted, *chase, *street;
    void load() {
        ped_id = find("PLAYER_PED_ID"); coords = find("GET_ENTITY_COORDS"); heading = find("GET_ENTITY_HEADING");
        model = find("GET_ENTITY_MODEL"); dead = find("IS_ENTITY_DEAD"); exists = find("DOES_ENTITY_EXIST");
        in_any_vehicle = find("IS_PED_IN_ANY_VEHICLE");
        max_wanted = find("SET_MAX_WANTED_LEVEL"); clear_wanted = find("CLEAR_PLAYER_WANTED_LEVEL");
        closest_vehicle = find("GET_CLOSEST_VEHICLE"); driver = find("GET_DRIVER_OF_VEHICLE");
        seat_ped = find("GET_PED_IN_VEHICLE_SEAT"); mission = find("SET_ENTITY_AS_MISSION_ENTITY");
        ped_no_longer = find("SET_PED_AS_NO_LONGER_NEEDED"); veh_no_longer = find("SET_VEHICLE_AS_NO_LONGER_NEEDED");
        wander = find("TASK_VEHICLE_DRIVE_WANDER"); flee = find("TASK_FLEE_PED"); leave_any = find("TASK_LEAVE_ANY_VEHICLE");
        enter = find("TASK_ENTER_VEHICLE"); warp_in = find("SET_PED_INTO_VEHICLE"); keep_task = find("SET_PED_KEEP_TASK");
        block_events = find("TASK_SET_BLOCKING_OF_NON_TEMPORARY_EVENTS"); stand_still = find("TASK_STAND_STILL");
        face = find("TASK_TURN_PED_TO_FACE_ENTITY"); hands_up = find("TASK_HANDS_UP"); cuff = find("_CUFF_PED");
        uncuff = find("UNCUFF_PED"); is_cuffed = find("IS_PED_CUFFED"); enable_cuffs = find("SET_ENABLE_HANDCUFFS");
        group_index = find("GET_PED_GROUP_INDEX"); group_member = find("SET_PED_AS_GROUP_MEMBER");
        remove_from_group = find("REMOVE_PED_FROM_GROUP"); halt = find("BRING_VEHICLE_TO_HALT");
        stop_halt = find("STOP_BRINGING_VEHICLE_TO_HALT"); temp_action = find("TASK_VEHICLE_TEMP_ACTION");
        stopped = find("IS_VEHICLE_STOPPED"); blip_coords = find("BLIP_ADD_FOR_COORDS"); blip_set_coords = find("SET_BLIP_COORDS");
        remove_blip = find("REMOVE_BLIP"); node_heading = find("GET_CLOSEST_VEHICLE_NODE_WITH_HEADING");
        aim_at = find("GET_ENTITY_PLAYER_IS_FREE_AIMING_AT"); delete_ped = find("DELETE_PED");
        delete_vehicle = find("DELETE_VEHICLE"); is_shooting = find("IS_PED_SHOOTING");
        rel_hash_get = find("GET_PED_RELATIONSHIP_GROUP_HASH"); rel_hash_set = find("SET_PED_RELATIONSHIP_GROUP_HASH");
        rel_between = find("SET_RELATIONSHIP_BETWEEN_GROUPS"); disable_wanted = find("_SET_DISABLE_PLAYER_WANTED_LEVEL");
        chase = find("TASK_VEHICLE_CHASE"); street = find("GET_STREET_NAME_AT_COORD");
    }
};
inline natives_t N;
inline bool g_natives_loaded = false;

// Values from the game's scripts.
constexpr uint32_t blip_style_default = 0x1857A152;   // BLIP_ADD_FOR_COORDS(0x1857A152, pos) - 38 script calls
constexpr uint32_t drive_style_normal = 0x104083;     // TASK_VEHICLE_DRIVE_WANDER(..., 35.0, 0x104083, 0)
constexpr uint32_t drive_style_fast = 0x104087;       // TASK_VEHICLE_DRIVE_WANDER(..., 60.0, 0x104087, 0)
constexpr uint32_t weapon_service_pistol = 0x63701876; // WEAPONSPEC "Service Pistol" (weapons.hpp)
constexpr uint32_t weapon_stun_gun = 0xF591E1D5;       // WEAPONSPEC_SPECIAL_STUNGUN_DEFAULT
constexpr int seat_driver = -1, seat_rear_left = 1;
// Relationship groups: joaat("COP") 0xA49E591C and joaat("PLAYER") 0x6F0783F5, both used by the scripts'
// SET_RELATIONSHIP_BETWEEN_GROUPS(level, group, group) (levels as in RAGE titles: 1 respect, 3 neutral, 5 hate).
constexpr uint32_t group_cop = 0xA49E591C, group_player = 0x6F0783F5;
constexpr int rel_respect = 1, rel_neutral = 3;

// ---------------------------------------------------------------- settings ([VXPolice] in ReShade.ini)

struct settings_t {
    bool enabled = false;          // the whole add-on (default off: kept out of play/test builds)
    std::string callsign = "1-ADAM-12";
    std::string officer = "J. Reyes";  // the player's name on the radio and the MDT
    int rank = 0;                      // data::ranks
    int vk_mdt = VK_F10;               // the MDT window
    int call_min_s = 180, call_max_s = 360;
    int flee_pct_call = 30, flee_pct_random = 8, surrender_pct = 75;
    int vk_action = VK_F6, vk_call = VK_F7;
    int drive_style_reckless = static_cast<int>(drive_style_fast);
    float reckless_speed = 32.0f;  // m/s
    int closest_vehicle_flags = 70; // PROBE: the one script call passes a variable; 70 is a guess (any car with a driver)
    uint32_t cop_group = 0;        // relationship group to put the player in on duty (0 = leave it; set by the probe)
    vec dropoff = {0, 0, 0};       // book-in point (0 = book anywhere after a short wait)
    bool dropoff_set = false;
};
inline settings_t S;
inline bool g_settings_loaded = false;
inline bool g_dropoff_dirty = false;
inline bool g_mdt = false; // the MDT window (draw_mdt)

inline void load_settings(reshade::api::effect_runtime *rt) {
    g_settings_loaded = true;
    const char *sec = "VXPolice";
    reshade::get_config_value(rt, sec, "Enabled", S.enabled);
    char buf[64] = {};
    size_t n = sizeof(buf) - 1;
    if (reshade::get_config_value(rt, sec, "Callsign", buf, &n) && buf[0]) S.callsign = buf;
    if (S.callsign.size() > 24) S.callsign.resize(24);
    n = sizeof(buf) - 1;
    buf[0] = 0;
    if (reshade::get_config_value(rt, sec, "OfficerName", buf, &n) && buf[0]) S.officer = buf;
    if (S.officer.size() > 40) S.officer.resize(40);
    reshade::get_config_value(rt, sec, "Rank", S.rank);
    if (S.rank < 0 || S.rank >= static_cast<int>(std::size(data::ranks))) S.rank = 0;
    reshade::get_config_value(rt, sec, "MdtKey", S.vk_mdt);
    if (S.vk_mdt < VK_F1 || S.vk_mdt > VK_F24) S.vk_mdt = VK_F10;
    reshade::get_config_value(rt, sec, "CallMinSeconds", S.call_min_s);
    reshade::get_config_value(rt, sec, "CallMaxSeconds", S.call_max_s);
    reshade::get_config_value(rt, sec, "FleePercentCall", S.flee_pct_call);
    reshade::get_config_value(rt, sec, "FleePercentRandom", S.flee_pct_random);
    reshade::get_config_value(rt, sec, "SurrenderPercent", S.surrender_pct);
    reshade::get_config_value(rt, sec, "ActionKey", S.vk_action);
    reshade::get_config_value(rt, sec, "CallKey", S.vk_call);
    reshade::get_config_value(rt, sec, "RecklessDriveStyle", S.drive_style_reckless);
    reshade::get_config_value(rt, sec, "RecklessSpeed", S.reckless_speed);
    reshade::get_config_value(rt, sec, "ClosestVehicleFlags", S.closest_vehicle_flags);
    int g = 0;
    if (reshade::get_config_value(rt, sec, "CopGroup", g)) S.cop_group = static_cast<uint32_t>(g);
    float d[3] = {0, 0, 0};
    if (reshade::get_config_value(rt, sec, "DropoffX", d[0]) && reshade::get_config_value(rt, sec, "DropoffY", d[1]) &&
        reshade::get_config_value(rt, sec, "DropoffZ", d[2])) {
        S.dropoff = {d[0], d[1], d[2]};
        S.dropoff_set = d[0] != 0 || d[1] != 0;
    }
    if (S.call_min_s < 30) S.call_min_s = 30;
    if (S.call_max_s < S.call_min_s) S.call_max_s = S.call_min_s;
    if (S.vk_action < VK_F1 || S.vk_action > VK_F24) S.vk_action = VK_F6;
    if (S.vk_call < VK_F1 || S.vk_call > VK_F24) S.vk_call = VK_F7;
}
inline void save_setting(reshade::api::effect_runtime *rt, const char *key, int v) { reshade::set_config_value(rt, "VXPolice", key, v); }
inline void save_setting(reshade::api::effect_runtime *rt, const char *key, float v) { reshade::set_config_value(rt, "VXPolice", key, v); }

// ---------------------------------------------------------------- the radio box (our dispatch: text)

struct radio_line { std::string text; DWORD at; bool dispatch; };
inline std::deque<radio_line> g_radio;

inline void radio(bool from_dispatch, const char *fmt, ...) {
    char t[320];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(t, sizeof(t), fmt, ap);
    va_end(ap);
    g_radio.push_back({t, GetTickCount(), from_dispatch});
    while (g_radio.size() > 6) g_radio.pop_front();
}

// ---------------------------------------------------------------- personas (ours, generated per entity)

struct persona {
    std::string name, dob, plate;
    uint8_t lic = data::LIC_VALID;
    bool wanted = false;
    const char *warrant = "";
    int priors = 0;
    std::vector<const char *> pockets;
    bool illegal_found = false;
    int citations = 0;
    float bac = 0.0f;      // breath test (0.08 = over the limit)
    int drug = 0;          // data::drug_results
    bool gsr = false;      // gunshot residue (seen shooting, or rolled for armed suspects)
    bool met = false;      // shown in the MDT's People list (stopped, ID checked or arrested this shift)
};

inline persona make_persona(const ent &e) {
    rng r(e.h[0] * 0x9E3779B97F4A7C15ull ^ e.h[1] ^ 0xC0FFEEull);
    persona p;
    p.name = std::string(data::first_names[r.next() % std::size(data::first_names)]) + " " +
             data::last_names[r.next() % std::size(data::last_names)];
    char b[32];
    sprintf_s(b, "%02d/%02d/%04d", r.range(1, 12), r.range(1, 28), r.range(1956, 2006));
    p.dob = b;
    int roll = r.range(1, 100), acc = 0;
    for (int i = 0; i < 4; ++i) { acc += data::licence_odds[i]; if (roll <= acc) { p.lic = static_cast<uint8_t>(i); break; } }
    p.wanted = r.chance(9);
    if (p.wanted) p.warrant = data::warrants[r.next() % std::size(data::warrants)];
    p.priors = r.chance(30) ? r.range(1, 6) : 0;
    for (const auto &it : data::pocket_items)
        if (r.chance(it.odds)) { p.pockets.push_back(it.name); p.illegal_found |= it.illegal; }
    p.bac = r.chance(12) ? static_cast<float>(r.range(4, 22)) / 100.0f : (r.chance(20) ? static_cast<float>(r.range(1, 3)) / 100.0f : 0.0f);
    p.drug = r.chance(10) ? r.range(1, static_cast<int>(std::size(data::drug_results)) - 1) : 0;
    p.gsr = r.chance(4);
    return p;
}

inline std::string make_plate(const ent &v) {
    rng r(v.h[0] * 0xD1B54A32D192ED03ull ^ v.h[1] ^ 0xBEEFull);
    const char *L = "ABCDEFGHJKLMNPRSTUVWXYZ";
    char b[16];
    sprintf_s(b, "%d%c%c%c%d%d%d", r.range(1, 9), L[r.next() % 23], L[r.next() % 23], L[r.next() % 23], r.range(0, 9), r.range(0, 9), r.range(0, 9));
    return b;
}

// Persona cache by entity (so a ped keeps one identity for the session).
struct known { ent e; persona p; };
inline std::vector<known> g_people;
inline persona &person(const ent &e) {
    for (auto &k : g_people) if (k.e == e) return k.p;
    if (g_people.size() > 64) g_people.erase(g_people.begin());
    g_people.push_back({e, make_persona(e)});
    return g_people.back().p;
}

// ---------------------------------------------------------------- the game state we track

enum class phase {
    off,          // off duty
    patrol,       // on duty, nothing going on
    offered,      // a call is offered (accept with the call key)
    responding,   // a call accepted, driving to the suspect
    stopping,     // traffic stop asked, waiting for the car to stop
    stopped,      // car stopped, driver inside: talk at the window
    out_of_car,   // driver ordered out / on foot, held
    pursuit,      // suspect fleeing (car or foot)
    hands_up,     // suspect surrendered, waiting for the cuffs
    cuffed,       // cuffed and following
    in_car,       // in our back seat
};

inline const char *phase_text(phase p) {
    switch (p) {
    case phase::off: return "Off duty";
    case phase::patrol: return "On patrol";
    case phase::offered: return "Call offered";
    case phase::responding: return "Responding";
    case phase::stopping: return "Traffic stop: pulling over";
    case phase::stopped: return "Traffic stop";
    case phase::out_of_car: return "Subject detained";
    case phase::pursuit: return "PURSUIT";
    case phase::hands_up: return "Suspect surrendering";
    case phase::cuffed: return "Suspect in cuffs";
    case phase::in_car: return "Prisoner in transport";
    }
    return "";
}

struct world_t {
    phase ph = phase::off;
    runner run;           // the current chain (duty, stop, arrest...)
    runner aux;           // reads that run beside it (target search, distances)
    ent suspect, sveh;    // the subject and their vehicle
    vec spos;             // the subject's last known position
    bool s_in_vehicle = false;
    bool from_call = false;
    uint64_t blip = 0;    // our map blip (BLIP_ADD_FOR_COORDS); REMOVE_BLIP takes its address
    DWORD next_call = 0, offer_until = 0, phase_since = 0, last_seen = 0, stopped_since = 0, booked_at = 0;
    DWORD next_read = 0;
    std::string call_where;
    int arrests = 0, citations = 0, calls = 0;
    vec node_pos;         // out-params for GET_CLOSEST_VEHICLE_NODE_WITH_HEADING
    float node_pad = 0;
    float node_heading = 0;
    uint64_t release_copy[2] = {0, 0}; // a handle copy for natives that take an address (NO_LONGER_NEEDED, DELETE)
    uint64_t aim_out[2] = {0, 0};
    std::string note;     // last result line for the menu
    std::string vlabel = "vehicle"; // the stopped car's model, from GET_ENTITY_MODEL + the menu's vehicle table
    trainer::spawner car_spawn;
    bool car_given = false;
};
inline world_t W;

inline void set_phase(phase p) { W.ph = p; W.phase_since = GetTickCount(); }

// The shift log (MDT "Shift report") and the vehicles we ran (MDT "Vehicles").
struct plate_run { std::string plate, model, owner; bool stolen; };
inline std::vector<std::string> g_log;
inline std::vector<plate_run> g_plates;
inline void log_event(const char *fmt, ...) {
    char t[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(t, sizeof(t), fmt, ap);
    va_end(ap);
    SYSTEMTIME st;
    GetLocalTime(&st);
    char line[300];
    sprintf_s(line, "%02d:%02d  %s", st.wHour, st.wMinute, t);
    g_log.push_back(line);
    if (g_log.size() > 200) g_log.erase(g_log.begin());
}
// The status the unit shows (idea: FirstResponseMP's unit status).
inline const char *unit_status() {
    switch (W.ph) {
    case phase::off: return "Off Duty";
    case phase::patrol: return "On Duty";
    case phase::offered: return "On Duty";
    case phase::responding: return "Responding";
    default: return "On Call";
    }
}

// ---------------------------------------------------------------- building blocks

inline void blip_at(vec v) {
    if (!N.blip_coords) return;
    // BLIP_ADD_FOR_COORDS(0x1857A152, pos(2)) -> blip (1 slot), as the scripts call it.
    W.run.add(N.blip_coords, [v] { args_t a = {blip_style_default}; pack(a, v); return a; },
              [](bool ok, const uint64_t *r) { if (ok && r) W.blip = r[0]; });
}
inline void blip_move(vec v) {
    if (!W.blip || !N.blip_set_coords) return;
    args_t a = {W.blip};
    pack(a, v);
    g_ch.fire(N.blip_set_coords, a);
}
inline void blip_remove() {
    if (!W.blip || !N.remove_blip) return;
    // REMOVE_BLIP(&blip): the scripts pass the variable's address; the game zeroes it.
    static uint64_t copy;
    copy = W.blip;
    W.blip = 0;
    g_ch.fire(N.remove_blip, {reinterpret_cast<uint64_t>(&copy)});
}

// Let the game take back an entity we marked as a mission entity (scripts: SET_PED_AS_NO_LONGER_NEEDED(&ped)).
inline void let_go(runner &r, const ent &e, bool vehicle) {
    if (!e.ok()) return;
    const nat::native *n = vehicle ? N.veh_no_longer : N.ped_no_longer;
    if (!n) return;
    r.add(n, [e] {
        W.release_copy[0] = e.h[0];
        W.release_copy[1] = e.h[1];
        return args_t{reinterpret_cast<uint64_t>(W.release_copy)};
    });
}

inline void hold_as_mission(runner &r, const ent &e) {
    // SET_ENTITY_AS_MISSION_ENTITY(ent(2), 1, 1): 653 script calls.
    if (N.mission && e.ok()) r.call(N.mission, {e.h[0], e.h[1], 1, 1});
}

// The driver of a vehicle: GET_DRIVER_OF_VEHICLE(veh(2)) -> ped(2) (569 script calls).
inline void read_driver(runner &r, const ent &veh, std::function<void(const ent &)> got) {
    if (!N.driver) return;
    r.add(N.driver, [veh] { return E(veh); }, [got](bool ok, const uint64_t *res) {
        ent d;
        if (ok && res) d.set(res);
        got(d);
    });
}

// The closest vehicle to a point: GET_CLOSEST_VEHICLE(pos(2), radius, model 0 = any, flags) -> vehicle(2) (layout high).
inline void find_vehicle(runner &r, vec at, float radius, std::function<void(const ent &)> got) {
    if (!N.closest_vehicle) return;
    r.add(N.closest_vehicle, [at, radius] {
        args_t a;
        pack(a, at);
        a.push_back(f32(radius));
        a.push_back(0);
        a.push_back(i32(S.closest_vehicle_flags));
        return a;
    }, [got](bool ok, const uint64_t *res) {
        ent v;
        if (ok && res) v.set(res);
        got(v);
    });
}

inline void read_pos(runner &r, const ent &e, std::function<void(bool, vec)> got) {
    r.add(N.coords, [e] { return args_t{e.h[0], e.h[1], 0}; }, [got](bool ok, const uint64_t *res) {
        got(ok && res, ok && res ? unpack(res) : vec{});
    });
}

// TASK_VEHICLE_DRIVE_WANDER(ped(2), veh(2), speed, style, 0) - the scripts' shape (21x with 60.0 / 0x104087).
inline void drive_wander(runner &r, const ent &ped, const ent &veh, float speed, uint32_t style) {
    if (!N.wander) return;
    args_t a = EE(ped, veh);
    a.push_back(f32(speed));
    a.push_back(style);
    a.push_back(0);
    r.call(N.wander, a);
}

// ---------------------------------------------------------------- going on / off duty

inline void give_loadout() {
    if (!g_me.have) return;
    // The menu's give-weapon request (Experimental there: unconfirmed async native).
    g_ch.fire(&trainer::give_weapon_async, trainer::give_weapon_args(g_me.ped, weapon_stun_gun, -1, false));
    g_ch.fire(&trainer::give_weapon_async, trainer::give_weapon_args(g_me.ped, weapon_service_pistol, 120, true));
}

inline void go_on_duty() {
    if (W.ph != phase::off) return;
    set_phase(phase::patrol);
    W.next_call = GetTickCount() + 1000u * static_cast<DWORD>(g_roll.range(S.call_min_s / 3, S.call_min_s));
    if (trainer::g_m.experimental) {
        give_loadout();
        if (!W.car_given && !g_me.in_vehicle) {
            // The duty car as the game makes its police cars: VI has no "police" model, a police car is a base model
            // made with a police population set (trainer::vehicle_request). This set gave the game's own police
            // Lowline and Montagne in the live trace (jurisdiction 0x439D2706, name unknown); the set picks which.
            // Unverified in game: whether this set resolves away from its own jurisdiction.
            W.car_spawn.warp = false;
            W.car_spawn.start_set(trainer::set_police_lowline);
            W.car_given = true;
        }
    }
    // Cops and the player respect each other while on duty (PROBE P2: the off-duty level we put back is a guess).
    if (N.rel_between) {
        g_ch.fire(N.rel_between, {i32(rel_respect), group_cop, group_player});
        g_ch.fire(N.rel_between, {i32(rel_respect), group_player, group_cop});
    }
    // Optionally the player goes into a group of the user's choosing (CopGroup in ReShade.ini; 0 = leave it):
    // SET_PED_RELATIONSHIP_GROUP_HASH(ped(2), hash), 2,535 script calls.
    if (S.cop_group && N.rel_hash_set)
        g_ch.fire(N.rel_hash_set, {g_me.ped[0], g_me.ped[1], S.cop_group});
    // The game's own "no wanted level" switch: _SET_DISABLE_PLAYER_WANTED_LEVEL(ped(2), 1), 59 script calls (the
    // off switch, 0, is not in the scripts: Experimental).
    if (trainer::g_m.experimental && N.disable_wanted)
        g_ch.fire(N.disable_wanted, {g_me.ped[0], g_me.ped[1], 1});
    radio(true, data::radio_on_duty, S.callsign.c_str());
}

inline void end_incident(bool keep_suspect_task);

inline void go_off_duty() {
    if (W.ph == phase::off) return;
    end_incident(false);
    set_phase(phase::off);
    W.car_given = false;
    if (N.rel_between) {
        g_ch.fire(N.rel_between, {i32(rel_neutral), group_cop, group_player});
        g_ch.fire(N.rel_between, {i32(rel_neutral), group_player, group_cop});
    }
    if (trainer::g_m.experimental && N.disable_wanted)
        g_ch.fire(N.disable_wanted, {g_me.ped[0], g_me.ped[1], 0});
    radio(true, data::radio_off_duty, S.callsign.c_str());
}

// ---------------------------------------------------------------- the incident (one subject at a time)

// Lets the subject go back to the game (released, booked, escaped, or off duty).
inline void end_incident(bool keep_suspect_task) {
    W.run.cancel();
    W.aux.cancel();
    blip_remove();
    if (W.suspect.ok() && !keep_suspect_task && N.remove_from_group)
        g_ch.fire(N.remove_from_group, E(W.suspect));
    let_go(W.run, W.suspect, false);
    let_go(W.run, W.sveh, true);
    W.suspect.clear();
    W.sveh.clear();
    W.from_call = false;
    set_phase(W.ph == phase::off ? phase::off : phase::patrol);
    W.next_call = GetTickCount() + 1000u * static_cast<DWORD>(g_roll.range(S.call_min_s, S.call_max_s));
}

// ---- the call: an ambient car with a driver, 120-260 m ahead or around, made to drive fast

inline void offer_call() {
    if (W.run.busy()) return;
    const float hd = g_me.heading + static_cast<float>(g_roll.range(-70, 70));
    const vec around = ahead(g_me.pos, hd, static_cast<float>(g_roll.range(120, 260)));
    find_vehicle(W.run, around, 90.0f, [](const ent &v) {
        if (!v.ok() || v == my_car()) { W.next_call = GetTickCount() + 20000; return; } // nothing there: try again soon
        read_driver(W.run, v, [v](const ent &d) {
            if (!d.ok()) { W.next_call = GetTickCount() + 20000; return; }
            W.sveh = v;
            W.suspect = d;
            W.from_call = true;
            W.s_in_vehicle = true;
            hold_as_mission(W.run, W.suspect);
            hold_as_mission(W.run, W.sveh);
            read_pos(W.run, W.sveh, [](bool ok, vec p) {
                if (!ok) { end_incident(false); return; }
                W.spos = p;
                blip_at(p);
                char where[64];
                sprintf_s(where, "%.0f m %s of you", dist2d(p, g_me.pos),
                          (p.y - g_me.pos.y) > std::fabs(p.x - g_me.pos.x) ? "north" :
                          (g_me.pos.y - p.y) > std::fabs(p.x - g_me.pos.x) ? "south" : (p.x > g_me.pos.x ? "east" : "west"));
                W.call_where = where;
                radio(true, data::radio_call_offer, data::callout_reckless, where);
                W.offer_until = GetTickCount() + 20000;
                set_phase(phase::offered);
            });
        });
    });
}

inline void accept_call() {
    if (W.ph != phase::offered) return;
    radio(false, data::radio_call_taken, S.callsign.c_str());
    radio(true, data::radio_call_ack, S.callsign.c_str());
    ++W.calls;
    log_event("Call: %s, %s", data::callout_reckless, W.call_where.c_str());
    set_phase(phase::responding);
    // The suspect drives off fast (keeps the task when the game would reclaim it).
    drive_wander(W.run, W.suspect, W.sveh, S.reckless_speed, static_cast<uint32_t>(S.drive_style_reckless));
    if (N.keep_task) W.run.call(N.keep_task, {W.suspect.h[0], W.suspect.h[1], 1});
}

// ---- pursuit

inline void start_pursuit() {
    set_phase(phase::pursuit);
    W.last_seen = GetTickCount();
    W.stopped_since = 0;
    radio(false, data::radio_pursuit, S.callsign.c_str());
    log_event("Pursuit started");
    if (!W.blip) blip_at(W.spos);
    if (W.s_in_vehicle && W.sveh.ok()) {
        if (N.stop_halt) W.run.call(N.stop_halt, E(W.sveh));
        drive_wander(W.run, W.suspect, W.sveh, S.reckless_speed + 6.0f, static_cast<uint32_t>(S.drive_style_reckless));
    } else if (N.flee) {
        // TASK_FLEE_PED(ped(2), from(2), 5, 0): 188 script calls with these values.
        W.run.call(N.flee, {W.suspect.h[0], W.suspect.h[1], g_me.ped[0], g_me.ped[1], 5, 0});
    }
    if (N.keep_task) W.run.call(N.keep_task, {W.suspect.h[0], W.suspect.h[1], 1});
    radio(true, data::radio_backup);
}

// ---- traffic stop

inline void start_stop(const ent &veh, const ent &driver, bool from_call) {
    W.sveh = veh;
    W.suspect = driver;
    W.s_in_vehicle = true;
    W.from_call = W.from_call || from_call;
    hold_as_mission(W.run, W.suspect);
    hold_as_mission(W.run, W.sveh);
    W.vlabel = "vehicle";
    if (N.model)
        // GET_ENTITY_MODEL(ent(2)) -> model id (layout high); named from the menu's vehicle table.
        W.run.add(N.model, [] { return E_or_none(W.sveh); }, [](bool ok, const uint64_t *r) {
            if (!ok || !r) return;
            for (const auto &m : trainer::vehicle_models)
                if (m.id == r[0]) { W.vlabel = std::string(m.label) + " (" + m.category + ")"; break; }
        });
    W.run.then([] {
        const std::string plate = make_plate(W.sveh);
        radio(false, data::radio_stop, S.callsign.c_str(), W.vlabel.c_str(), "", plate.c_str());
    });
    const int flee = W.from_call ? S.flee_pct_call : S.flee_pct_random;
    if (g_roll.chance(flee)) {
        W.run.wait(1500, [] { start_pursuit(); });
        return;
    }
    set_phase(phase::stopping);
    // BRING_VEHICLE_TO_HALT(veh(2), distance, duration, ...): PROBE P5 (one script call, shape unconfirmed), so only
    // with Experimental; otherwise the driver brakes through TASK_VEHICLE_TEMP_ACTION (122 script calls; action 27 =
    // brake until the time ends, as in RAGE titles: PROBE).
    if (trainer::g_m.experimental && N.halt)
        W.run.call(N.halt, {W.sveh.h[0], W.sveh.h[1], f32(12.0f), 60, 0, 0});
    if (N.temp_action)
        W.run.call(N.temp_action, {W.suspect.h[0], W.suspect.h[1], W.sveh.h[0], W.sveh.h[1], 27, 600000});
    if (N.keep_task) W.run.call(N.keep_task, {W.suspect.h[0], W.suspect.h[1], 1});
    if (N.block_events) W.run.call(N.block_events, {W.suspect.h[0], W.suspect.h[1], 1});
}

inline void release_stop(const char *why) {
    if (!W.suspect.ok()) return;
    if (W.s_in_vehicle) {
        if (N.stop_halt) W.run.call(N.stop_halt, E(W.sveh));
        if (N.block_events) W.run.call(N.block_events, {W.suspect.h[0], W.suspect.h[1], 0});
        drive_wander(W.run, W.suspect, W.sveh, 15.0f, drive_style_normal);
    } else {
        if (N.uncuff) W.run.call(N.uncuff, E(W.suspect));
        if (N.block_events) W.run.call(N.block_events, {W.suspect.h[0], W.suspect.h[1], 0});
    }
    if (W.from_call) radio(false, data::radio_call_done, S.callsign.c_str());
    W.note = why;
    W.run.then([] { end_incident(true); });
}

inline void cite(int which) {
    if (!W.suspect.ok()) return;
    const auto &c = data::citations[which % std::size(data::citations)];
    radio(false, data::radio_cite, S.callsign.c_str(), c.name, c.fine);
    ++W.citations;
    persona &pp = person(W.suspect);
    ++pp.citations;
    pp.met = true;
    log_event("Cited %s: %s ($%d)", pp.name.c_str(), c.name, c.fine);
    release_stop("citation issued");
}

inline void run_plate() {
    if (!W.sveh.ok()) return;
    const persona &owner = person(W.suspect);
    const std::string plate = make_plate(W.sveh);
    const bool stolen = rng(W.sveh.h[0] ^ 0x5701E7ull).chance(6);
    radio(true, data::radio_run_plate, plate.c_str(), W.vlabel.c_str(), owner.name.c_str(), stolen ? "REPORTED STOLEN." : "No flags.");
    g_plates.push_back({plate, W.vlabel, owner.name, stolen});
    if (g_plates.size() > 100) g_plates.erase(g_plates.begin());
}

inline void run_id() {
    if (!W.suspect.ok()) return;
    persona &p = person(W.suspect);
    p.met = true;
    char tail[96];
    if (p.wanted) sprintf_s(tail, "ACTIVE WARRANT: %s.", p.warrant);
    else if (p.priors) sprintf_s(tail, "%d prior(s), no warrants.", p.priors);
    else sprintf_s(tail, "No record.");
    radio(true, data::radio_run_id, p.name.c_str(), p.dob.c_str(), data::licence_text[p.lic], tail);
}

inline void order_out() {
    if (!W.s_in_vehicle || !N.leave_any) return;
    // TASK_LEAVE_ANY_VEHICLE(ped(2), 0, 0): 315 script calls.
    W.run.call(N.leave_any, {W.suspect.h[0], W.suspect.h[1], 0, 0});
    W.s_in_vehicle = false;
    W.run.wait(2500, [] {
        // Stand and face the officer: TASK_TURN_PED_TO_FACE_ENTITY(ped(2), ent(2), -1 (bits), -1.0, -1.0, -1.0) (953 calls).
        if (N.face) {
            args_t a = EE(W.suspect, me());
            a.push_back(0xFFFFFFFFull);
            a.push_back(f32(-1.0f)); a.push_back(f32(-1.0f)); a.push_back(f32(-1.0f));
            W.run.call(N.face, a);
        }
        set_phase(phase::out_of_car);
    });
}

inline void frisk() {
    if (!W.suspect.ok()) return;
    persona &p = person(W.suspect);
    std::string list;
    for (const char *s : p.pockets) { if (!list.empty()) list += ", "; list += s; }
    radio(false, "%s: Frisked the subject: %s.", S.callsign.c_str(), list.empty() ? "nothing" : list.c_str());
}

// ---- arrest: hands up -> cuffs -> follow -> back seat -> book in

inline void order_hands_up() {
    if (!W.suspect.ok() || !N.hands_up) return;
    if (W.ph == phase::pursuit && !g_roll.chance(S.surrender_pct)) {
        W.note = "the suspect will not give up";
        return;
    }
    if (W.s_in_vehicle && N.leave_any) {
        W.run.call(N.leave_any, {W.suspect.h[0], W.suspect.h[1], 0, 0});
        W.s_in_vehicle = false;
        W.run.wait(2000);
    }
    // TASK_HANDS_UP(ped(2), -1, facing ped(2), -1, 0): the scripts' shape.
    W.run.call(N.hands_up, {W.suspect.h[0], W.suspect.h[1], i32(-1), g_me.ped[0], g_me.ped[1], i32(-1), 0});
    if (N.keep_task) W.run.call(N.keep_task, {W.suspect.h[0], W.suspect.h[1], 1});
    W.run.then([] { set_phase(phase::hands_up); blip_remove(); });
}

inline void cuff() {
    if (W.ph != phase::hands_up || !N.cuff) return;
    if (dist(g_me.pos, W.spos) > 3.0f) { W.note = "walk up to them (within 3 m) to cuff"; return; }
    // _CUFF_PED(ped(2)); SET_ENABLE_HANDCUFFS(ped(2), 1, 0): both as the scripts call them.
    W.run.call(N.cuff, E(W.suspect));
    if (N.enable_cuffs) W.run.call(N.enable_cuffs, {W.suspect.h[0], W.suspect.h[1], 1, 0});
    if (N.is_cuffed)
        W.run.add(N.is_cuffed, [] { return E_or_none(W.suspect); }, [](bool ok, const uint64_t *r) {
            W.note = ok && r && static_cast<uint32_t>(r[0]) ? "cuffed" : "cuffs on (the game does not report it as cuffed yet)";
        });
    // Follow the officer: SET_PED_AS_GROUP_MEMBER(ped(2), group(2)), the group from GET_PED_GROUP_INDEX(player ped).
    if (N.group_index && N.group_member)
        W.run.add(N.group_index, [] { return E(me()); }, [](bool ok, const uint64_t *r) {
            if (ok && r && (r[0] | r[1])) {
                g_ch.fire(N.group_member, {W.suspect.h[0], W.suspect.h[1], r[0], r[1]});
            }
        });
    W.run.then([] {
        ++W.arrests;
        persona &pp = person(W.suspect);
        pp.met = true;
        if (pp.wanted) log_event("Arrested %s (warrant: %s)", pp.name.c_str(), pp.warrant);
        else log_event("Arrested %s", pp.name.c_str());
        radio(false, data::radio_custody, S.callsign.c_str());
        set_phase(phase::cuffed);
    });
}

inline void put_in_car() {
    if (W.ph != phase::cuffed || !g_me.have) return;
    // Our car: the one we are in or the one we got on duty.
    ent car = my_car();
    if (!car.ok()) { car.h[0] = W.car_spawn.made[0]; car.h[1] = W.car_spawn.made[1]; }
    if (!car.ok()) { W.note = "no police car: get in your car first, or stand by it"; return; }
    if (N.remove_from_group) W.run.call(N.remove_from_group, E(W.suspect));
    // TASK_ENTER_VEHICLE(ped(2), veh(2), timeout 20000 ms (int bits), seat, speed 1.0, flags 1): the scripts pass
    // 2.8026E-41f (= 20000) and float_bits(0xFFFFFFFF) (= any seat); we ask for the rear left seat.
    if (N.enter) {
        args_t a = EE(W.suspect, car);
        a.push_back(20000);
        a.push_back(i32(seat_rear_left));
        a.push_back(f32(1.0f));
        a.push_back(1);
        W.run.call(N.enter, a);
    }
    // If the walk does not get them in within 15 s, seat them (SET_PED_INTO_VEHICLE: layout high).
    W.run.wait(15000, [car] {
        if (N.warp_in && N.in_any_vehicle)
            W.run.add(N.in_any_vehicle, [] { return W.suspect.ok() ? args_t{W.suspect.h[0], W.suspect.h[1], 0, 0, 1} : args_t{}; },
                      [car](bool ok, const uint64_t *r) {
                          if (!(ok && r && static_cast<uint32_t>(r[0])))
                              g_ch.fire(N.warp_in, {W.suspect.h[0], W.suspect.h[1], car.h[0], car.h[1], i32(seat_rear_left)});
                      });
        W.run.then([] { set_phase(phase::in_car); W.booked_at = 0; });
    });
}

inline void book_in() {
    if (W.ph != phase::in_car && W.ph != phase::cuffed) return;
    if (S.dropoff_set && dist(g_me.pos, S.dropoff) > 40.0f) { W.note = "drive to the drop-off point to book them in"; return; }
    radio(true, data::radio_booked, S.callsign.c_str());
    // The prisoner is gone: DELETE_PED(&ped) as the scripts call it (address of the handle).
    if (N.delete_ped) {
        const ent s = W.suspect;
        W.run.add(N.delete_ped, [s] {
            W.release_copy[0] = s.h[0];
            W.release_copy[1] = s.h[1];
            return args_t{reinterpret_cast<uint64_t>(W.release_copy)};
        });
        W.suspect.clear();
    }
    if (W.from_call) radio(false, data::radio_call_done, S.callsign.c_str());
    W.run.then([] { end_incident(false); });
}

// ---- more subject actions (ideas: FirstResponseMP's ped menu, ND_Police's cuffing and impound; our own code)

inline void breath_test() {
    if (!W.suspect.ok()) return;
    persona &p = person(W.suspect);
    p.met = true;
    radio(false, "%s: Breath test: %.2f%s", S.callsign.c_str(), p.bac, p.bac >= 0.08f ? " - OVER THE LIMIT." : ".");
}
inline void drug_test() {
    if (!W.suspect.ok()) return;
    persona &p = person(W.suspect);
    p.met = true;
    radio(false, "%s: Drug swab: %s.", S.callsign.c_str(), data::drug_results[p.drug]);
}
inline void gsr_test() {
    if (!W.suspect.ok()) return;
    persona &p = person(W.suspect);
    p.met = true;
    radio(false, "%s: GSR kit: %s.", S.callsign.c_str(), p.gsr ? "POSITIVE for gunshot residue" : "negative");
}

// Follow me / stop following without cuffs: the player's group (SET_PED_AS_GROUP_MEMBER / REMOVE_PED_FROM_GROUP).
inline bool g_following = false;
inline void follow_me(bool on) {
    if (!W.suspect.ok() || W.s_in_vehicle) return;
    if (!on) {
        if (N.remove_from_group) W.run.call(N.remove_from_group, E(W.suspect));
        g_following = false;
        return;
    }
    if (!N.group_index || !N.group_member) return;
    W.run.add(N.group_index, [] { return E(me()); }, [](bool ok, const uint64_t *r) {
        if (ok && r && (r[0] | r[1]) && W.suspect.ok()) {
            g_ch.fire(N.group_member, {W.suspect.h[0], W.suspect.h[1], r[0], r[1]});
            g_following = true;
        }
    });
}

// Take the prisoner back out of the car (they stay cuffed and follow again).
inline void take_out_of_car() {
    if (W.ph != phase::in_car || !N.leave_any) return;
    W.run.call(N.leave_any, {W.suspect.h[0], W.suspect.h[1], 0, 0});
    W.run.wait(2500, [] { set_phase(phase::cuffed); follow_me(true); });
}

// Uncuff and let go (a wrong arrest), or free a subject who is only detained.
inline void free_subject() {
    if (!W.suspect.ok()) return;
    if (W.ph == phase::cuffed || W.ph == phase::in_car || W.ph == phase::hands_up) {
        if (W.ph == phase::in_car && N.leave_any) {
            W.run.call(N.leave_any, {W.suspect.h[0], W.suspect.h[1], 0, 0});
            W.run.wait(2500);
        }
        if (N.remove_from_group) W.run.call(N.remove_from_group, E(W.suspect));
        if (N.uncuff) W.run.call(N.uncuff, E(W.suspect));
        if (N.enable_cuffs) W.run.call(N.enable_cuffs, {W.suspect.h[0], W.suspect.h[1], 0, 0});
        if (W.arrests > 0 && W.ph != phase::hands_up) --W.arrests;
    }
    log_event("Released %s", person(W.suspect).name.c_str());
    if (N.block_events) W.run.call(N.block_events, {W.suspect.h[0], W.suspect.h[1], 0});
    W.note = "subject released";
    W.run.then([] { end_incident(false); });
}

// Impound: the subject's car is removed (DELETE_VEHICLE(&veh), layout high), once nobody we hold is in it.
inline void impound() {
    if (!W.sveh.ok() || W.s_in_vehicle || !N.delete_vehicle) { W.note = "nothing to impound (the driver must be out)"; return; }
    const ent v = W.sveh;
    W.sveh.clear();
    radio(false, "%s: Requesting a tow, vehicle to impound.", S.callsign.c_str());
    log_event("Impounded a %s", W.vlabel.c_str());
    W.run.wait(4000);
    W.run.add(N.delete_vehicle, [v] {
        W.release_copy[0] = v.h[0];
        W.release_copy[1] = v.h[1];
        return args_t{reinterpret_cast<uint64_t>(W.release_copy)};
    });
}

// Tackle-cuff a runner who has not given up (idea: ND_Police's aggressive cuffing): it can fail and they get away.
inline void aggressive_cuff() {
    if (W.s_in_vehicle || !W.suspect.ok() || !N.cuff) return;
    if (g_roll.chance(35)) {
        radio(false, "%s: They broke free! Still running.", S.callsign.c_str());
        if (N.flee) W.run.call(N.flee, {W.suspect.h[0], W.suspect.h[1], g_me.ped[0], g_me.ped[1], 5, 0});
        return;
    }
    if (N.stand_still) W.run.call(N.stand_still, {W.suspect.h[0], W.suspect.h[1], i32(-1)});
    blip_remove();
    set_phase(phase::hands_up);
    W.spos = g_me.pos; // within arm's length
    W.run.then([] { cuff(); });
}

// ---- the action key: what it does depends on where we are

// Pull over the car ahead (in a car), or stop / hold up the ped you aim at (on foot).
inline void context_action() {
    if (W.ph == phase::off || W.run.busy()) return;
    if (W.ph == phase::stopped || W.ph == phase::out_of_car) { order_hands_up(); return; }
    if (W.ph == phase::pursuit) {
        if (!W.s_in_vehicle && !g_me.in_vehicle && dist(g_me.pos, W.spos) < 2.5f) aggressive_cuff();
        else if (dist(g_me.pos, W.spos) < 12.0f) order_hands_up();
        else W.note = "get closer (within 12 m) to order them to give up";
        return;
    }
    if (W.ph == phase::hands_up) { cuff(); return; }
    if (W.ph == phase::cuffed) { put_in_car(); return; }
    if (W.ph == phase::in_car) { book_in(); return; }
    if (g_me.in_vehicle) {
        // The car 6-24 m ahead of ours.
        const vec at = ahead(g_me.pos, g_me.heading, 15.0f);
        find_vehicle(W.run, at, 9.0f, [](const ent &v) {
            if (!v.ok() || v == my_car()) { W.note = "no car ahead of you"; return; }
            read_driver(W.run, v, [v](const ent &d) {
                if (!d.ok()) { W.note = "that car has no driver"; return; }
                const bool is_call = W.from_call && v == W.sveh;
                if (W.suspect.ok() && !is_call) { W.note = "finish the current incident first"; return; }
                start_stop(v, d, is_call);
            });
        });
        return;
    }
    // On foot: the ped you aim at. GET_ENTITY_PLAYER_IS_FREE_AIMING_AT(player, &out) as the menu calls it.
    if (!N.aim_at) return;
    W.run.add(N.aim_at, [] { W.aim_out[0] = W.aim_out[1] = 0; return args_t{g_me.player, reinterpret_cast<uint64_t>(W.aim_out)}; },
              [](bool ok, const uint64_t *r) {
                  ent t;
                  t.h[0] = W.aim_out[0];
                  t.h[1] = W.aim_out[1];
                  if (!ok || !r || !static_cast<uint32_t>(r[0]) || !t.ok()) { W.note = "aim at someone to hold them up"; return; }
                  if (W.suspect.ok() && !(t == W.suspect)) { W.note = "finish the current incident first"; return; }
                  W.suspect = t;
                  W.s_in_vehicle = false;
                  hold_as_mission(W.run, W.suspect);
                  if (g_roll.chance(S.flee_pct_random)) { W.run.then([] { start_pursuit(); }); return; }
                  set_phase(phase::out_of_car);
                  order_hands_up();
              });
}

// ---------------------------------------------------------------- per frame

inline void watch() {
    // Every 400 ms: where the subject is, whether they are still alive, whether the stopped car stands still.
    const DWORD now = GetTickCount();
    if (now < W.next_read || W.aux.busy() || !W.suspect.ok()) return;
    W.next_read = now + 400;
    const ent target = W.s_in_vehicle && W.sveh.ok() ? W.sveh : W.suspect;
    read_pos(W.aux, target, [](bool ok, vec p) {
        if (!ok) return;
        W.spos = p;
        const float d = dist(p, g_me.pos);
        if (W.ph == phase::responding || W.ph == phase::pursuit || W.ph == phase::offered) blip_move(p);
        if (W.ph == phase::pursuit) {
            const DWORD t = GetTickCount();
            if (d < 150.0f) W.last_seen = t;
            else if (t - W.last_seen > 90000 || d > 700.0f) {
                radio(false, data::radio_lost, S.callsign.c_str());
                radio(true, data::radio_escaped);
                end_incident(true);
            }
        }
    });
    if (N.dead)
        W.aux.add(N.dead, [] { return E_or_none(W.suspect); }, [](bool ok, const uint64_t *r) {
            if (ok && r && static_cast<uint32_t>(r[0]) && W.ph != phase::off) {
                W.note = "the subject is down";
                if (W.from_call) radio(false, data::radio_call_done, S.callsign.c_str());
                end_incident(true);
            }
        });
    // Seen shooting: IS_PED_SHOOTING(ped(2)) -> bool; marks GSR and puts it on the radio once.
    if (N.is_shooting && W.ph != phase::cuffed && W.ph != phase::in_car)
        W.aux.add(N.is_shooting, [] { return E_or_none(W.suspect); }, [](bool ok, const uint64_t *r) {
            if (!(ok && r && static_cast<uint32_t>(r[0])) || !W.suspect.ok()) return;
            persona &p = person(W.suspect);
            if (!p.gsr) radio(false, "%s: SHOTS FIRED! Suspect is shooting!", S.callsign.c_str());
            p.gsr = true;
            p.met = true;
        });
    if ((W.ph == phase::stopping || W.ph == phase::pursuit) && W.s_in_vehicle && W.sveh.ok() && N.stopped)
        W.aux.add(N.stopped, [] { return E_or_none(W.sveh); }, [](bool ok, const uint64_t *r) {
            const bool still = ok && r && static_cast<uint32_t>(r[0]);
            const DWORD t = GetTickCount();
            if (!still) { W.stopped_since = 0; return; }
            if (!W.stopped_since) W.stopped_since = t;
            if (W.ph == phase::stopping && t - W.stopped_since > 1200) {
                set_phase(phase::stopped);
                blip_remove();
            } else if (W.ph == phase::pursuit && t - W.stopped_since > 5000 && N.leave_any && N.flee) {
                // The car is done: the suspect bails out and runs.
                W.s_in_vehicle = false;
                W.stopped_since = 0;
                W.run.call(N.leave_any, {W.suspect.h[0], W.suspect.h[1], 0, 0});
                W.run.wait(1500);
                W.run.call(N.flee, {W.suspect.h[0], W.suspect.h[1], g_me.ped[0], g_me.ped[1], 5, 0});
                radio(false, "%s: Suspect is out of the vehicle, on foot!", S.callsign.c_str());
            }
        });
}

inline void frame(reshade::api::effect_runtime *rt) {
    if (!g_settings_loaded) load_settings(rt);
    if (!S.enabled || !g_ch.get()) return;
    if (g_dropoff_dirty) {
        g_dropoff_dirty = false;
        save_setting(rt, "DropoffX", S.dropoff.x);
        save_setting(rt, "DropoffY", S.dropoff.y);
        save_setting(rt, "DropoffZ", S.dropoff.z);
    }
    if (!g_natives_loaded) { N.load(); g_natives_loaded = true; }
    W.car_spawn.tick();
    W.run.tick();
    W.aux.tick();
    const DWORD now = GetTickCount();
    // Wanted level held off while on duty (as the menu's Never Wanted: SET_MAX_WANTED_LEVEL(0),
    // CLEAR_PLAYER_WANTED_LEVEL(ped)); freed again off duty.
    static trainer::held h_max, h_clear;
    const bool duty = W.ph != phase::off;
    h_max.set(N.max_wanted, duty, {0}, 1000);
    h_clear.set(N.clear_wanted, duty && g_me.have, g_me.me(), 1000);
    if (duty) {
        // ReShade's own key reads: these work whether or not the F5 menu is open (the game itself never sees F6/F7
        // as police keys; pick other F-keys in ReShade.ini if the game uses them).
        if (rt->is_key_pressed(static_cast<uint32_t>(S.vk_action))) context_action();
        if (rt->is_key_pressed(static_cast<uint32_t>(S.vk_mdt))) g_mdt = !g_mdt;
        if (rt->is_key_pressed(static_cast<uint32_t>(S.vk_call))) {
            if (W.ph == phase::offered) accept_call();
            else if (W.ph == phase::stopped || W.ph == phase::out_of_car) release_stop("released with a warning");
        }
        if (W.ph == phase::patrol && !W.suspect.ok() && now >= W.next_call && g_me.have) offer_call();
        if (W.ph == phase::offered && now > W.offer_until) {
            radio(true, "DISPATCH: Disregard, another unit has it.");
            end_incident(true);
        }
        if (W.ph == phase::stopping && now - W.phase_since > 25000) {
            // The car never came to rest (PROBE P5: the brake action or halt shape may be wrong): talk anyway.
            W.note = "the car did not stop cleanly";
            set_phase(phase::stopped);
            blip_remove();
        }
        watch();
    }
}

// ---------------------------------------------------------------- probes (one call each; results in W.note)

// P2: GET_PED_RELATIONSHIP_GROUP_HASH(ped(2)) -> hash, of the ped you aim at (49 script calls).
inline void probe_group() {
    if (!N.aim_at || !N.rel_hash_get || W.aux.busy()) return;
    W.aux.add(N.aim_at, [] { W.aim_out[0] = W.aim_out[1] = 0; return args_t{g_me.player, reinterpret_cast<uint64_t>(W.aim_out)}; },
              [](bool ok, const uint64_t *r) {
                  if (!ok || !r || !static_cast<uint32_t>(r[0]) || !(W.aim_out[0] | W.aim_out[1])) { W.note = "not aiming at anyone"; return; }
                  const uint64_t a = W.aim_out[0], b = W.aim_out[1];
                  W.aux.add(N.rel_hash_get, [a, b] { return args_t{a, b}; }, [](bool ok2, const uint64_t *r2) {
                      char t[96];
                      sprintf_s(t, "group 0x%08X%s", ok2 && r2 ? static_cast<uint32_t>(r2[0]) : 0u,
                                ok2 && r2 && static_cast<uint32_t>(r2[0]) == group_cop ? " (COP)" : "");
                      W.note = t;
                  });
              });
}

// P7: _CREATE_LAW_DISPATCH_RESPONSE_FOR_COORDS(pos(2), pos(2), 0, 0, 0, ref, 0) -> handle; the scripts pass two
// positions, three hashes (mostly 0) and a local; we pass 0 for the local (unknown: may be refused or crash).
inline void probe_law_response() {
    const nat::native *n = find("_CREATE_LAW_DISPATCH_RESPONSE_FOR_COORDS");
    if (!n || W.aux.busy()) return;
    const vec at = g_me.pos;
    W.aux.add(n, [at] { args_t a; pack(a, at); pack(a, at); a.push_back(0); a.push_back(0); a.push_back(0); a.push_back(0); a.push_back(0); return a; },
              [](bool ok, const uint64_t *r) {
                  char t[96];
                  sprintf_s(t, "law response %s, handle 0x%llX", ok ? "made" : "refused", ok && r ? (unsigned long long)r[0] : 0ull);
                  W.note = t;
              });
}

// P5: BRING_VEHICLE_TO_HALT(veh(2), 12.0, 60, 0, 0) on the car ahead (one script call: (p0, p1, p2, p3, l0, l3)).
inline void probe_halt() {
    if (!N.halt || W.aux.busy()) return;
    find_vehicle(W.aux, ahead(g_me.pos, g_me.heading, 15.0f), 9.0f, [](const ent &v) {
        if (!v.ok() || v == my_car()) { W.note = "no car ahead"; return; }
        W.aux.add(N.halt, [v] { return args_t{v.h[0], v.h[1], f32(12.0f), 60, 0, 0}; },
                  [](bool ok, const uint64_t *) { W.note = ok ? "halt sent: does the car stop?" : "halt refused"; });
    });
}

// ---------------------------------------------------------------- drawing: HUD line, prompt, radio box

inline DWORD now0() { return GetTickCount(); }

// Text size at font size `fs` (ReShade's ImGui table has ImGui::CalcTextSize, not ImFont::CalcTextSizeA): measured at
// the current font size and scaled, as vmenu's menu_text_size does; `wrap` is in screen pixels at size fs.
inline ImVec2 text_size(float fs, const char *text, float wrap = -1.0f) {
    const float k = fs / ImGui::GetFontSize();
    const ImVec2 at = ImGui::CalcTextSize(text, nullptr, false, wrap > 0 ? wrap / k : -1.0f);
    return ImVec2(at.x * k, at.y * k);
}

inline void draw_hud() {
    if (!S.enabled || W.ph == phase::off) return;
    const ImGuiIO &io = ImGui::GetIO();
    const float sc = io.DisplaySize.y / 1080.0f, fs = 18 * sc;
    ImDrawList *dl = ImGui::GetForegroundDrawList(nullptr);
    ImFont *font = ImGui::GetFont();
    // Status line, top right (sprintf_s aborts on overflow: the names are capped at load, the buffer has room).
    char t[320];
    sprintf_s(t, "%s %s (%s)  |  %s  |  %s  |  arrests %d  citations %d", data::ranks[S.rank], S.officer.c_str(), S.callsign.c_str(),
              unit_status(), phase_text(W.ph), W.arrests, W.citations);
    ImVec2 sz = text_size(fs, t);
    ImVec2 at(io.DisplaySize.x - sz.x - 24 * sc, 16 * sc);
    const ImU32 band = W.ph == phase::pursuit ? IM_COL32(150, 20, 20, 190) : IM_COL32(10, 30, 70, 190);
    dl->AddRectFilled(ImVec2(at.x - 10 * sc, at.y - 5 * sc), ImVec2(at.x + sz.x + 10 * sc, at.y + sz.y + 5 * sc), band, 4 * sc);
    dl->AddText(font, fs, at, IM_COL32(255, 255, 255, 255), t);
    // What the keys do now.
    const char *fa = nullptr, *fc = nullptr;
    switch (W.ph) {
    case phase::patrol: fa = g_me.in_vehicle ? "pull over the car ahead" : "hold up the person you aim at"; break;
    case phase::offered: fc = "accept the call"; break;
    case phase::responding: fa = "pull over the suspect (get behind them)"; break;
    case phase::stopped: fa = "order hands up"; fc = "release with a warning"; break;
    case phase::out_of_car: fa = "order hands up"; fc = "release"; break;
    case phase::pursuit: fa = "order them to give up (when close)"; break;
    case phase::hands_up: fa = "cuff"; break;
    case phase::cuffed: fa = "put them in your car"; break;
    case phase::in_car: fa = S.dropoff_set ? "book in (at the drop-off)" : "book in"; break;
    default: break;
    }
    std::string hint;
    char k[32];
    if (fa) { sprintf_s(k, "F%d: ", S.vk_action - VK_F1 + 1); hint += k; hint += fa; }
    if (fc) { if (!hint.empty()) hint += "    "; sprintf_s(k, "F%d: ", S.vk_call - VK_F1 + 1); hint += k; hint += fc; }
    if (!hint.empty() || !W.note.empty()) {
        std::string line = hint;
        if (!W.note.empty()) { if (!line.empty()) line += "    "; line += "(" + W.note + ")"; }
        sz = text_size(fs, line.c_str());
        at = ImVec2(io.DisplaySize.x - sz.x - 24 * sc, 48 * sc);
        dl->AddRectFilled(ImVec2(at.x - 10 * sc, at.y - 5 * sc), ImVec2(at.x + sz.x + 10 * sc, at.y + sz.y + 5 * sc), IM_COL32(0, 0, 0, 160), 4 * sc);
        dl->AddText(font, fs, at, IM_COL32(230, 230, 230, 255), line.c_str());
    }
    // The callout card while a call is offered (idea: FirstResponseMP's HUD callout card).
    if (W.ph == phase::offered) {
        char c1[96], c2[96], c3[96];
        sprintf_s(c1, "NEW CALL  -  Code 3");
        sprintf_s(c2, "Type: %s", data::callout_reckless);
        sprintf_s(c3, "Where: %s     F%d: accept (%lus)", W.call_where.c_str(), S.vk_call - VK_F1 + 1,
                  static_cast<unsigned long>(W.offer_until > now0() ? (W.offer_until - now0()) / 1000 : 0));
        const char *lines[] = {c1, c2, c3};
        float w = 0, h = 0;
        for (const char *l : lines) { const ImVec2 q = text_size(fs, l); w = std::max(w, q.x); h += q.y + 4 * sc; }
        const ImVec2 o((io.DisplaySize.x - w) * 0.5f, 90 * sc);
        dl->AddRectFilled(ImVec2(o.x - 14 * sc, o.y - 10 * sc), ImVec2(o.x + w + 14 * sc, o.y + h + 8 * sc), IM_COL32(10, 20, 45, 215), 6 * sc);
        dl->AddRectFilled(ImVec2(o.x - 14 * sc, o.y - 10 * sc), ImVec2(o.x + w + 14 * sc, o.y - 6 * sc), IM_COL32(220, 40, 40, 255), 0);
        float yy = o.y;
        for (const char *l : lines) {
            dl->AddText(font, fs, ImVec2(o.x, yy), IM_COL32(255, 255, 255, 255), l);
            yy += text_size(fs, l).y + 4 * sc;
        }
    }
    // The radio box, bottom left above the map: the last lines, fading after 14 s.
    const DWORD now = GetTickCount();
    float y = io.DisplaySize.y - 330 * sc;
    for (auto it = g_radio.rbegin(); it != g_radio.rend(); ++it) {
        const DWORD age = now - it->at;
        if (age > 16000) continue;
        const int alpha = age < 14000 ? 255 : static_cast<int>(255 * (16000 - age) / 2000);
        sz = text_size(fs, it->text.c_str(), 640 * sc);
        y -= sz.y + 8 * sc;
        const ImVec2 p(28 * sc, y);
        dl->AddRectFilled(ImVec2(p.x - 8 * sc, p.y - 4 * sc), ImVec2(p.x + sz.x + 8 * sc, p.y + sz.y + 4 * sc), IM_COL32(0, 0, 0, alpha * 150 / 255), 3 * sc);
        dl->AddRectFilled(ImVec2(p.x - 8 * sc, p.y - 4 * sc), ImVec2(p.x - 5 * sc, p.y + sz.y + 4 * sc),
                          it->dispatch ? IM_COL32(80, 160, 255, alpha) : IM_COL32(255, 200, 60, alpha), 0);
        dl->AddText(font, fs, p, IM_COL32(255, 255, 255, alpha), it->text.c_str(), nullptr, 640 * sc);
    }
}

// The subject's card (ID check), drawn while a stop or arrest is going on and an ID was run.
inline bool g_show_card = false;
inline void draw_card() {
    if (!S.enabled || !g_show_card || !W.suspect.ok()) return;
    const persona &p = person(W.suspect);
    ImGui::SetNextWindowBgAlpha(0.85f);
    ImGui::SetNextWindowPos(ImVec2(ImGui::GetIO().DisplaySize.x * 0.70f, ImGui::GetIO().DisplaySize.y * 0.30f), ImGuiCond_FirstUseEver);
    if (ImGui::Begin("VX Patrol - subject", &g_show_card, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoCollapse)) {
        ImGui::Text("Name: %s", p.name.c_str());
        ImGui::Text("DOB: %s", p.dob.c_str());
        ImGui::Text("Licence: %s", data::licence_text[p.lic]);
        if (p.wanted) ImGui::TextColored(ImVec4(1, 0.3f, 0.3f, 1), "WARRANT: %s", p.warrant);
        ImGui::Text("Priors: %d   Citations: %d", p.priors, p.citations);
        if (W.sveh.ok()) ImGui::Text("Plate: %s", make_plate(W.sveh).c_str());
    }
    ImGui::End();
}

// The MDT (idea: FirstResponseMP.Interface's MDT pages; our own ImGui window): people met this shift, vehicles run,
// the shift report. Toggled with the MDT key (F10 by default); the mouse needs ReShade's menu open (Home) to click tabs.
inline void draw_mdt() {
    if (!S.enabled || !g_mdt) return;
    ImGui::SetNextWindowSize(ImVec2(620, 420), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowBgAlpha(0.92f);
    if (ImGui::Begin("VX Patrol - Mobile Data Terminal", &g_mdt, ImGuiWindowFlags_NoCollapse)) {
        ImGui::Text("%s %s  |  %s  |  %s", data::ranks[S.rank], S.officer.c_str(), S.callsign.c_str(), unit_status());
        ImGui::Separator();
        if (ImGui::BeginTabBar("mdt")) {
            if (ImGui::BeginTabItem("Dashboard")) {
                ImGui::Text("Status: %s", phase_text(W.ph));
                ImGui::Text("Calls %d   Arrests %d   Citations %d", W.calls, W.arrests, W.citations);
                if (W.suspect.ok()) {
                    const persona &p = person(W.suspect);
                    ImGui::Text("Current subject: %s, DOB %s", p.name.c_str(), p.dob.c_str());
                    if (W.sveh.ok()) ImGui::Text("Vehicle: %s, plate %s", W.vlabel.c_str(), make_plate(W.sveh).c_str());
                }
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("People")) {
                for (const auto &k : g_people) {
                    if (!k.p.met) continue;
                    ImGui::Text("%-24s DOB %s  licence %s", k.p.name.c_str(), k.p.dob.c_str(), data::licence_text[k.p.lic]);
                    if (k.p.wanted) { ImGui::SameLine(); ImGui::TextColored(ImVec4(1, 0.3f, 0.3f, 1), " WARRANT: %s", k.p.warrant); }
                    if (k.p.priors || k.p.citations) ImGui::TextDisabled("    priors %d, citations today %d", k.p.priors, k.p.citations);
                }
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Vehicles")) {
                for (const auto &v : g_plates) {
                    ImGui::Text("%-8s %-28s owner %s", v.plate.c_str(), v.model.c_str(), v.owner.c_str());
                    if (v.stolen) { ImGui::SameLine(); ImGui::TextColored(ImVec4(1, 0.3f, 0.3f, 1), " STOLEN"); }
                }
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Shift Report")) {
                for (const auto &l : g_log) ImGui::TextUnformatted(l.c_str());
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
    }
    ImGui::End();
}

inline void draw(reshade::api::effect_runtime *) {
    draw_hud();
    draw_card();
    draw_mdt();
}

} // namespace vx::police
