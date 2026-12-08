// VI Menu, world module: Weather & Time, Prop Spawner, Filmmaker (freecam, target lock, shots, camera paths),
// Display Settings, Misc Settings (world chaos, particles, population and environment, keybinds, saved settings),
// Developer Features and About. Laid out after vMenu (github.com/tomgrobbe/vMenu): its menu names and labels where
// this build has the natives, our own extras where it does not. Page ids 700-999 (vmenu.hpp "VI Menu modules").
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Every native goes through the host's channel (g_ch) via call() / post() / the job runner below, which refuse a
// call whose slot count differs from the table, and refuse natives_more ("derived" slot counts) unless Experimental
// is on. Natives with script call sites but no (or a wrong) table entry are defined here from those call sites.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <map>
#include <string>
#include <vector>
#include "vmenu.hpp"
#include "natives_any.hpp"
#include "vi_world_data.hpp"
#include "vi_title.hpp"

namespace vx::vi::world {

using namespace vx::trainer;
namespace vm = vx::vmenu;

constexpr const char *version = "0.4";

// The log (set by asi/vimenu_asi.cpp, as vi_vehicle's): "vimenu: ..." lines for in-game tests.
inline void (*g_log)(const char *) = nullptr;
inline void wlog(const std::string &s) { if (g_log) g_log(("vimenu: " + s).c_str()); }

// ---------------------------------------------------------------- natives

// By name from natives.hpp, then natives_more.hpp (nat::find_any keeps an index of both).
inline const nat::native *N(const char *name) { return nat::find_any(name); }
inline bool derived(const nat::native *n) { return n && n->source && std::strcmp(n->source, "derived") == 0; }
// Usable now: known, and (when its slot count is only derived) Experimental on.
inline bool usable(const nat::native *n) { return n && (!derived(n) || g_m.experimental); }
inline bool usable(const char *name) { return usable(N(name)); }
inline bool args_ok(const nat::native *n, size_t argc) { return usable(n) && argc == n->argc; }

// The particle natives: hashes and handler RVAs as natives_more has them, slot counts from the game's own call sites
// (natives_more derives one slot fewer for each). START_..._AT_COORD: fx (joaat), position (2), rotation (2), scale,
// 0, 0, 0, 1, 0 (e.g. 0x0646F1BCAA83A4DC.ysc.cs); the _ON_ENTITY_BONE forms: fx, entity (2), bone index, offset (2),
// rotation (2), scale, 0, 0, 0, 1, 0 (0x0A6ECD814BD0DF36.ysc.cs:5892 / :5953). Not run by us yet: Experimental.
inline constexpr nat::native ptfx_at_coord = {"START_PARTICLE_FX_NON_LOOPED_AT_COORD", 0xAEF262DAD70A4BA1ull, 0x03C178A0u, 11, 1, "derived"};
inline constexpr nat::native ptfx_looped_bone = {"START_PARTICLE_FX_LOOPED_ON_ENTITY_BONE", 0x4F8D9BFB6F7973B3ull, 0x03C16F00u, 14, 1, "derived"};
inline constexpr nat::native ptfx_once_bone = {"START_PARTICLE_FX_NON_LOOPED_ON_ENTITY_BONE", 0x57CE79C1E5D77DA6ull, 0x03C17950u, 14, 1, "derived"};

struct ent {
    uint64_t a = 0, b = 0;
    bool ok() const { return (a | b) != 0; }
    bool operator==(const ent &o) const { return a == o.a && b == o.b; }
};
inline ent me_ent() { return {g_me.ped[0], g_me.ped[1]}; }
inline ent car_ent() { return {g_me.veh[0], g_me.veh[1]}; }

// Argument builder: e() entity (2 slots), p() vector (2 slots), i() integer, f() float.
struct args {
    std::vector<uint64_t> v;
    args &e(ent x) { v.push_back(x.a); v.push_back(x.b); return *this; }
    args &p(vec x) { pack(v, x); return *this; }
    args &i(uint64_t x) { v.push_back(x); return *this; }
    args &f(float x) { v.push_back(f32(x)); return *this; }
};

inline bool call(const nat::native *n, const std::vector<uint64_t> &a) { return args_ok(n, a.size()) && g_ch.fire(n, a); }
inline bool call(const char *name, const args &a) { return call(N(name), a.v); }
inline int post(const nat::native *n, const std::vector<uint64_t> &a) { return args_ok(n, a.size()) ? g_ch.post(n, a) : -1; }
inline int post(const char *name, const args &a) { return post(N(name), a.v); }
inline bool finished(int slot) { const uint32_t st = g_ch.state(slot); return st == tr::DONE || st == tr::FAILED; }

// Stable storage for natives that take the address of a handle (DELETE_*), one per pending call.
inline uint64_t *handle_buf(ent e) {
    static uint64_t ring[512][2];
    static unsigned at = 0;
    uint64_t *p = ring[at++ & 511];
    p[0] = e.a;
    p[1] = e.b;
    return p;
}

// Jobs: native calls in order, each posted once the one before it ran (DONE); a FAILED step ends the job. At most
// 12 in flight, so the built-in menu keeps channel slots.
struct nstep { const nat::native *n; std::vector<uint64_t> a; };
inline nstep St(const char *name, const args &a) { return {N(name), a.v}; }
struct job_runner {
    struct job { std::vector<nstep> s; size_t i = 0; int slot = -1; };
    std::vector<job> jobs;
    bool add(std::vector<nstep> s) {
        if (s.empty() || jobs.size() >= 512) return false;
        for (const auto &x : s)
            if (!args_ok(x.n, x.a.size())) return false;
        job j;
        j.s = std::move(s);
        jobs.push_back(std::move(j));
        return true;
    }
    bool add1(const char *name, const args &a) { return add({St(name, a)}); }
    void tick() {
        int in_flight = 0;
        for (const auto &j : jobs)
            if (j.slot >= 0) ++in_flight;
        for (auto &j : jobs) {
            if (j.slot >= 0) {
                const uint32_t st = g_ch.state(j.slot);
                if (st != tr::DONE && st != tr::FAILED) continue;
                g_ch.free(j.slot);
                j.slot = -1;
                --in_flight;
                if (st == tr::FAILED) { j.i = j.s.size(); continue; }
                ++j.i;
            }
            if (j.i < j.s.size() && in_flight < 12) {
                j.slot = g_ch.post(j.s[j.i].n, j.s[j.i].a);
                if (j.slot >= 0) ++in_flight;
            }
        }
        jobs.erase(std::remove_if(jobs.begin(), jobs.end(), [](const job &j) { return j.slot < 0 && j.i >= j.s.size(); }), jobs.end());
    }
    size_t waiting() const { return jobs.size(); }
};
inline job_runner g_jobs;

inline void delete_entity(ent e) {
    if (!e.ok()) return;
    g_jobs.add({St("SET_ENTITY_AS_MISSION_ENTITY", args().e(e).i(1).i(1)),
                {N("DELETE_ENTITY"), {reinterpret_cast<uint64_t>(handle_buf(e))}}});
}

// ---------------------------------------------------------------- small helpers

inline float frand(float lo, float hi) {
    static uint32_t s = 0x9E3779B9u ^ GetTickCount();
    s ^= s << 13; s ^= s >> 17; s ^= s << 5;
    return lo + (hi - lo) * static_cast<float>(s & 0xFFFFFF) / 16777215.0f;
}
inline vec add(vec a, vec b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline vec sub(vec a, vec b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline vec scale(vec a, float k) { return {a.x * k, a.y * k, a.z * k}; }
inline float len(vec a) { return std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z); }
inline vec lerp(vec a, vec b, float t) { return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t}; }
inline float wrap180(float d) {
    while (d > 180.0f) d -= 360.0f;
    while (d < -180.0f) d += 360.0f;
    return d;
}
// Rotation lerp that takes the short way round on each axis.
inline vec lerp_rot(vec a, vec b, float t) {
    return {a.x + wrap180(b.x - a.x) * t, a.y + wrap180(b.y - a.y) * t, a.z + wrap180(b.z - a.z) * t};
}
inline vec ahead_of(float metres, float up = 0.0f) {
    vec v = ahead(metres);
    v.z += up;
    return v;
}
// Keys for the freecam and bullet time: only while the game's window has the focus and the menu is closed.
inline bool game_focused() {
    DWORD pid = 0;
    HWND w = GetForegroundWindow();
    if (!w) return false;
    GetWindowThreadProcessId(w, &pid);
    return pid == GetCurrentProcessId();
}
inline bool key_down(int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; }
inline std::string hex64(uint64_t v) { char b[24]; sprintf_s(b, "%016llX", static_cast<unsigned long long>(v)); return b; }
inline std::string fmt_vec(vec v) { char b[64]; sprintf_s(b, "%.1f %.1f %.1f", v.x, v.y, v.z); return b; }

// ---------------------------------------------------------------- data

struct weather_t { const char *label; uint32_t hash; };
// The 11 named types (joaat of the name, confirmed at SET_WEATHER_TYPE call sites; trainer_menu.hpp weathers[]).
inline constexpr weather_t weather_types[] = {
    {"Sunny", 0x614A1F91}, {"High Pressure", 0xF5A87B65}, {"Overcast", 0xBB898D2D}, {"Fog", 0xD61BDE01},
    {"Drizzle", 0x995C7F44}, {"Shower", 0xE72679D5}, {"Rain", 0x54A69840}, {"Thunder", 0xB677829F},
    {"Thunderstorm", 0x7C1C4A13}, {"Hurricane", 0x320D0951}, {"Sandstorm", 0xB17F6111},
};
constexpr int weather_count = static_cast<int>(sizeof(weather_types) / sizeof(weather_types[0]));
// More weather-type hashes from the game's scripts whose names are not known (fork-review natives/weathers.json).
inline constexpr uint32_t unnamed_weathers[] = {
    0xCF3A0F21, 0x9033FF87, 0x57F53C65, 0xF1444588, 0x6563BA05, 0xC989B7CA, 0xE606165B, 0xA0730CC0, 0x504870D9, 0x2FA24E77,
    0x09A18F8E, 0xD7247F6A, 0x8A3BC54C, 0x01596B6E, 0x92B2C984, 0x4686F736, 0x4C70F697, 0x58882776, 0x5F161BE1, 0x3FD1FE72,
    0xCE56F454, 0xCAE7FD46, 0x12704DF4, 0x06695AA4, 0x0B40AF36, 0x03653F47, 0x5EBC0DF0, 0x437DDD7D, 0x5B0FC684, 0x744768B7,
    0x9B48E592,
};
inline const char *weather_name(uint32_t h) {
    for (const auto &w : weather_types)
        if (w.hash == h) return w.label;
    return nullptr;
}

struct time_preset { const char *label; int h, m; };
inline constexpr time_preset time_presets[] = {
    {"Dawn (06:00)", 6, 0}, {"Morning (09:00)", 9, 0}, {"Noon (12:00)", 12, 0}, {"Afternoon (15:00)", 15, 0},
    {"Evening (18:00)", 18, 0}, {"Sunset (20:00)", 20, 0}, {"Night (22:00)", 22, 0}, {"Midnight (00:00)", 0, 0},
};

// Particle effects: asset and effect names (joaat at runtime). "seen" = the pair is used together in the game's
// scripts; the others are effect names from the game's data under a script-used asset.
struct fx_t { const char *label; const char *asset; const char *fx; bool seen; };
inline constexpr fx_t effects[] = {
    {"Engine Smoke", "scr_ie", "scr_ie_bdc_engine_smoke", true},
    {"Car Fire", "scr_act_race", "scr_act_race_gr_intro_car_fire", true},
    {"Shadowy Figure", "scr_arc_tl", "scr_arc_tl_shadowy_figure", true},
    {"Exhaust Flames", "scr_csc_psp", "scr_csc_psp_launch_exhaust_flames", true},
    {"Blood In The Water", "scr_cs", "scr_cs_treasure_hunter_water_blood", true},
    {"Scuba Breath", "scr_water", "scr_ped_breath_scuba", true},
    {"Dye Smoke", "scr_ie_hha", "scr_ie_hha_veh_smoke", true},
    {"Crop Duster Spray", "scr_scs", "scr_scs_monster_man_duster_spray_1a", true},
    {"Pollen Dust", "scr_css_ape", "scr_css_ape_dust_pollen", true},
    {"Pollen Shot", "scr_css_ape", "scr_css_ape_dust_pollen_shot", true},
    {"Fire Hydrant Spray", "scr_water", "scr_water_fire_hydrant", false},
    {"Firework Launch", "scr_csc_psp", "scr_csc_psp_launch_firework", false},
    {"Fist Impact", "scr_css_fmm", "scr_css_fmm_fist_impact", false},
    {"Lab Explosion", "scr_cont", "scr_cont_deal_tip_sll_lab_exp", false},
    {"Fluttering Cash", "scr_ie_hha", "scr_ie_hha_cash_fluttering", false},
    {"Crop Dusting", "scr_scs", "scr_scs_crop_dusting", false},
    {"Candle Flame", "scr_arc_tl", "scr_arc_tl_candle_flame_flare", false},
    {"Shadow Smoke", "scr_arc_tl", "scr_arc_tl_shadow_smoke", false},
};
constexpr int effect_count = static_cast<int>(sizeof(effects) / sizeof(effects[0]));

// Colour themes for what this module draws (HUD panels). The menu itself draws with vmenu.hpp's fixed colours until
// it reads menu_theme().
struct theme_t { const char *name; ImU32 header, accent, panel; };
inline const theme_t themes[] = {
    {"VI Blue", IM_COL32(18, 64, 150, 245), IM_COL32(93, 182, 229, 255), IM_COL32(0, 0, 0, 160)},
    {"Classic Cyan", IM_COL32(0, 200, 220, 245), IM_COL32(0, 255, 255, 255), IM_COL32(10, 10, 10, 170)},
    {"Vice Neon", IM_COL32(220, 40, 150, 245), IM_COL32(255, 68, 168, 255), IM_COL32(12, 6, 20, 170)},
    {"Coastal Sunset", IM_COL32(240, 120, 40, 245), IM_COL32(255, 170, 70, 255), IM_COL32(20, 10, 8, 170)},
    {"Black & Red", IM_COL32(170, 20, 20, 245), IM_COL32(240, 60, 60, 255), IM_COL32(0, 0, 0, 180)},
    {"Black & Green", IM_COL32(20, 140, 50, 245), IM_COL32(80, 230, 110, 255), IM_COL32(0, 0, 0, 180)},
    {"Elegant Purple", IM_COL32(100, 40, 170, 245), IM_COL32(180, 120, 255, 255), IM_COL32(8, 4, 16, 175)},
    {"Halloween", IM_COL32(230, 110, 0, 245), IM_COL32(255, 150, 20, 255), IM_COL32(10, 4, 0, 180)},
};
constexpr int theme_count = static_cast<int>(sizeof(themes) / sizeof(themes[0]));

// ---------------------------------------------------------------- settings (VIMenu-World.ini next to the add-on)

struct settings_t {
    // Display Settings
    int speedo = 0;      // Off, KM/h, MPH, Both
    int speedo_pos = 0;  // Bottom Right, Bottom Middle
    bool location = false, clock = false;
    int forecast = 0;    // Off, Compact
    int theme = 0;
    // Weather & Time
    int lapse_speed = 10;
    float bullet_scale = 0.35f;
    int cycle_secs = 120;
    bool pc_clock = false; // Follow PC Clock (idea from ViceHook, MIT)
    // Prop Spawner
    bool prop_frozen = true, prop_snap = true;
    float prop_dist = 4.0f;
    int prop_step = 1;
    std::vector<uint64_t> recent; // model ids, newest first
    std::vector<std::string> recent_names;
    // Filmmaker
    float cam_speed = 10.0f, cam_sens = 70.0f, cam_fov = 50.0f;
    bool cam_invert = false;
    float key_secs = 3.0f;
    int key_blend = 1, key_loop = 0;
    bool key_stay = true;
    // Developer
    bool dev_handles = false, dev_models = false, dev_ticks = false;
    // Misc
    bool autosave = true;
};
inline settings_t S;
inline bool g_loaded = false;
inline std::string g_saved_snapshot;
inline DWORD g_save_check = 0;
inline std::string g_settings_note;

inline std::wstring module_dir() {
    HMODULE h = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&module_dir), &h);
    wchar_t path[MAX_PATH] = {};
    GetModuleFileNameW(h, path, MAX_PATH);
    std::wstring p = path;
    const size_t cut = p.find_last_of(L"\\/");
    return cut == std::wstring::npos ? std::wstring() : p.substr(0, cut + 1);
}
inline std::wstring settings_path() { return module_dir() + L"VIMenu-World.ini"; }
inline std::wstring sets_path() { return module_dir() + L"VIMenu-PropSets.txt"; }

inline std::string settings_text() {
    char b[1024];
    sprintf_s(b,
              "[VIMenu]\nRightAlign=%d\nSpeedometer=%d\nSpeedometerPos=%d\nLocation=%d\nClock=%d\nForecast=%d\nTheme=%d\n"
              "Coordinates=%d\nExperimental=%d\nTimelapseSpeed=%d\nBulletTimeScale=%.2f\nCycleSeconds=%d\nPropFrozen=%d\n"
              "PropSnap=%d\nPropDistance=%.1f\nPropStep=%d\nCamSpeed=%.1f\nCamSensitivity=%.1f\nCamFov=%.1f\nCamInvert=%d\n"
              "KeyframeSeconds=%.1f\nKeyframeBlend=%d\nKeyframeLoop=%d\nKeyframeStay=%d\nDevHandles=%d\nDevModels=%d\n"
              "DevTicks=%d\nAutoSave=%d\nFollowPcClock=%d\n",
              vm::g.right_side, S.speedo, S.speedo_pos, S.location, S.clock, S.forecast, S.theme, g_m.show_coords,
              g_m.experimental, S.lapse_speed, S.bullet_scale, S.cycle_secs, S.prop_frozen, S.prop_snap, S.prop_dist,
              S.prop_step, S.cam_speed, S.cam_sens, S.cam_fov, S.cam_invert, S.key_secs, S.key_blend, S.key_loop, S.key_stay,
              S.dev_handles, S.dev_models, S.dev_ticks, S.autosave, S.pc_clock);
    std::string s = b;
    for (size_t i = 0; i < S.recent.size(); ++i)
        s += "Recent=" + hex64(S.recent[i]) + "|" + (i < S.recent_names.size() ? S.recent_names[i] : std::string()) + "\n";
    return s;
}

inline bool save_settings() {
    FILE *f = nullptr;
    if (_wfopen_s(&f, settings_path().c_str(), L"wb") != 0 || !f) { g_settings_note = "could not write VIMenu-World.ini"; return false; }
    const std::string s = settings_text();
    fwrite(s.data(), 1, s.size(), f);
    fclose(f);
    g_saved_snapshot = s;
    g_settings_note = "saved to VIMenu-World.ini";
    return true;
}

inline void load_settings() {
    g_loaded = true;
    FILE *f = nullptr;
    if (_wfopen_s(&f, settings_path().c_str(), L"rb") != 0 || !f) { g_saved_snapshot = settings_text(); return; }
    char line[512];
    S.recent.clear();
    S.recent_names.clear();
    while (fgets(line, sizeof(line), f)) {
        char *eq = std::strchr(line, '=');
        if (!eq) continue;
        *eq = 0;
        const char *k = line;
        char *v = eq + 1;
        v[std::strcspn(v, "\r\n")] = 0;
        const int iv = std::atoi(v);
        const float fv = static_cast<float>(std::atof(v));
        if (!std::strcmp(k, "RightAlign")) vm::g.right_side = iv != 0;
        else if (!std::strcmp(k, "Speedometer")) S.speedo = std::clamp(iv, 0, 3);
        else if (!std::strcmp(k, "SpeedometerPos")) S.speedo_pos = std::clamp(iv, 0, 1);
        else if (!std::strcmp(k, "Location")) S.location = iv != 0;
        else if (!std::strcmp(k, "Clock")) S.clock = iv != 0;
        else if (!std::strcmp(k, "Forecast")) S.forecast = std::clamp(iv, 0, 1);
        else if (!std::strcmp(k, "Theme")) S.theme = std::clamp(iv, 0, theme_count - 1);
        else if (!std::strcmp(k, "Coordinates")) g_m.show_coords = iv != 0;
        else if (!std::strcmp(k, "Experimental")) g_m.experimental = iv != 0;
        else if (!std::strcmp(k, "TimelapseSpeed")) S.lapse_speed = std::clamp(iv, 1, 120);
        else if (!std::strcmp(k, "BulletTimeScale")) S.bullet_scale = std::clamp(fv, 0.05f, 0.9f);
        else if (!std::strcmp(k, "CycleSeconds")) S.cycle_secs = std::clamp(iv, 10, 3600);
        else if (!std::strcmp(k, "PropFrozen")) S.prop_frozen = iv != 0;
        else if (!std::strcmp(k, "PropSnap")) S.prop_snap = iv != 0;
        else if (!std::strcmp(k, "PropDistance")) S.prop_dist = std::clamp(fv, 1.0f, 30.0f);
        else if (!std::strcmp(k, "PropStep")) S.prop_step = std::clamp(iv, 0, 4);
        else if (!std::strcmp(k, "CamSpeed")) S.cam_speed = std::clamp(fv, 1.0f, 100.0f);
        else if (!std::strcmp(k, "CamSensitivity")) S.cam_sens = std::clamp(fv, 10.0f, 200.0f);
        else if (!std::strcmp(k, "CamFov")) S.cam_fov = std::clamp(fv, 10.0f, 120.0f);
        else if (!std::strcmp(k, "CamInvert")) S.cam_invert = iv != 0;
        else if (!std::strcmp(k, "KeyframeSeconds")) S.key_secs = std::clamp(fv, 0.5f, 60.0f);
        else if (!std::strcmp(k, "KeyframeBlend")) S.key_blend = std::clamp(iv, 0, 2);
        else if (!std::strcmp(k, "KeyframeLoop")) S.key_loop = std::clamp(iv, 0, 2);
        else if (!std::strcmp(k, "KeyframeStay")) S.key_stay = iv != 0;
        else if (!std::strcmp(k, "DevHandles")) S.dev_handles = iv != 0;
        else if (!std::strcmp(k, "DevModels")) S.dev_models = iv != 0;
        else if (!std::strcmp(k, "DevTicks")) S.dev_ticks = iv != 0;
        else if (!std::strcmp(k, "AutoSave")) S.autosave = iv != 0;
        else if (!std::strcmp(k, "FollowPcClock")) S.pc_clock = iv != 0;
        else if (!std::strcmp(k, "Recent") && S.recent.size() < 30) {
            char *bar = std::strchr(v, '|');
            if (bar) *bar = 0;
            const uint64_t id = std::strtoull(v, nullptr, 16);
            if (id) { S.recent.push_back(id); S.recent_names.push_back(bar ? bar + 1 : ""); }
        }
    }
    fclose(f);
    g_saved_snapshot = settings_text();
    g_settings_note = "loaded VIMenu-World.ini";
}

inline void reset_settings() {
    const bool keep_auto = S.autosave;
    S = settings_t();
    S.autosave = keep_auto;
    vm::g.right_side = false;
    g_m.show_coords = false;
    g_settings_note = "settings back to defaults";
}

inline const theme_t &menu_theme() { return themes[std::clamp(S.theme, 0, theme_count - 1)]; }

// ---------------------------------------------------------------- polled game state

struct clock_state {
    poller h, m, next_weather;
    int hour = -1, minute = -1;
    uint32_t next = 0;
    void tick() {
        // Read while something shows the clock (the HUD's clock or forecast, the menu's World page): 2 reads a second
        // saved while the menu is closed with no clock on screen.
        const bool shown = S.clock || S.forecast || vm::g.open;
        if (h.step(N("GET_CLOCK_HOURS"), {}, 1000, shown)) hour = static_cast<int32_t>(h.r[0]);
        if (m.step(N("GET_CLOCK_MINUTES"), {}, 1000, shown)) minute = static_cast<int32_t>(m.r[0]);
        if (next_weather.step(N("_GET_NEXT_WEATHER_TYPE_HASH_NAME"), {}, 3000, S.forecast != 0))
            next = static_cast<uint32_t>(next_weather.r[0]);
    }
    std::string text() const {
        if (hour < 0) return "--:--";
        char b[16];
        sprintf_s(b, "%02d:%02d", hour, std::max(0, minute));
        return b;
    }
};
inline clock_state g_clock;

// ---------------------------------------------------------------- Weather & Time

struct world_state {
    int weather = 0;       // 0 = dynamic, else weather_types[weather - 1]
    uint32_t forced = 0;   // the weather hash we set last (0 = game's)
    int set_hour = 12;
    int preset = 0;
    int blackout = 0;      // Off, City Lights Out
    int cycle = 0;         // Default, Random, Auto Cycle, Roulette
    DWORD cycle_next = 0;
    bool weather_frozen = false;
    bool lapse = false;
    DWORD lapse_next = 0;
    int speed = 0;         // index into game_speeds
    bool bullet = false, bullet_on = false;
    float rain = -1.0f;
    int unnamed = 0;
    held h_blackout;
    held h_pc_clock;            // Follow PC Clock's SET_CLOCK_TIME, held
    int pc_h = -1, pc_m = -1;   // the PC time it holds now (logged when it changes)
};
inline world_state W;
inline constexpr float game_speeds[] = {1.0f, 0.75f, 0.5f, 0.25f, 0.1f};

inline void set_weather(uint32_t hash) {
    if (call(N("SET_WEATHER_TYPE"), {hash, 1, 1, 1, f32(g_m.weather_secs), 0, 1})) W.forced = hash;
}
inline void set_weather_index(int i) {
    i = ((i % weather_count) + weather_count) % weather_count;
    W.weather = i + 1;
    set_weather(weather_types[i].hash);
}
inline void dynamic_weather() {
    call("CLEAR_OVERRIDE_WEATHER", args());
    call("CLEAR_WEATHER_TYPE_PERSIST", args());
    if (W.weather_frozen) { W.weather_frozen = false; call("_SET_WEATHER_TYPE_FROZEN", args().i(0)); }
    W.weather = 0;
    W.forced = 0;
    W.cycle = 0;
}
inline void set_clock(int h, int m) {
    call("SET_CLOCK_TIME", args().i(static_cast<uint64_t>(h)).i(static_cast<uint64_t>(m)).i(0).i(0));
    g_clock.hour = h;
    g_clock.minute = m;
}
inline void set_game_speed(float s) {
    g_m.time_scale = s;
    call("SET_TIME_SCALE", args().f(s));
}

inline void world_tick() {
    const DWORD now = GetTickCount();
    // Blackout: the far city lights off, asked again every 2 s (the game may switch them back).
    W.h_blackout.set(N("_DISABLE_FAR_ARTIFICIAL_LIGHTS"), W.blackout == 1, {1}, 2000);
    // Follow PC Clock (idea from ViceHook, MIT; ViceHook sets the clock from GetLocalTime every tick): the game clock
    // held at the PC's hour and minute with SET_CLOCK_TIME(h, m, 0, 0) (named in natives.hpp, 4 slots, as Set Time
    // calls it; not async, not kept per script), asked again every 500 ms and restarted when the minute changes. Seconds
    // stay 0 so the call (and its log line) changes once a minute, not every second. It wins over Set Time, Preset
    // Time and Time-lapse while on (Time-lapse is switched off with it). Saved in VIMenu-World.ini (FollowPcClock).
    {
        SYSTEMTIME t;
        GetLocalTime(&t);
        const bool on = S.pc_clock && g_me.have;
        W.h_pc_clock.set(N("SET_CLOCK_TIME"), on, {static_cast<uint64_t>(t.wHour), static_cast<uint64_t>(t.wMinute), 0, 0}, 500);
        if (on && (t.wHour != W.pc_h || t.wMinute != W.pc_m)) {
            W.pc_h = t.wHour;
            W.pc_m = t.wMinute;
            g_clock.hour = t.wHour;
            g_clock.minute = t.wMinute;
            char b[96];
            sprintf_s(b, "follow PC clock: game clock set to %02d:%02d (PC time)", t.wHour, t.wMinute);
            wlog(b);
        }
        if (!on) W.pc_h = W.pc_m = -1;
    }
    if (W.lapse && now >= W.lapse_next) {
        W.lapse_next = now + 250;
        // lapse_speed game minutes per real second, a quarter of it every 250 ms.
        call("ADD_TO_CLOCK_TIME", args().i(0).i(0).i(static_cast<uint64_t>(S.lapse_speed * 15)));
    }
    if ((W.cycle == 2 || W.cycle == 3) && now >= W.cycle_next) {
        W.cycle_next = now + static_cast<DWORD>(S.cycle_secs) * 1000;
        if (W.cycle == 2) set_weather_index(W.weather);  // weather is 1-based: W.weather = next index
        else set_weather_index(static_cast<int>(frand(0.0f, static_cast<float>(weather_count) - 0.01f)));
    }
    // Bullet time: slow motion while the right mouse button (aim) is held.
    const bool want_bullet = W.bullet && !vm::g.open && game_focused() && key_down(VK_RBUTTON);
    if (want_bullet != W.bullet_on) {
        W.bullet_on = want_bullet;
        call("SET_TIME_SCALE", args().f(want_bullet ? S.bullet_scale : g_m.time_scale));
    }
}

// ---------------------------------------------------------------- Snow On The Ground

// Ported from Kerosene (github.com/ACDevkit/Kerosene, MIT; src/weather.cpp kSnowReaderRva / snowOk / setSnowLevel,
// research/weather/NOTES.md "Snow"). The game's snow level (GET_SNOW_LEVEL; read by about 20 systems: snow on cars,
// specks on the ground, a shader value) is worked out every frame in FUN_141f6d020 as
//   override (float at image+0xAB46408) >= 0 ? override : the blend of the previous and next weather's Snow value.
// The game sets the override to -0.01 (0xBC23D70A) once, in FUN_1415ddcb0, and nothing else writes it; no native sets
// it (VISE's MISC::SET_SNOW, 0x670513015E5CCC78, calls FUN_143e95850, which writes a hashed table elsewhere). Snow On The
// Ground writes the override after checking the reader's first 12 bytes (sub rsp,28h; vmovss xmm0,[rip+08BD93DCh]:
// 0x1F6D02C + 0x08BD93DC = 0xAB46408), and when switched off puts back the value it found. Only weather.xml's HAIL has
// Snow in its data, and the game remaps HAIL to AM_HAIL, which does not exist: hail does nothing in this build (our
// weather lists do not offer it). No falling flakes: Kerosene draws those with the hail timecycle module, not ported.
constexpr uint32_t snow_reader_rva = 0x01F6D020u;
constexpr uint32_t snow_override_rva = 0x0AB46408u;
inline constexpr uint8_t snow_reader[12] = {0x48, 0x83, 0xEC, 0x28, 0xC5, 0xFA, 0x10, 0x05, 0xDC, 0x93, 0xBD, 0x08};
struct snow_state {
    bool on = false;
    float amount = 0.8f;    // Kerosene's levels: Flurries 0.4, Light 0.6, Medium 0.8, Heavy 1.0
    bool have_original = false;
    float original = -0.01f; // the value found before the first write, put back when off
    float wrote = 0.0f;
    DWORD check_at = 0;     // while on: every 2 s, put it back if the game reset it (a new session runs FUN_1415ddcb0)
    int put_back = 0;
    int level_slot = -1;    // GET_SNOW_LEVEL a second after a change: what the game made of it
    DWORD level_at = 0;
    std::string note;
};
inline snow_state g_snow;

// The override's address, or 0 with the reason in `why`.
inline uint64_t snow_address(const char **why) {
    const uint64_t b = title::base(why);
    if (!b) return 0;
    if (!title::code_is(b, snow_reader_rva, snow_reader, sizeof(snow_reader))) {
        *why = "the game's snow code (image+0x1F6D020) is not the bytes 1.0.2.1 has there";
        return 0;
    }
    if (!title::pages_ok(b + snow_override_rva, 4, true)) { *why = "the snow value (image+0xAB46408) is not writable"; return 0; }
    return b + snow_override_rva;
}
inline std::string fmt_f(float f) { char b[32]; sprintf_s(b, "%.2f", f); return b; }
inline void snow_say(const std::string &s) { g_snow.note = s; wlog("snow: " + s); }
// Writes `v` (checked first), reads it back, logs both; false if refused or the read-back differs.
inline bool snow_write(float v, const char *what) {
    const char *why = nullptr;
    const uint64_t a = snow_address(&why);
    if (!a) { snow_say(std::string("not written (") + what + "): " + why + "."); return false; }
    float before = 0.0f, after = 0.0f;
    if (!title::peek(a, &before, 4)) { snow_say(std::string("not written (") + what + "): the snow value cannot be read."); return false; }
    if (!g_snow.have_original) { g_snow.original = before; g_snow.have_original = true; }
    const bool ok = title::poke(a, &v, 4) && title::peek(a, &after, 4) && after == v;
    char b[200];
    sprintf_s(b, "%s: override at image+0xAB46408 %.2f -> %.2f, read back %.2f%s", what, before, v, after,
              ok ? "" : " (NOT what was written)");
    snow_say(b);
    g_snow.wrote = v;
    g_snow.level_at = GetTickCount() + 1000;
    return ok;
}
inline void snow_set(bool on) {
    if (on) {
        if (!snow_write(g_snow.amount, "on")) { g_snow.on = false; return; }
        g_snow.on = true;
        g_snow.check_at = GetTickCount() + 2000;
    } else {
        g_snow.on = false;
        if (g_snow.have_original) snow_write(g_snow.original, "off, the game's value back");
        g_snow.have_original = false;
    }
}
inline void snow_tick() {
    // What the game made of it: GET_SNOW_LEVEL (the level it worked out this frame) a second after each change.
    if (g_snow.level_slot < 0 && g_snow.level_at && GetTickCount() >= g_snow.level_at) {
        g_snow.level_slot = post("GET_SNOW_LEVEL", args());
        if (g_snow.level_slot < 0 && !usable("GET_SNOW_LEVEL")) g_snow.level_at = 0;
    }
    if (g_snow.level_slot >= 0 && finished(g_snow.level_slot)) {
        const bool done = g_ch.state(g_snow.level_slot) == tr::DONE;
        float lv = 0.0f;
        const uint32_t u = static_cast<uint32_t>(g_ch.rets(g_snow.level_slot)[0]);
        std::memcpy(&lv, &u, 4);
        g_ch.free(g_snow.level_slot);
        g_snow.level_slot = -1;
        g_snow.level_at = 0;
        wlog(done ? "snow: the game's snow level (GET_SNOW_LEVEL) is now " + fmt_f(lv) + " (override " + fmt_f(g_snow.wrote) + ")"
                  : std::string("snow: GET_SNOW_LEVEL was not answered by the host"));
    }
    if (!g_snow.on || GetTickCount() < g_snow.check_at) return;
    g_snow.check_at = GetTickCount() + 2000;
    const char *why = nullptr;
    const uint64_t a = snow_address(&why);
    float now = 0.0f;
    if (!a || !title::peek(a, &now, 4)) { g_snow.on = false; snow_say(std::string("off: ") + (why ? why : "the snow value cannot be read")); return; }
    if (now != g_snow.amount && ++g_snow.put_back <= 20) snow_write(g_snow.amount, "put back (the game reset it)");
}

// ---------------------------------------------------------------- nearby entities

// The vehicles and peds around the player: GET_CLOSEST_VEHICLE / GET_CLOSEST_PED at sample points (the centre, a
// ring at 25 m and one at 50 m), deduplicated, without the player's ped and vehicle. (GET_PED_NEARBY_* fill a script
// VM array the channel cannot provide.)
inline uint64_t g_ped_out[64][2];
struct scanner {
    struct query { int slot = -1; int kind = 0; int buf = -1; vec at; float r = 20.0f; bool done = false; };
    bool busy = false;
    std::vector<query> qs;
    std::vector<ent> veh, peds;
    DWORD done_at = 0;
    std::vector<std::function<void()>> then;
    void start(std::function<void()> f = {}) {
        if (f) then.push_back(std::move(f));
        if (busy || !g_me.have) return;
        busy = true;
        qs.clear();
        veh.clear();
        peds.clear();
        std::vector<std::pair<vec, float>> pts = {{g_me.pos, 20.0f}};
        for (int i = 0; i < 8; ++i) {
            const float a = static_cast<float>(i) * 0.785398f;
            pts.push_back({{g_me.pos.x + std::cos(a) * 25.0f, g_me.pos.y + std::sin(a) * 25.0f, g_me.pos.z}, 20.0f});
        }
        for (int i = 0; i < 12; ++i) {
            const float a = static_cast<float>(i) * 0.523599f;
            pts.push_back({{g_me.pos.x + std::cos(a) * 50.0f, g_me.pos.y + std::sin(a) * 50.0f, g_me.pos.z}, 25.0f});
        }
        int b = 0;
        for (const auto &pt : pts) {
            query qv; qv.kind = 0; qv.at = pt.first; qv.r = pt.second; qs.push_back(qv);
            query qp; qp.kind = 1; qp.at = pt.first; qp.r = pt.second; qp.buf = b++; qs.push_back(qp);
        }
    }
    static void add_unique(std::vector<ent> &v, ent e) {
        if (!e.ok() || e == me_ent() || e == car_ent()) return;
        if (std::find(v.begin(), v.end(), e) == v.end()) v.push_back(e);
    }
    void tick() {
        if (!busy) return;
        int in_flight = 0, open = 0;
        for (auto &q : qs) {
            if (q.slot >= 0) {
                if (!finished(q.slot)) { ++in_flight; ++open; continue; }
                const bool ok = g_ch.state(q.slot) == tr::DONE;
                const uint64_t *r = g_ch.rets(q.slot);
                if (ok && q.kind == 0) add_unique(veh, {r[0], r[1]});
                if (ok && q.kind == 1 && static_cast<uint32_t>(r[0])) add_unique(peds, {g_ped_out[q.buf][0], g_ped_out[q.buf][1]});
                g_ch.free(q.slot);
                q.slot = -1;
                q.done = true;
                continue;
            }
            if (q.done) continue;
            ++open;
            if (in_flight >= 8) continue;
            if (q.kind == 0) {
                q.slot = post("GET_CLOSEST_VEHICLE", args().p(q.at).f(q.r).i(0).i(70));
            } else {
                g_ped_out[q.buf][0] = g_ped_out[q.buf][1] = 0;
                // (position, radius, 0, 1, &ped, 0, 1, 0, 0) as 0x... scripts call it.
                q.slot = post("GET_CLOSEST_PED", args().p(q.at).f(q.r).i(0).i(1).i(reinterpret_cast<uint64_t>(g_ped_out[q.buf])).i(0).i(1).i(0).i(0));
            }
            if (q.slot >= 0) ++in_flight;
            else if (!g_ch.get() || !usable(N(q.kind == 0 ? "GET_CLOSEST_VEHICLE" : "GET_CLOSEST_PED"))) q.done = true;
        }
        if (open == 0) {
            busy = false;
            done_at = GetTickCount();
            auto fs = std::move(then);
            then.clear();
            for (auto &f : fs) f();
        }
    }
};
inline scanner g_scan;
inline std::string g_fun_note;

// ---------------------------------------------------------------- Prop Spawner (our own object spawner)

struct prop {
    ent h;
    uint64_t model = 0;
    std::string name;
    vec pos, rot;
    bool frozen = true;
};
struct spawn_req {
    uint64_t model = 0;
    std::string name;
    vec pos, rot;
    bool frozen = true, snap = false, dynamic = false;
    int tag = 0;  // 0 my props, 1 raining props, 2 a prop set
    int set = -1;
};
struct prop_set { std::string name; std::vector<prop> props; std::vector<ent> placed; };

struct prop_spawner {
    std::vector<spawn_req> q;
    spawn_req cur;
    int step = 0, slot = -1;
    uint64_t task = 0;
    DWORD deadline = 0, next = 0;
    std::string note;
    std::vector<prop> props;  // my props (this session)
    std::vector<ent> rain;    // raining props, oldest first
    int sel = -1;

    bool request(spawn_req r) {
        if (q.size() >= 64 || !r.model) return false;
        q.push_back(std::move(r));
        return true;
    }
    void done(ent h) {
        std::vector<nstep> s;
        s.push_back(St("SET_ENTITY_ROTATION", args().e(h).p(cur.rot).i(2).i(0)));
        if (cur.frozen) s.push_back(St("FREEZE_ENTITY_POSITION", args().e(h).i(1)));
        if (cur.snap) s.push_back(St("PLACE_OBJECT_ON_GROUND_PROPERLY", args().e(h).i(0).i(0)));
        if (cur.dynamic) {
            s.push_back(St("SET_ENTITY_DYNAMIC", args().e(h).i(1)));
            s.push_back(St("ACTIVATE_PHYSICS", args().e(h)));
        }
        s.push_back(St("SET_MODEL_AS_NO_LONGER_NEEDED", args().i(cur.model)));
        g_jobs.add(std::move(s));
        if (cur.tag == 1) {
            rain.push_back(h);
            while (rain.size() > 20) { delete_entity(rain.front()); rain.erase(rain.begin()); }
            return;
        }
        prop p;
        p.h = h; p.model = cur.model; p.name = cur.name; p.pos = cur.pos; p.rot = cur.rot; p.frozen = cur.frozen;
        props.push_back(p);
        if (cur.tag == 2) on_set_placed(cur.set, h);
        note = "spawned " + cur.name;
    }
    std::function<void(int, ent)> set_placed;
    void on_set_placed(int set, ent h) { if (set_placed) set_placed(set, h); }
    void tick() {
        const DWORD now = GetTickCount();
        if (!step) {
            if (q.empty() || !g_me.have) return;
            cur = q.front();
            q.erase(q.begin());
            if (!call("REQUEST_MODEL", args().i(cur.model).i(0))) { note = "the channel is busy"; return; }
            step = 1;
            deadline = now + 8000;
            next = now;
            if (cur.tag != 1) note = "loading " + cur.name + "...";
            return;
        }
        if (now > deadline) {
            if (slot >= 0) g_ch.free(slot);
            slot = -1;
            note = cur.name + (step == 3 ? ": the game made no object" : ": timed out (not a prop on this build?)");
            step = 0;
            return;
        }
        if (slot >= 0) {
            if (!finished(slot)) return;
            const bool ok = g_ch.state(slot) == tr::DONE;
            const uint64_t r0 = g_ch.rets(slot)[0];
            g_ch.free(slot);
            slot = -1;
            if (!ok) { note = cur.name + ": refused by the host"; step = 0; return; }
            if (step == 1 && static_cast<uint32_t>(r0)) {
                // _CREATE_OBJECT_ASYNC(model, position (2), 1, 1, 0, 0, 1, 0, 0, call site) as the scripts call it.
                std::vector<uint64_t> a = {cur.model};
                pack(a, cur.pos);
                for (uint64_t b : {1ull, 1ull, 0ull, 0ull, 1ull, 0ull, 0ull, 1443ull}) a.push_back(b);
                slot = g_ch.post(&create_object_async, a);
                step = 2;
                return;
            }
            if (step == 2) { task = r0; step = 3; }
        }
        if (now < next) return;
        next = now + 100;
        if (step == 1 && slot < 0) slot = post("HAS_MODEL_LOADED", args().i(cur.model));
        else if (step == 3) {
            uint64_t h[2];
            if (read16(task + 0x28, h) && (h[0] | h[1])) { step = 0; done({h[0], h[1]}); }
        }
    }
};
inline prop_spawner g_props;

inline std::vector<prop_set> g_sets;
inline int g_set_sel = -1;
inline bool g_sets_loaded = false;

inline void save_sets() {
    FILE *f = nullptr;
    if (_wfopen_s(&f, sets_path().c_str(), L"wb") != 0 || !f) return;
    for (const auto &s : g_sets) {
        fprintf(f, "set|%s\n", s.name.c_str());
        for (const auto &p : s.props)
            fprintf(f, "prop|%016llX|%s|%.3f|%.3f|%.3f|%.2f|%.2f|%.2f|%d\n", static_cast<unsigned long long>(p.model), p.name.c_str(),
                    p.pos.x, p.pos.y, p.pos.z, p.rot.x, p.rot.y, p.rot.z, p.frozen ? 1 : 0);
    }
    fclose(f);
}
inline void load_sets() {
    g_sets_loaded = true;
    FILE *f = nullptr;
    if (_wfopen_s(&f, sets_path().c_str(), L"rb") != 0 || !f) return;
    char line[512];
    while (fgets(line, sizeof(line), f)) {
        line[std::strcspn(line, "\r\n")] = 0;
        std::vector<std::string> t;
        char *ctx = nullptr;
        for (char *tok = strtok_s(line, "|", &ctx); tok; tok = strtok_s(nullptr, "|", &ctx)) t.push_back(tok);
        if (t.size() == 2 && t[0] == "set") { prop_set s; s.name = t[1]; g_sets.push_back(s); }
        else if (t.size() == 10 && t[0] == "prop" && !g_sets.empty()) {
            prop p;
            p.model = std::strtoull(t[1].c_str(), nullptr, 16);
            p.name = t[2];
            p.pos = {static_cast<float>(std::atof(t[3].c_str())), static_cast<float>(std::atof(t[4].c_str())), static_cast<float>(std::atof(t[5].c_str()))};
            p.rot = {static_cast<float>(std::atof(t[6].c_str())), static_cast<float>(std::atof(t[7].c_str())), static_cast<float>(std::atof(t[8].c_str()))};
            p.frozen = t[9] == "1";
            if (p.model) g_sets.back().props.push_back(p);
        }
    }
    fclose(f);
}

inline void remember_recent(uint64_t model, const std::string &name) {
    for (size_t i = 0; i < S.recent.size(); ++i)
        if (S.recent[i] == model) {
            S.recent.erase(S.recent.begin() + static_cast<long>(i));
            if (i < S.recent_names.size()) S.recent_names.erase(S.recent_names.begin() + static_cast<long>(i));
            break;
        }
    S.recent.insert(S.recent.begin(), model);
    S.recent_names.insert(S.recent_names.begin(), name);
    if (S.recent.size() > 30) { S.recent.resize(30); S.recent_names.resize(30); }
}

inline void spawn_prop(uint64_t model, const std::string &name) {
    spawn_req r;
    r.model = model;
    r.name = name;
    r.pos = ahead_of(S.prop_dist);
    r.rot = {0, 0, g_me.heading};
    r.frozen = S.prop_frozen;
    r.snap = S.prop_snap;
    r.dynamic = !S.prop_frozen;
    if (g_props.request(r)) remember_recent(model, name);
}
inline void delete_all_props() {
    for (const auto &p : g_props.props) delete_entity(p.h);
    g_props.props.clear();
    g_props.sel = -1;
    for (auto &s : g_sets) s.placed.clear();
    g_props.note = "deleted all your props";
}
inline void apply_prop(const prop &p) {
    call("SET_ENTITY_COORDS_NO_OFFSET", args().e(p.h).p(p.pos).i(0).i(1).i(1).f(-1.0f));
    call("SET_ENTITY_ROTATION", args().e(p.h).p(p.rot).i(2).i(0));
}

inline constexpr float step_m[] = {0.05f, 0.1f, 0.5f, 1.0f, 5.0f};
inline constexpr float step_deg[] = {1.0f, 5.0f, 15.0f, 45.0f, 90.0f};

// ---------------------------------------------------------------- World Chaos

struct chaos_state {
    bool freeze_traffic = false, zero_g = false, black_hole = false, magnet = false, panic = false;
    bool meteors = false, rain_props = false;
    std::vector<ent> frozen, floating;
    DWORD meteor_next = 0, rain_next = 0, pull_next = 0;
    size_t pull_at = 0;
    struct pull { int slot = -1; ent e; };
    std::vector<pull> pulls;
    held h_panic;
    float hole_speed = 20.0f;
};
inline chaos_state C;

inline bool chaos_continuous() { return C.freeze_traffic || C.zero_g || C.black_hole || C.magnet; }

inline void apply_continuous() {
    if (C.freeze_traffic)
        for (const auto &v : g_scan.veh)
            if (std::find(C.frozen.begin(), C.frozen.end(), v) == C.frozen.end()) {
                C.frozen.push_back(v);
                g_jobs.add1("FREEZE_ENTITY_POSITION", args().e(v).i(1));
            }
    if (C.zero_g) {
        std::vector<ent> all = g_scan.veh;
        all.insert(all.end(), g_scan.peds.begin(), g_scan.peds.end());
        for (const auto &e : all)
            if (std::find(C.floating.begin(), C.floating.end(), e) == C.floating.end()) {
                C.floating.push_back(e);
                g_jobs.add({St("SET_ENTITY_HAS_GRAVITY", args().e(e).i(0)), St("SET_ENTITY_VELOCITY", args().e(e).p({0, 0, 1.5f}))});
            }
    }
}
inline void unfreeze_traffic() {
    for (const auto &v : C.frozen) g_jobs.add1("FREEZE_ENTITY_POSITION", args().e(v).i(0));
    C.frozen.clear();
}
inline void restore_gravity() {
    for (const auto &e : C.floating) g_jobs.add1("SET_ENTITY_HAS_GRAVITY", args().e(e).i(1));
    C.floating.clear();
}

inline void each_nearby(int what, std::function<void(ent)> f, const char *done_note) {
    std::string note = done_note;
    g_fun_note = "looking around...";
    g_scan.start([what, f, note] {
        int n = 0;
        if (what & 1) for (const auto &v : g_scan.veh) { f(v); ++n; }
        if (what & 2) for (const auto &p : g_scan.peds) { f(p); ++n; }
        g_fun_note = note + " (" + std::to_string(n) + ")";
    });
}

inline void explosion_at(vec at, int type) {
    std::vector<uint64_t> a;
    pack(a, at);
    a.push_back(static_cast<uint64_t>(type));
    a.push_back(f32(1.0f));
    a.push_back(1);
    a.push_back(0);
    a.push_back(f32(1.0f));
    call(N("ADD_EXPLOSION"), a);
}

inline void chaos_tick() {
    const DWORD now = GetTickCount();
    const bool x = g_m.experimental;
    if (chaos_continuous() && !g_scan.busy && now - g_scan.done_at > 2000) g_scan.start(apply_continuous);
    // Panic: every ambient ped flees, each frame while on (the player ped as the scripts pass it).
    C.h_panic.set(N("SET_ALL_RANDOM_PEDS_FLEE_THIS_FRAME"), C.panic && g_me.have, {g_me.ped[0], g_me.ped[1]}, 0);
    if (C.meteors && x && g_me.have && now >= C.meteor_next) {
        C.meteor_next = now + 450;
        const float a = frand(0.0f, 6.2832f), r = frand(10.0f, 60.0f);
        explosion_at({g_me.pos.x + std::cos(a) * r, g_me.pos.y + std::sin(a) * r, g_me.pos.z}, g_m.explosion_type);
    }
    if (C.rain_props && x && g_me.have && now >= C.rain_next && g_props.q.size() < 4) {
        C.rain_next = now + 1200;
        const int n = static_cast<int>(sizeof(object_models) / sizeof(object_models[0]));
        const int i = std::min(n - 1, static_cast<int>(frand(0.0f, static_cast<float>(n))));
        const float a = frand(0.0f, 6.2832f), r = frand(3.0f, 25.0f);
        spawn_req q;
        q.model = object_models[i].id;
        q.name = object_models[i].label;
        q.pos = {g_me.pos.x + std::cos(a) * r, g_me.pos.y + std::sin(a) * r, g_me.pos.z + 30.0f};
        q.rot = {frand(-90, 90), frand(-90, 90), frand(-180, 180)};
        q.frozen = false;
        q.dynamic = true;
        q.tag = 1;
        g_props.request(q);
    }
    // Black hole / magnet: read a few entities' positions, then push each toward the centre.
    for (auto &p : C.pulls) {
        if (p.slot < 0 || !finished(p.slot)) continue;
        const bool ok = g_ch.state(p.slot) == tr::DONE;
        const vec at = unpack(g_ch.rets(p.slot));
        g_ch.free(p.slot);
        p.slot = -1;
        if (!ok || !(C.black_hole || C.magnet)) continue;
        const vec centre = C.black_hole ? ahead_of(25.0f, 8.0f) : add(g_me.pos, {0, 0, 1.0f});
        const vec d = sub(centre, at);
        const float l = len(d);
        if (l < 0.5f || l > 120.0f) continue;
        const float k = std::min(C.hole_speed, l * 1.5f) / l;
        call("SET_ENTITY_VELOCITY", args().e(p.e).p(scale(d, k)));
    }
    C.pulls.erase(std::remove_if(C.pulls.begin(), C.pulls.end(), [](const chaos_state::pull &p) { return p.slot < 0; }), C.pulls.end());
    if ((C.black_hole || C.magnet) && now >= C.pull_next && C.pulls.size() < 6) {
        C.pull_next = now + 60;
        std::vector<ent> all = g_scan.veh;
        all.insert(all.end(), g_scan.peds.begin(), g_scan.peds.end());
        if (!all.empty()) {
            const ent e = all[C.pull_at++ % all.size()];
            chaos_state::pull p;
            p.e = e;
            p.slot = post("GET_ENTITY_COORDS", args().e(e).i(0));
            if (p.slot >= 0) C.pulls.push_back(p);
        }
    }
}

// ---------------------------------------------------------------- Particles

struct fx_player {
    int step = 0, slot = -1, fx_index = 0;
    bool looped = false, on_car = false;
    float size = 1.0f;
    uint64_t bone = 0;
    ent target;
    DWORD deadline = 0, next = 0;
    std::vector<uint64_t> loops;
    std::string note;
    void start(int i, bool loop, bool car) {
        if (step || !g_me.have) return;
        fx_index = i;
        looped = loop;
        on_car = car && g_me.in_vehicle;
        target = on_car ? car_ent() : me_ent();
        bone = 0;
        const uint32_t asset = joaat(effects[i].asset);
        if (!call("REQUEST_NAMED_PTFX_ASSET", args().i(asset))) { note = "the channel is busy"; return; }
        step = 1;
        deadline = GetTickCount() + 6000;
        note = std::string("loading ") + effects[i].label + "...";
    }
    void tick() {
        if (!step) return;
        const DWORD now = GetTickCount();
        if (now > deadline) {
            if (slot >= 0) g_ch.free(slot);
            slot = -1;
            step = 0;
            note = std::string(effects[fx_index].label) + ": the effect did not load";
            return;
        }
        const uint32_t asset = joaat(effects[fx_index].asset), fx = joaat(effects[fx_index].fx);
        if (slot >= 0) {
            if (!finished(slot)) return;
            const bool ok = g_ch.state(slot) == tr::DONE;
            const uint64_t r0 = g_ch.rets(slot)[0];
            g_ch.free(slot);
            slot = -1;
            if (!ok) { step = 0; note = "refused by the host"; return; }
            if (step == 1) { if (static_cast<uint32_t>(r0)) step = (looped && !on_car) ? 2 : 3; return; }
            if (step == 2) { bone = r0 & 0xFFFFFFFFull; step = 3; return; }
            if (step == 3) { step = 4; return; }
            if (step == 4) {
                if (looped) loops.push_back(r0 & 0xFFFFFFFFull);
                note = std::string(effects[fx_index].label) + (looped ? " on" : " played");
                step = 0;
                return;
            }
        }
        if (now < next) return;
        next = now + 100;
        if (step == 1) slot = post("HAS_NAMED_PTFX_ASSET_LOADED", args().i(asset));
        else if (step == 2) slot = post("GET_PED_BONE_INDEX", args().e(target).i(0));
        else if (step == 3) slot = post("USE_PARTICLE_FX_ASSET", args().i(asset));
        else if (step == 4) {
            if (looped)
                slot = post(&ptfx_looped_bone, args().i(fx).e(target).i(bone).p({0, 0, 0}).p({0, 0, 0}).f(size).f(0).f(0).f(0).i(1).i(0).v);
            else
                slot = post(&ptfx_at_coord, args().i(fx).p(ahead_of(2.0f)).p({0, 0, 0}).f(size).f(0).f(0).f(0).i(1).i(0).v);
        }
    }
    void stop_all() {
        for (uint64_t h : loops) g_jobs.add({St("STOP_PARTICLE_FX_LOOPED", args().i(h).i(0)), St("REMOVE_PARTICLE_FX", args().i(h).i(1))});
        loops.clear();
        note = "stopped the looped effects";
    }
};
inline fx_player g_fx;
inline int g_fx_sel = 0;

// ---------------------------------------------------------------- Population & Environment

struct env_state {
    bool reveal = false;
    int reveal_i = 0;
    vec reveal_at;
    int gravity = 0;
    float waves = 1.0f, water = 0.0f;
    float sea = 0.0f; // Sea Level: metres added to the game's water heights
    bool trains = true, road_pop = true;
    bool hide_fow = false, hide_fow_was = false; // Show Whole Map
    DWORD hide_fow_at = 0;
};
inline env_state E;
// Sea Level: native 0x0E6AB09603F21411 (_SET_SEA_LEVEL_OFFSET; VISE: _SET_GLOBAL_WATER_HEIGHT_OFFSET). Its body
// (image+0x4AA1D90) stores the float at image+0xA91D744; the game's water code adds that number to every water height it
// works out (next to the water manager at image+0x92DB3B0) and nothing else writes it. 0 is the game's own sea.
inline constexpr nat::native sea_level = {"_SET_SEA_LEVEL_OFFSET", 0x0E6AB09603F21411ull, 0x04A8FAF0u, 1, 0, "image+0x4AA1D90"};
constexpr int reveal_n = 49;          // 49 x 49 points
constexpr float reveal_step = 250.0f; // 12 km square around where you started it

inline void env_tick() {
    // Show Whole Map: SET_MINIMAP_HIDE_FOW(1) as the game's scripts call it (0 to end it), again every 5 s while on in case
    // the game turns it off; only with Experimental (the native's cells come from the scripts, it has not run here yet).
    const DWORD now = GetTickCount();
    const bool fow = E.hide_fow && g_m.experimental;
    if (fow && (!E.hide_fow_was || now - E.hide_fow_at >= 5000)) {
        if (call("SET_MINIMAP_HIDE_FOW", args().i(1))) {
            if (!E.hide_fow_was && g_log) g_log("vimenu: world: Show Whole Map on (SET_MINIMAP_HIDE_FOW 1)");
            E.hide_fow_at = now;
            E.hide_fow_was = true;
        }
    } else if (!fow && E.hide_fow_was) {
        call("SET_MINIMAP_HIDE_FOW", args().i(0));
        if (g_log) g_log("vimenu: world: Show Whole Map off (SET_MINIMAP_HIDE_FOW 0)");
        E.hide_fow_was = false;
    }
    if (!E.reveal) return;
    for (int k = 0; k < 12 && E.reveal_i < reveal_n * reveal_n; ++k) {
        const int ix = E.reveal_i % reveal_n, iy = E.reveal_i / reveal_n;
        const vec at = {E.reveal_at.x + (ix - reveal_n / 2) * reveal_step, E.reveal_at.y + (iy - reveal_n / 2) * reveal_step, 0.0f};
        // SET_MINIMAP_FOW_REVEAL_COORDINATE(position, 0x36548962) as the scripts call it.
        if (!call("SET_MINIMAP_FOW_REVEAL_COORDINATE", args().p(at).i(0x36548962))) break;
        ++E.reveal_i;
    }
    if (E.reveal_i >= reveal_n * reveal_n) E.reveal = false;
}

// ---------------------------------------------------------------- Filmmaker: freecam, target lock, shots, path

struct shot { vec pos, rot; float fov; };
struct freecam_t {
    bool on = false;
    int step = 0, slot = -1;
    uint32_t cam = 0;
    vec pos, rot;
    float fov = 50.0f, roll = 0.0f;
    DWORD last = 0, focus_next = 0, deadline = 0;
    bool dirty = false;
    std::string note;
    // target lock
    ent target;
    std::string target_name;
    bool look_at = false, orbit = false, pointing = false;
    float orbit_dist = 8.0f, orbit_speed = 20.0f, orbit_h = 2.0f, orbit_ang = 0.0f;
    vec tpos;
    poller tpoll;
    // F3
    bool f3_was = false;
    DWORD f3_since = 0;
    // shots and the camera path
    std::vector<shot> shots, keys;
    bool playing = false;
    float play_t = 0.0f;
    int play_dir = 1;
    shot before_play;

    void start() {
        if (on || step || !g_me.have) return;
        step = 1;
        deadline = GetTickCount() + 4000;
        pos = add(g_me.pos, {0, 0, 1.5f});
        rot = {0, 0, g_me.heading};
        fov = S.cam_fov;
        note = "starting the freecam...";
    }
    void stop(bool stay) {
        std::vector<nstep> s;
        s.push_back(St("RENDER_SCRIPT_CAMS", args().i(0).i(0).i(0).i(1).i(0).i(0)));
        if (cam) {
            if (pointing) s.push_back(St("STOP_CAM_POINTING", args().i(cam)));
            s.push_back(St("SET_CAM_ACTIVE", args().i(cam).i(0)));
            s.push_back(St("DESTROY_CAM", args().i(cam).i(0)));
        }
        s.push_back(St("CLEAR_FOCUS", args()));
        g_jobs.add(std::move(s));
        if (g_me.have) {
            if (stay) teleport(pos);
            call("FREEZE_ENTITY_POSITION", args().e(me_ent()).i(0));
        }
        on = false;
        playing = false;
        pointing = false;
        cam = 0;
        step = 0;
        if (slot >= 0) { g_ch.free(slot); slot = -1; }
        note = stay ? "you are where the camera was" : "freecam off";
    }
    void reset() { stop(false); note = "camera reset"; }
    void set_look_at(bool want) {
        look_at = want;
        if (!on || !cam) return;
        if (want && target.ok()) { call("POINT_CAM_AT_ENTITY", args().i(cam).e(target).p({0, 0, 0}).i(1)); pointing = true; }
        else if (pointing) { call("STOP_CAM_POINTING", args().i(cam)); pointing = false; }
    }
    shot current() const { return {pos, rot, fov}; }
    void go(const shot &s) { pos = s.pos; rot = s.rot; fov = s.fov; dirty = true; call("SET_CAM_FOV", args().i(cam).f(fov)); }
    void play() {
        if (!on || keys.size() < 2) { note = keys.size() < 2 ? "a path needs at least two keyframes" : "start the freecam first"; return; }
        before_play = current();
        playing = true;
        play_t = 0.0f;
        play_dir = 1;
        note = "playing the path";
    }
    void tick() {
        const DWORD now = GetTickCount();
        // F3: start / stop; held for a second when stopping: you stay where the camera is.
        const bool f3 = !vm::g.open && game_focused() && key_down(VK_F3);
        if (f3 && !f3_was) f3_since = now;
        if (!f3 && f3_was) {
            const bool held_long = now - f3_since > 700;
            if (on) stop(held_long);
            else start();
        }
        f3_was = f3;
        if (step) {
            if (now > deadline) { if (slot >= 0) g_ch.free(slot); slot = -1; step = 0; note = "the freecam did not start"; return; }
            if (slot >= 0) {
                if (!finished(slot)) return;
                const bool ok = g_ch.state(slot) == tr::DONE;
                const uint64_t r[2] = {g_ch.rets(slot)[0], g_ch.rets(slot)[1]};
                g_ch.free(slot);
                slot = -1;
                if (step == 1 && ok) { const vec c = unpack(r); if (c.x != 0 || c.y != 0) pos = c; step = 2; }
                else if (step == 2 && ok) { const vec rr = unpack(r); rot = {rr.x, 0, rr.z}; step = 3; }
                else if (step == 3) {
                    cam = ok ? static_cast<uint32_t>(r[0]) : 0;
                    if (!cam) { step = 0; note = "the game made no camera"; return; }
                    g_jobs.add({St("SET_CAM_COORD", args().i(cam).p(pos).i(1)), St("SET_CAM_ROT", args().i(cam).p(rot).i(2).i(1)),
                                St("SET_CAM_FOV", args().i(cam).f(fov)), St("SET_CAM_ACTIVE", args().i(cam).i(1)),
                                St("RENDER_SCRIPT_CAMS", args().i(1).i(0).i(0).i(1).i(0).i(0))});
                    call("FREEZE_ENTITY_POSITION", args().e(me_ent()).i(1));
                    step = 0;
                    on = true;
                    last = now;
                    note = "freecam on: W A S D, Q / E down / up, arrows look, Shift fast, Ctrl slow; F3 off (hold: stay there)";
                    if (look_at) set_look_at(true);
                    return;
                } else if (!ok) { step++; }
                return;
            }
            if (step == 1) slot = post("GET_GAMEPLAY_CAM_COORD", args());
            else if (step == 2) slot = post("GET_GAMEPLAY_CAM_ROT", args().i(2));
            else if (step == 3) slot = post("CREATE_CAMERA", args().i(0x19286A9).i(0));
            return;
        }
        if (!on || !cam) return;
        const float dt = std::min(0.1f, static_cast<float>(now - last) / 1000.0f);
        last = now;
        if (target.ok() && tpoll.step(N("GET_ENTITY_COORDS"), {target.a, target.b, 0}, 100)) tpos = unpack(tpoll.r);
        if (playing && keys.size() >= 2) {
            const float seg = std::max(0.5f, S.key_secs);
            const int nseg = static_cast<int>(keys.size()) - 1;
            play_t += dt / seg * static_cast<float>(play_dir);
            if (play_t >= static_cast<float>(nseg) || play_t < 0.0f) {
                if (S.key_loop == 1) play_t = 0.0f;
                else if (S.key_loop == 2) { play_dir = -play_dir; play_t = std::clamp(play_t, 0.0f, static_cast<float>(nseg)); }
                else {
                    playing = false;
                    play_t = static_cast<float>(nseg);
                    if (!S.key_stay) { go(before_play); note = "path done, back where you were"; return; }
                    note = "path done";
                }
            }
            const int i = std::clamp(static_cast<int>(play_t), 0, nseg - 1);
            float t = std::clamp(play_t - static_cast<float>(i), 0.0f, 1.0f);
            if (S.key_blend == 0) t = t < 1.0f ? 0.0f : 1.0f;            // Cut
            else if (S.key_blend == 2) t = t * t * (3.0f - 2.0f * t);   // Smooth
            pos = lerp(keys[i].pos, keys[i + 1].pos, t);
            rot = lerp_rot(keys[i].rot, keys[i + 1].rot, t);
            const float f = keys[i].fov + (keys[i + 1].fov - keys[i].fov) * t;
            if (std::fabs(f - fov) > 0.05f) { fov = f; call("SET_CAM_FOV", args().i(cam).f(fov)); }
            dirty = true;
        } else if (orbit && target.ok()) {
            orbit_ang += orbit_speed * dt;
            const float a = orbit_ang * 0.0174533f;
            pos = {tpos.x + std::cos(a) * orbit_dist, tpos.y + std::sin(a) * orbit_dist, tpos.z + orbit_h};
            if (!pointing) set_look_at(true);
            dirty = true;
        } else if (!vm::g.open && game_focused()) {
            float sp = S.cam_speed;
            if (key_down(VK_SHIFT)) sp *= 4.0f;
            if (key_down(VK_CONTROL)) sp *= 0.25f;
            const float yaw = rot.z * 0.0174533f, pitch = rot.x * 0.0174533f;
            const vec fwd = {-std::sin(yaw) * std::cos(pitch), std::cos(yaw) * std::cos(pitch), std::sin(pitch)};
            const vec right = {std::cos(yaw), std::sin(yaw), 0};
            vec d{};
            if (key_down('W')) d = add(d, fwd);
            if (key_down('S')) d = sub(d, fwd);
            if (key_down('D')) d = add(d, right);
            if (key_down('A')) d = sub(d, right);
            if (key_down('E')) d.z += 1.0f;
            if (key_down('Q')) d.z -= 1.0f;
            const float look = S.cam_sens * dt * (S.cam_invert ? -1.0f : 1.0f);
            if (key_down(VK_LEFT)) { rot.z += S.cam_sens * dt; dirty = true; }
            if (key_down(VK_RIGHT)) { rot.z -= S.cam_sens * dt; dirty = true; }
            if (key_down(VK_UP)) { rot.x = std::clamp(rot.x + look, -89.0f, 89.0f); dirty = true; }
            if (key_down(VK_DOWN)) { rot.x = std::clamp(rot.x - look, -89.0f, 89.0f); dirty = true; }
            if (d.x != 0 || d.y != 0 || d.z != 0) { pos = add(pos, scale(d, sp * dt)); dirty = true; }
        }
        if (dirty) {
            dirty = false;
            rot.y = roll;
            call("SET_CAM_COORD", args().i(cam).p(pos).i(1));
            if (!pointing) call("SET_CAM_ROT", args().i(cam).p(rot).i(2).i(1));
        }
        if (now >= focus_next) {
            focus_next = now + 300;
            call("SET_FOCUS_POS_AND_VEL", args().p(pos).p({0, 0, 0}));
        }
    }
};
inline freecam_t g_cam;

// Lock onto what you aim at (GET_ENTITY_PLAYER_IS_FREE_AIMING_AT(player, &entity)).
inline uint64_t g_aim_buf[2];
struct aim_lock {
    int slot = -1;
    void start() {
        if (slot >= 0 || !g_me.have) return;
        g_aim_buf[0] = g_aim_buf[1] = 0;
        slot = post("GET_ENTITY_PLAYER_IS_FREE_AIMING_AT", args().i(g_me.player).i(reinterpret_cast<uint64_t>(g_aim_buf)));
    }
    void tick() {
        if (slot < 0 || !finished(slot)) return;
        const bool ok = g_ch.state(slot) == tr::DONE && static_cast<uint32_t>(g_ch.rets(slot)[0]);
        g_ch.free(slot);
        slot = -1;
        if (ok && (g_aim_buf[0] | g_aim_buf[1])) {
            g_cam.target = {g_aim_buf[0], g_aim_buf[1]};
            g_cam.target_name = "what you aimed at";
            g_cam.note = "locked onto what you aimed at";
            if (g_cam.look_at) g_cam.set_look_at(true);
        } else {
            g_cam.note = "there is nothing in your aim to lock onto";
        }
    }
};
inline aim_lock g_aim_lock;

// ---------------------------------------------------------------- Developer Features (entity info)

struct dev_state {
    poller closest_veh, veh_model, aimed_model;
    ent veh;
    uint64_t veh_mdl = 0;
    int aim_slot = -1;
    uint64_t aim_buf[2] = {0, 0};
    ent aimed;
    uint64_t aimed_mdl = 0;
    DWORD aim_next = 0;
    void tick() {
        const bool on = S.dev_handles || S.dev_models;
        if (!on || !g_me.have) return;
        std::vector<uint64_t> a;
        pack(a, g_me.pos);
        a.push_back(f32(30.0f));
        a.push_back(0);
        a.push_back(70);
        if (closest_veh.step(N("GET_CLOSEST_VEHICLE"), a, 500)) veh = {closest_veh.r[0], closest_veh.r[1]};
        if (veh.ok() && veh_model.step(N("GET_ENTITY_MODEL"), {veh.a, veh.b}, 500)) veh_mdl = veh_model.r[0];
        const DWORD now = GetTickCount();
        if (aim_slot >= 0 && finished(aim_slot)) {
            const bool ok = g_ch.state(aim_slot) == tr::DONE && static_cast<uint32_t>(g_ch.rets(aim_slot)[0]);
            g_ch.free(aim_slot);
            aim_slot = -1;
            aimed = ok ? ent{aim_buf[0], aim_buf[1]} : ent{};
        } else if (aim_slot < 0 && now >= aim_next) {
            aim_next = now + 400;
            aim_buf[0] = aim_buf[1] = 0;
            aim_slot = post("GET_ENTITY_PLAYER_IS_FREE_AIMING_AT", args().i(g_me.player).i(reinterpret_cast<uint64_t>(aim_buf)));
        }
        if (aimed.ok() && aimed_model.step(N("GET_ENTITY_MODEL"), {aimed.a, aimed.b}, 400)) aimed_mdl = aimed_model.r[0];
    }
};
inline dev_state g_dev;

// ---------------------------------------------------------------- HUD (Display Settings, Developer Features)

inline void panel_text(ImVec2 at, const char *t, int align, float size) {
    const ImGuiIO &io = ImGui::GetIO();
    const float s = io.DisplaySize.y / 1080.0f;
    const float fs = size * s;
    const ImVec2 sz = vm::menu_text_size(fs, t);
    float x = at.x;
    if (align == 1) x -= sz.x * 0.5f;
    else if (align == 2) x -= sz.x;
    ImDrawList *dl = ImGui::GetForegroundDrawList(nullptr);
    const theme_t &th = menu_theme();
    dl->AddRectFilled(ImVec2(x - 8 * s, at.y - 4 * s), ImVec2(x + sz.x + 8 * s, at.y + sz.y + 4 * s), th.panel, 4 * s, 0);
    dl->AddRectFilled(ImVec2(x - 8 * s, at.y - 4 * s), ImVec2(x - 5 * s, at.y + sz.y + 4 * s), th.accent, 0, 0);
    dl->AddText(ImGui::GetFont(), fs, ImVec2(x, at.y), IM_COL32(255, 255, 255, 255), t, nullptr, 0, nullptr);
}

inline const char *compass(float heading) {
    // The title's heading: 0 = north, counter-clockwise (90 = west).
    static const char *const d[] = {"N", "NW", "W", "SW", "S", "SE", "E", "NE"};
    float h = std::fmod(heading, 360.0f);
    if (h < 0) h += 360.0f;
    return d[static_cast<int>((h + 22.5f) / 45.0f) % 8];
}

inline void draw_hud() {
    const ImGuiIO &io = ImGui::GetIO();
    const float s = io.DisplaySize.y / 1080.0f;
    const float W_ = io.DisplaySize.x, H_ = io.DisplaySize.y;
    char t[256];
    if (S.speedo && g_me.have && g_me.in_vehicle) {
        const float kmh = g_me.speed * 3.6f, mph = g_me.speed * 2.23694f;
        if (S.speedo == 1) sprintf_s(t, "%.0f km/h", kmh);
        else if (S.speedo == 2) sprintf_s(t, "%.0f mph", mph);
        else sprintf_s(t, "%.0f km/h  |  %.0f mph", kmh, mph);
        if (S.speedo_pos == 0) panel_text(ImVec2(W_ - 30 * s, H_ - 80 * s), t, 2, 30);
        else panel_text(ImVec2(W_ * 0.5f, H_ - 70 * s), t, 1, 30);
    }
    float left_y = H_ - 260 * s;
    if (S.location && g_me.have) {
        sprintf_s(t, "%s  |  heading %.0f", compass(g_me.heading), g_me.heading);
        panel_text(ImVec2(30 * s, left_y), t, 0, 20);
        left_y -= 34 * s;
    }
    if (S.clock || S.forecast) {
        std::string line;
        if (S.forecast) {
            const char *now_w = W.forced ? weather_name(W.forced) : nullptr;
            const char *next_w = weather_name(g_clock.next);
            line = std::string("Now: ") + (now_w ? now_w : "game weather") + "  |  Coming up: " +
                   (next_w ? next_w : (g_clock.next ? "unnamed weather" : "..."));
            if (S.clock) line = g_clock.text() + "  |  " + line;
        } else {
            line = g_clock.text();
        }
        panel_text(ImVec2(30 * s, left_y), line.c_str(), 0, 20);
        left_y -= 34 * s;
    }
    float dev_y = 60 * s;
    if (S.dev_handles || S.dev_models) {
        auto line = [&](const char *what, ent e, uint64_t mdl) {
            std::string l = what;
            if (!e.ok()) l += ": none";
            else {
                if (S.dev_handles) l += "  handle " + hex64(e.a) + ":" + hex64(e.b);
                if (S.dev_models) l += "  model " + hex64(mdl);
            }
            panel_text(ImVec2(30 * s, dev_y), l.c_str(), 0, 18);
            dev_y += 30 * s;
        };
        line("Closest vehicle", g_dev.veh, g_dev.veh_mdl);
        line("Aimed at", g_dev.aimed, g_dev.aimed_mdl);
        if (g_me.have) line("Me", me_ent(), 0);
    }
    if (S.dev_ticks) {
        sprintf_s(t, "VI Menu loops: blackout %d  timelapse %d  cycle %d  bullet %d  freecam %d  path %d  chaos %d%d%d%d%d%d  props %zu/%zu  jobs %zu",
                  W.blackout, W.lapse, W.cycle, W.bullet, g_cam.on, g_cam.playing, C.freeze_traffic, C.zero_g, C.black_hole, C.magnet,
                  C.panic, C.meteors, g_props.props.size(), g_props.q.size(), g_jobs.waiting());
        panel_text(ImVec2(30 * s, dev_y), t, 0, 16);
    }
}

// ---------------------------------------------------------------- per frame

inline void tick() {
    if (!g_loaded) load_settings();
    if (!g_sets_loaded) load_sets();
    g_jobs.tick();
    g_clock.tick();
    world_tick();
    snow_tick();
    g_scan.tick();
    chaos_tick();
    g_props.tick();
    g_fx.tick();
    env_tick();
    g_aim_lock.tick();
    g_cam.tick();
    g_dev.tick();
#ifdef VX_ASI
    // vimenu.asi sends the HUD four times a second: its text is made only on those ticks.
    if (vx_asi::hud_due()) draw_hud();
#else
    draw_hud();
#endif
    const DWORD now = GetTickCount();
    if (S.autosave && now >= g_save_check) {
        g_save_check = now + 2000;
        if (settings_text() != g_saved_snapshot) save_settings();
    }
}

// ---------------------------------------------------------------- pages

enum : int {
    P_WORLD = 700, P_WORLD_MORE = 701, P_WEATHER_UNNAMED = 702,
    P_PROPS = 710, P_PROP_CATS = 711, P_PROP_CHUNKS = 712, P_PROP_ITEMS = 713, P_PROP_RECENT = 714, P_PROP_MINE = 715,
    P_PROP_EDIT = 716, P_PROP_SETS = 717, P_PROP_SET = 718,
    P_FILM = 720, P_FILM_CAM = 721, P_FILM_TARGET = 722, P_FILM_SHOTS = 723, P_FILM_PATH = 724, P_FILM_KEYS = 725,
    P_DISPLAY = 730,
    P_MISC = 740, P_CHAOS = 741, P_FX = 742, P_ENV = 743, P_KEYS = 744,
    P_DEV = 750, P_ABOUT = 760,
};

inline vm::item info(std::string label, std::string desc = {}) { return vm::button(std::move(label), std::move(desc), {}, false); }
inline vm::item note_row(const std::string &n) { return info("Status: " + (n.empty() ? std::string("-") : n)); }
// A button that opens a page (shows the arrow like a sub).
inline vm::item opener(std::string label, std::string desc, int page, std::function<void()> before) {
    vm::item it = vm::button(std::move(label), std::move(desc), [page, before] {
        if (before) before();
        vm::g.sel[page] = vm::g.top[page] = 0;
        vm::g.stack.push_back(page);
    });
    it.right = "\xE2\x86\x92";
    return it;
}
inline std::string xnote(const char *d) { return std::string(d) + vm::exp_note; }

// Prop browsing state.
inline int g_cat = 0;   // -1: the props seen in the game's scripts (objects.hpp), else data::prop_categories
inline int g_chunk = 0;
constexpr int chunk_size = 100;
inline int cat_count(int c) { return c < 0 ? static_cast<int>(sizeof(object_models) / sizeof(object_models[0])) : data::prop_cat_count[c]; }
inline const char *cat_name_at(int c, int i) { return c < 0 ? object_models[i].name : data::prop_names[data::prop_cat_start[c] + i]; }
inline std::string short_name(const char *n) { return std::strncmp(n, "prop_am_", 8) == 0 ? std::string(n + 8) : std::string(n); }

// Weather & Time (vMenu "World Related Options").
inline void page_world(std::vector<vm::item> &v, bool p, bool x) {
    {
        const char *w = W.weather ? weather_types[W.weather - 1].label : "Dynamic";
        std::string st = std::string(w) + " \xC2\xB7 " + g_clock.text() + (g_m.clock_paused ? " (frozen)" : "");
        v.push_back(info(st, "The weather you set and the game clock."));
    }
    std::vector<std::string> wl = {"Dynamic (Game Cycle)"};
    for (const auto &w : weather_types) wl.push_back(w.label);
    v.push_back(vm::list("Weather", "Pick a weather type to hold, or the first option to let the game's own cycle run. It changes as you "
                         "scroll, blending over the time set under More Weather & Time Options.", &W.weather, wl, [] {
        if (W.weather == 0) dynamic_weather();
        else set_weather(weather_types[W.weather - 1].hash);
    }));
    // Snow (ported from Kerosene, MIT): the game's snow level override, written straight into the game (vi_world snow_*).
    v.push_back(vm::check("Snow On The Ground", xnote("Snow on cars and specks of snow on the ground: sets the game's own snow "
                          "level (no weather here snows by itself; the game's HAIL weather, the only one with snow, is broken: it "
                          "remaps to AM_HAIL, which does not exist). No falling flakes. Off puts the game's value back. Logged with a "
                          "read-back. Game build 1.0.2.1 under larp only."), &g_snow.on, [] { snow_set(g_snow.on); }, p && x));
    v.push_back(vm::fslider("Snow Amount", "How much snow: 0.4 flurries, 0.6 light, 0.8 medium, 1.0 heavy. Applied at once while Snow On "
                            "The Ground is on.", &g_snow.amount, 0.1f, 1.0f, 0.1f, [] {
        if (g_snow.on) snow_write(g_snow.amount, "amount");
    }));
    if (!g_snow.note.empty()) v.push_back(info("Snow: " + g_snow.note, "The last snow change (also in the log)."));
    v.push_back(vm::islider("Set Time", "Moves the clock to this hour. The clock carries on from there, unless you have frozen it.",
                            &W.set_hour, 0, 23, 1, [] { set_clock(W.set_hour, 0); }));
    std::vector<std::string> pl;
    for (const auto &t : time_presets) pl.push_back(t.label);
    v.push_back(vm::list("Preset Time", "Pick a time of day; the clock moves to it as you scroll and carries on from there, unless you "
                         "have frozen it.", &W.preset, pl, [] { set_clock(time_presets[W.preset].h, time_presets[W.preset].m); }));
    v.push_back(vm::check("Freeze Time", "Holds the clock where it is. The weather carries on changing.", &g_m.clock_paused,
                          [] { call("PAUSE_CLOCK", args().i(g_m.clock_paused ? 1 : 0).i(0)); }, p));
    // Idea from ViceHook, MIT (our own: world_tick holds SET_CLOCK_TIME at the PC's hour and minute).
    v.push_back(vm::check("Follow PC Clock", "The game clock shows your PC's time, minute by minute (it wins over Set Time and "
                          "Preset Time while on; Time-lapse goes off). Saved with your settings.", &S.pc_clock, [] {
        if (S.pc_clock) W.lapse = false;
        wlog(S.pc_clock ? "follow PC clock on" : "follow PC clock off: the game clock runs on from here");
    }, p));
    v.push_back(vm::list("Blackout", "City Lights Out switches off the city's far lights (this build has no native for the near and "
                         "vehicle lights).", &W.blackout, {"Off", "City Lights Out"}, [] {
        if (W.blackout == 0) call("_DISABLE_FAR_ARTIFICIAL_LIGHTS", args().i(0));
    }));
    v.push_back(vm::list("Weather Cycle", "Default lets the game run its weather. Random asks the game for a random weather; Auto Cycle "
                         "steps through the types and Roulette picks one at random, every Weather Cycle Interval.", &W.cycle,
                         {"Default", "Random", "Auto Cycle", "Roulette"}, [] {
        W.cycle_next = GetTickCount();
        if (W.cycle == 0) dynamic_weather();
        else if (W.cycle == 1) call("SET_RANDOM_WEATHER_TYPE", args().i(1).i(1));
    }));
    v.push_back(vm::button("Reset To Dynamic Weather", "Hands the weather back to the game's own cycle.", [] { dynamic_weather(); }, p));
    v.push_back(vm::button("Reset To Dynamic Time", "Lets the clock run again: unfreezes it, stops the time-lapse and Follow PC Clock "
                           "and puts the game speed back to normal.", [] {
        if (S.pc_clock) wlog("follow PC clock off (Reset To Dynamic Time)");
        S.pc_clock = false;
        g_m.clock_paused = false;
        call("PAUSE_CLOCK", args().i(0).i(0));
        W.lapse = false;
        W.speed = 0;
        set_game_speed(1.0f);
    }, p));
    v.push_back(vm::sub("More Weather & Time Options", "Time-lapse, game speed, bullet time, next weather, roulette, rain, lightning.",
                        P_WORLD_MORE));
}

inline void page_world_more(std::vector<vm::item> &v, bool p, bool x) {
    v.push_back(vm::check("Time-Lapse", "Winds the clock forward fast (Follow PC Clock goes off).", &W.lapse, [] {
        if (W.lapse && S.pc_clock) { S.pc_clock = false; wlog("follow PC clock off (Time-lapse on)"); }
    }, p));
    v.push_back(vm::islider("Time-Lapse Speed (Game Min/s)", "", &S.lapse_speed, 1, 120, 1));
    v.push_back(vm::button("Hour +1", "", [] { call("ADD_TO_CLOCK_TIME", args().i(1).i(0).i(0)); }, p));
    v.push_back(vm::button("Hour -1", "", [] { call("ADD_TO_CLOCK_TIME", args().i(23).i(0).i(0)); }, p));
    v.push_back(vm::list("Game Speed", "Slow motion for everything.", &W.speed, {"100%", "75%", "50%", "25%", "10%"},
                         [] { set_game_speed(game_speeds[W.speed]); }));
    v.push_back(vm::check("Bullet Time", "Slow motion while you hold the right mouse button (aim).", &W.bullet));
    v.push_back(vm::fslider("Bullet Time Speed", "", &S.bullet_scale, 0.05f, 0.9f, 0.05f));
    v.push_back(vm::fslider("Weather Blend (s)", "How long a weather change takes. 0: at once.", &g_m.weather_secs, 0, 60, 5));
    v.push_back(vm::button("Next Weather", "The next weather type in the list.", [] { set_weather_index(W.weather); }, p));
    v.push_back(vm::button("Weather Roulette", "A random weather type.",
                           [] { set_weather_index(static_cast<int>(frand(0.0f, static_cast<float>(weather_count) - 0.01f))); }, p));
    v.push_back(vm::check("Freeze Weather", "The weather stops changing.", &W.weather_frozen,
                          [] { call("_SET_WEATHER_TYPE_FROZEN", args().i(W.weather_frozen ? 1 : 0)); }, p));
    v.push_back(vm::islider("Weather Cycle Interval (s)", "For Auto Cycle and Roulette.", &S.cycle_secs, 10, 600, 10));
    v.push_back(vm::fslider("Rain Level", "-1 gives the rain back to the weather.", &W.rain, -1.0f, 1.0f, 0.1f,
                            [] { call("SET_RAIN", args().f(W.rain)); }));
    v.push_back(vm::button("Lightning Strike", "A lightning flash 40 m ahead of you.",
                           [] { call("_FORCE_LIGHTNING_FLASH_AT_COORDS", args().p(ahead_of(40.0f))); }, p));
    v.push_back(vm::sub("Unnamed Weather Types", xnote("31 more weather types from the game's scripts, names unknown (snow or "
                        "seasonal ones may be among them)."), P_WEATHER_UNNAMED));
    (void)x;
}

inline void page_weather_unnamed(std::vector<vm::item> &v, bool p, bool x) {
    for (size_t i = 0; i < sizeof(unnamed_weathers) / sizeof(unnamed_weathers[0]); ++i) {
        const uint32_t h = unnamed_weathers[i];
        char l[48];
        sprintf_s(l, "Weather %zu (%08X)", i + 1, h);
        v.push_back(vm::button(l, xnote("A weather type the game's scripts use; its name is not known."), [h] { W.weather = 0; set_weather(h); }, p && x));
    }
}

// Prop Spawner.
inline void page_props(std::vector<vm::item> &v, bool p, bool x) {
    v.push_back(info("Status: " + (g_props.note.empty() ? std::string("-") : g_props.note) +
                     (g_props.q.empty() ? "" : " (" + std::to_string(g_props.q.size()) + " waiting)")));
    v.push_back(vm::sub("Spawn Prop By Category", xnote("Put objects into the world: pick a category, then a prop. It appears in "
                        "front of you; move it under My Props."), P_PROP_CATS));
    v.push_back(vm::sub("Recently Spawned", "The props you have spawned before, newest first. Kept between sessions.", P_PROP_RECENT));
    v.push_back(vm::sub("My Props", "The props you spawned this session: move, rotate, duplicate or delete them.", P_PROP_MINE));
    v.push_back(vm::check("Frozen In Place", "The prop stays exactly where you put it. Turn this off and physics takes over, so it can "
                          "fall or roll.", &S.prop_frozen));
    v.push_back(vm::check("Snap To Ground", "Drops the prop onto whatever is under it when you place it, instead of leaving it floating.",
                          &S.prop_snap));
    v.push_back(vm::fslider("Placement Distance", "How far in front of you a new prop appears, in metres.", &S.prop_dist, 1.0f, 30.0f, 0.5f));
    v.push_back(vm::button("Delete All My Props", "Removes every prop you have spawned this session.", [] { delete_all_props(); },
                           p && !g_props.props.empty()));
    v.push_back(vm::sub("Saved Prop Sets", "Groups of props saved together, so you can put a whole arrangement back at once.", P_PROP_SETS));
    (void)x;
}

inline void page_prop_cats(std::vector<vm::item> &v, bool, bool) {
    v.push_back(note_row(g_props.note));
    {
        vm::item it = opener("Seen In The Game's Scripts", "Props whose model ids the game's own scripts use: the surest to spawn.",
                             cat_count(-1) > chunk_size ? P_PROP_CHUNKS : P_PROP_ITEMS, [] { g_cat = -1; g_chunk = 0; });
        it.right = std::to_string(cat_count(-1));
        v.push_back(it);
    }
    for (int c = 0; c < static_cast<int>(sizeof(data::prop_categories) / sizeof(data::prop_categories[0])); ++c) {
        vm::item it = opener(data::prop_categories[c], "Props from the game's data, by name.",
                             cat_count(c) > chunk_size ? P_PROP_CHUNKS : P_PROP_ITEMS, [c] { g_cat = c; g_chunk = 0; });
        it.right = std::to_string(data::prop_cat_count[c]);
        v.push_back(it);
    }
}

inline void page_prop_chunks(std::vector<vm::item> &v, bool, bool) {
    const int n = cat_count(g_cat);
    if (n <= chunk_size) {
        v.push_back(opener("All " + std::to_string(n) + " props", "", P_PROP_ITEMS, [] { g_chunk = 0; }));
        return;
    }
    for (int c = 0; c * chunk_size < n; ++c) {
        const int a = c * chunk_size, b = std::min(n, a + chunk_size) - 1;
        const std::string l = short_name(cat_name_at(g_cat, a)) + "  -  " + short_name(cat_name_at(g_cat, b));
        v.push_back(opener(l, std::to_string(b - a + 1) + " props.", P_PROP_ITEMS, [c] { g_chunk = c; }));
    }
}

inline void page_prop_items(std::vector<vm::item> &v, bool p, bool x) {
    v.push_back(note_row(g_props.note));
    const int n = cat_count(g_cat);
    const int a = g_chunk * chunk_size, b = std::min(n, a + chunk_size);
    for (int i = a; i < b; ++i) {
        const char *name = cat_name_at(g_cat, i);
        const uint64_t id = g_cat < 0 ? object_models[i].id : model_id(name);
        const std::string label = g_cat < 0 ? std::string(object_models[i].label) : short_name(name);
        v.push_back(vm::button(label, xnote((std::string(name) + ": spawns it in front of you.").c_str()),
                               [id, label] { spawn_prop(id, label); }, p && x));
    }
}

inline void page_prop_recent(std::vector<vm::item> &v, bool p, bool x) {
    if (S.recent.empty()) v.push_back(info("Nothing yet", "Spawn a prop by category and it will show up here."));
    for (size_t i = 0; i < S.recent.size(); ++i) {
        const uint64_t id = S.recent[i];
        const std::string name = i < S.recent_names.size() && !S.recent_names[i].empty() ? S.recent_names[i] : hex64(id);
        v.push_back(vm::button(name, xnote("Spawns it again in front of you."), [id, name] { spawn_prop(id, name); }, p && x));
    }
}

inline void page_prop_mine(std::vector<vm::item> &v, bool, bool) {
    if (g_props.props.empty()) v.push_back(info("Nothing yet", "Spawn a prop by category and it will show up here."));
    for (size_t i = 0; i < g_props.props.size(); ++i) {
        const int k = static_cast<int>(i);
        vm::item it = opener(std::to_string(i + 1) + ". " + g_props.props[i].name, "Move, rotate, duplicate or delete this prop.",
                             P_PROP_EDIT, [k] { g_props.sel = k; });
        it.right = fmt_vec(g_props.props[i].pos);
        v.push_back(it);
    }
}

inline void page_prop_edit(std::vector<vm::item> &v, bool p, bool) {
    if (g_props.sel < 0 || g_props.sel >= static_cast<int>(g_props.props.size())) { v.push_back(info("No prop selected")); return; }
    prop &pr = g_props.props[g_props.sel];
    const int k = g_props.sel;
    v.push_back(info(pr.name, "Model " + hex64(pr.model)));
    v.push_back(vm::list("Step", "How far one press moves or turns it.", &S.prop_step,
                         {"0.05 m | 1 deg", "0.1 m | 5 deg", "0.5 m | 15 deg", "1 m | 45 deg", "5 m | 90 deg"}));
    const float sm = step_m[std::clamp(S.prop_step, 0, 4)], sd = step_deg[std::clamp(S.prop_step, 0, 4)];
    auto apply = [k] { if (k < static_cast<int>(g_props.props.size())) apply_prop(g_props.props[k]); };
    auto applyr = [k] {
        if (k >= static_cast<int>(g_props.props.size())) return;
        prop &q = g_props.props[k];
        q.rot = {wrap180(q.rot.x), wrap180(q.rot.y), wrap180(q.rot.z)};
        apply_prop(q);
    };
    v.push_back(vm::fslider("Position X", "", &pr.pos.x, pr.pos.x - 10000.0f, pr.pos.x + 10000.0f, sm, apply));
    v.push_back(vm::fslider("Position Y", "", &pr.pos.y, pr.pos.y - 10000.0f, pr.pos.y + 10000.0f, sm, apply));
    v.push_back(vm::fslider("Position Z", "", &pr.pos.z, pr.pos.z - 10000.0f, pr.pos.z + 10000.0f, sm, apply));
    v.push_back(vm::fslider("Pitch", "", &pr.rot.x, -360.0f, 360.0f, sd, applyr));
    v.push_back(vm::fslider("Roll", "", &pr.rot.y, -360.0f, 360.0f, sd, applyr));
    v.push_back(vm::fslider("Yaw", "", &pr.rot.z, -360.0f, 360.0f, sd, applyr));
    v.push_back(vm::check("Frozen In Place", "", &pr.frozen, [k] {
        if (k >= static_cast<int>(g_props.props.size())) return;
        const prop &q = g_props.props[k];
        call("FREEZE_ENTITY_POSITION", args().e(q.h).i(q.frozen ? 1 : 0));
        if (!q.frozen) call("ACTIVATE_PHYSICS", args().e(q.h));
    }));
    v.push_back(vm::button("Snap To Ground", "", [k] {
        if (k < static_cast<int>(g_props.props.size())) call("PLACE_OBJECT_ON_GROUND_PROPERLY", args().e(g_props.props[k].h).i(0).i(0));
    }, p));
    v.push_back(vm::button("Move In Front Of Me", "", [k] {
        if (k >= static_cast<int>(g_props.props.size())) return;
        g_props.props[k].pos = ahead_of(S.prop_dist);
        apply_prop(g_props.props[k]);
    }, p));
    v.push_back(vm::button("Teleport To Prop", "", [k] {
        if (k < static_cast<int>(g_props.props.size())) teleport(add(g_props.props[k].pos, {1.5f, 0, 0.5f}));
    }, p));
    v.push_back(vm::button("Duplicate", xnote("Spawns another one next to it, turned the same way."), [k] {
        if (k >= static_cast<int>(g_props.props.size())) return;
        const prop &q = g_props.props[k];
        spawn_req r;
        r.model = q.model; r.name = q.name; r.pos = add(q.pos, {1.0f, 0, 0}); r.rot = q.rot; r.frozen = q.frozen;
        g_props.request(r);
    }, p && g_m.experimental));
    v.push_back(vm::button("Delete", "Removes this prop.", [k] {
        if (k >= static_cast<int>(g_props.props.size())) return;
        delete_entity(g_props.props[k].h);
        g_props.props.erase(g_props.props.begin() + k);
        g_props.sel = -1;
        if (vm::g.stack.size() > 1) vm::g.stack.pop_back();
    }, p));
}

inline void spawn_set(int si) {
    if (si < 0 || si >= static_cast<int>(g_sets.size())) return;
    for (const auto &q : g_sets[si].props) {
        spawn_req r;
        r.model = q.model; r.name = q.name; r.pos = q.pos; r.rot = q.rot; r.frozen = q.frozen; r.dynamic = !q.frozen;
        r.tag = 2; r.set = si;
        g_props.request(r);
    }
    g_props.note = "spawning " + g_sets[si].name;
}
inline void unplace_set(int si) {
    if (si < 0 || si >= static_cast<int>(g_sets.size())) return;
    int n = 0;
    for (const auto &h : g_sets[si].placed) {
        delete_entity(h);
        g_props.props.erase(std::remove_if(g_props.props.begin(), g_props.props.end(), [&h](const prop &q) { return q.h == h; }), g_props.props.end());
        ++n;
    }
    g_sets[si].placed.clear();
    g_props.sel = -1;
    g_props.note = n ? "took " + std::to_string(n) + " prop(s) back down" : "nothing from this set is standing";
}
inline bool reg_set_hook = [] {
    g_props.set_placed = [](int si, ent h) { if (si >= 0 && si < static_cast<int>(g_sets.size())) g_sets[si].placed.push_back(h); };
    return true;
}();

inline void page_prop_sets(std::vector<vm::item> &v, bool, bool) {
    v.push_back(note_row(g_props.note));
    v.push_back(vm::button("Create Set", "Saves every prop you have out now (My Props) as a new set.", [] {
        prop_set s;
        s.name = "Set " + std::to_string(g_sets.size() + 1);
        s.props = g_props.props;
        for (const auto &q : g_props.props) s.placed.push_back(q.h);
        g_sets.push_back(s);
        save_sets();
        g_props.note = "saved " + s.name + " (" + std::to_string(s.props.size()) + " props)";
    }, !g_props.props.empty()));
    if (g_sets.empty()) v.push_back(info("No sets yet", "Spawn some props, then Create Set."));
    for (size_t i = 0; i < g_sets.size(); ++i) {
        const int k = static_cast<int>(i);
        vm::item it = opener(g_sets[i].name, "Holds " + std::to_string(g_sets[i].props.size()) + " prop(s). Open it to spawn or remove.",
                             P_PROP_SET, [k] { g_set_sel = k; });
        v.push_back(it);
    }
}

inline void page_prop_set(std::vector<vm::item> &v, bool p, bool x) {
    if (g_set_sel < 0 || g_set_sel >= static_cast<int>(g_sets.size())) { v.push_back(info("No set selected")); return; }
    const int k = g_set_sel;
    const prop_set &s = g_sets[k];
    v.push_back(info(s.name, std::to_string(s.props.size()) + " prop(s), " + std::to_string(s.placed.size()) + " standing."));
    v.push_back(vm::button("Spawn This Set", xnote("Puts every prop in this set back exactly where it was saved."), [k] { spawn_set(k); }, p && x));
    v.push_back(vm::button("Remove This Set From The World", "Takes back down the props this set last put up. The set itself is kept.",
                           [k] { unplace_set(k); }, p));
    v.push_back(vm::button("Replace With My Props", "The set now holds the props you have out.", [k] {
        if (k >= static_cast<int>(g_sets.size())) return;
        g_sets[k].props = g_props.props;
        save_sets();
        g_props.note = "set replaced";
    }, !g_props.props.empty()));
    v.push_back(vm::button("Delete Set", "Throws the whole set away. The props already in the world stay where they are.", [k] {
        if (k >= static_cast<int>(g_sets.size())) return;
        g_sets.erase(g_sets.begin() + k);
        g_set_sel = -1;
        save_sets();
        if (vm::g.stack.size() > 1) vm::g.stack.pop_back();
    }));
    for (size_t i = 0; i < s.props.size(); ++i) v.push_back(info(std::to_string(i + 1) + ". " + s.props[i].name, "Standing at " + fmt_vec(s.props[i].pos)));
}

// Filmmaker.
inline bool g_cam_want = false;
inline bool g_noclip_want = false;
inline void page_film(std::vector<vm::item> &v, bool p, bool) {
    g_cam_want = g_cam.on;
    g_noclip_want = g_noclip.on;
    v.push_back(note_row(g_cam.note));
    v.push_back(vm::check("Freecam", "Starts or stops the freecam. F3 does the same; hold F3 when stopping to stay where the camera is. "
                          "W A S D move, Q / E down / up, arrows look, Shift fast, Ctrl slow (with this menu closed).", &g_cam_want,
                          [] { if (g_cam_want) g_cam.start(); else g_cam.stop(false); }, p));
    v.push_back(vm::button("Exit And Stay Here", "Stops the freecam and puts you where the camera is.", [] { g_cam.stop(true); }, p && g_cam.on));
    v.push_back(vm::check("NoClip", xnote("Fly through everything (close this menu to fly). Pad: left stick, RT up, LT down, A fast. Keys: W/S A/D, Space up, Ctrl down, Shift fast."),
                          &g_noclip_want, [] { vm::g.noclip_wanted = g_noclip_want; g_noclip.set(g_noclip_want); }, p && g_m.experimental));
    v.push_back(vm::sub("Camera Settings", "How the freecam moves, turns and zooms.", P_FILM_CAM));
    v.push_back(vm::sub("Target Lock", "Keep the camera aimed at a ped, vehicle or object, or circle around one.", P_FILM_TARGET));
    v.push_back(vm::sub("Saved Shots", "Save where the camera is, and jump back to it later.", P_FILM_SHOTS));
    v.push_back(vm::sub("Camera Path", "Place keyframes and let the camera glide from one to the next.", P_FILM_PATH));
    v.push_back(vm::button("Reset Camera", "Gives the game its own camera back, whatever state the freecam is in.", [] { g_cam.reset(); }));
}

inline void page_film_cam(std::vector<vm::item> &v, bool, bool) {
    v.push_back(vm::fslider("Speed", "How fast the freecam flies, in m/s (Shift x4, Ctrl x0.25).", &S.cam_speed, 1.0f, 100.0f, 1.0f));
    v.push_back(vm::fslider("Look Sensitivity", "How fast the arrow keys turn the camera, in degrees per second.", &S.cam_sens, 10.0f, 200.0f, 10.0f));
    v.push_back(vm::check("Invert Look", "Flip looking up and down.", &S.cam_invert));
    v.push_back(vm::fslider("Zoom", "The field of view of the camera. A smaller number zooms in further.", &S.cam_fov, 10.0f, 120.0f, 5.0f, [] {
        g_cam.fov = S.cam_fov;
        if (g_cam.on) call("SET_CAM_FOV", args().i(g_cam.cam).f(g_cam.fov));
    }));
    v.push_back(vm::fslider("Roll", "Tilts the camera sideways.", &g_cam.roll, -45.0f, 45.0f, 5.0f, [] { g_cam.dirty = true; }));
    v.push_back(vm::button("Reset Roll And Zoom", "", [] {
        g_cam.roll = 0;
        S.cam_fov = 50.0f;
        g_cam.fov = 50.0f;
        g_cam.dirty = true;
        if (g_cam.on) call("SET_CAM_FOV", args().i(g_cam.cam).f(g_cam.fov));
    }));
}

inline void page_film_target(std::vector<vm::item> &v, bool p, bool) {
    v.push_back(info(g_cam.target.ok() ? "Locked onto " + g_cam.target_name : std::string("Nothing locked")));
    v.push_back(vm::button("Lock Onto What You Aim At", "Aim at something first (with this menu closed), then press this.",
                           [] { g_aim_lock.start(); }, p));
    v.push_back(vm::button("Find Nearby Vehicles And Peds", "Lists what is around you below.", [] { g_scan.start(); }, p && !g_scan.busy));
    for (size_t i = 0; i < g_scan.veh.size() && i < 12; ++i) {
        const ent e = g_scan.veh[i];
        const std::string n = "Vehicle " + std::to_string(i + 1);
        v.push_back(vm::button("Lock: " + n, "", [e, n] { g_cam.target = e; g_cam.target_name = n; if (g_cam.look_at) g_cam.set_look_at(true); }));
    }
    for (size_t i = 0; i < g_scan.peds.size() && i < 12; ++i) {
        const ent e = g_scan.peds[i];
        const std::string n = "Ped " + std::to_string(i + 1);
        v.push_back(vm::button("Lock: " + n, "", [e, n] { g_cam.target = e; g_cam.target_name = n; if (g_cam.look_at) g_cam.set_look_at(true); }));
    }
    v.push_back(vm::button("Lock: Me", "", [] { g_cam.target = me_ent(); g_cam.target_name = "you"; if (g_cam.look_at) g_cam.set_look_at(true); }, p));
    bool look = g_cam.look_at;
    static bool s_look;
    s_look = look;
    v.push_back(vm::check("Look At Target", "Keeps the camera pointed at the target while you fly around it.", &s_look,
                          [] { g_cam.set_look_at(s_look); }));
    v.push_back(vm::check("Orbit Target", "The camera circles the target, looking at it.", &g_cam.orbit, [] {
        if (!g_cam.orbit && g_cam.pointing && !g_cam.look_at) g_cam.set_look_at(false);
    }));
    v.push_back(vm::fslider("Orbit Distance", "", &g_cam.orbit_dist, 2.0f, 60.0f, 1.0f));
    v.push_back(vm::fslider("Orbit Speed (deg/s)", "", &g_cam.orbit_speed, -90.0f, 90.0f, 5.0f));
    v.push_back(vm::fslider("Orbit Height", "", &g_cam.orbit_h, -5.0f, 30.0f, 0.5f));
    v.push_back(vm::button("Release Target", "", [] {
        g_cam.orbit = false;
        g_cam.set_look_at(false);
        g_cam.target = {};
        g_cam.target_name.clear();
    }));
}

inline void page_film_shots(std::vector<vm::item> &v, bool, bool) {
    v.push_back(vm::button("Save Current Shot", "Saves the position, angle and zoom of the camera.", [] {
        g_cam.shots.push_back(g_cam.current());
        g_cam.note = "shot " + std::to_string(g_cam.shots.size()) + " was saved";
    }, g_cam.on));
    if (g_cam.shots.empty()) v.push_back(info("No saved shots yet"));
    for (size_t i = 0; i < g_cam.shots.size(); ++i) {
        const shot s = g_cam.shots[i];
        const size_t k = i;
        vm::item it = vm::button("Go To Shot " + std::to_string(i + 1), "Moves the freecam to this shot.", [s] { g_cam.go(s); }, g_cam.on);
        it.right = fmt_vec(s.pos);
        v.push_back(it);
        v.push_back(vm::button("Delete Shot " + std::to_string(i + 1), "", [k] {
            if (k < g_cam.shots.size()) g_cam.shots.erase(g_cam.shots.begin() + static_cast<long>(k));
        }));
    }
}

inline void page_film_path(std::vector<vm::item> &v, bool, bool) {
    char st[96];
    sprintf_s(st, "%zu keyframes \xC2\xB7 %.0f s", g_cam.keys.size(), g_cam.keys.size() > 1 ? (g_cam.keys.size() - 1) * S.key_secs : 0.0f);
    v.push_back(info(st));
    v.push_back(vm::button(g_cam.playing ? "Stop Path" : "Play Path", "Plays the path from the first keyframe. The freecam has to be on.",
                           [] { if (g_cam.playing) g_cam.playing = false; else g_cam.play(); }, g_cam.on));
    v.push_back(vm::button("Add Keyframe Here", "Adds the current camera to the end of the path.", [] {
        g_cam.keys.push_back(g_cam.current());
        g_cam.note = "keyframe added, the path now has " + std::to_string(g_cam.keys.size());
    }, g_cam.on));
    v.push_back(vm::button("Go To First Keyframe", "", [] { if (!g_cam.keys.empty()) g_cam.go(g_cam.keys.front()); }, g_cam.on && !g_cam.keys.empty()));
    v.push_back(vm::button("Go To Last Keyframe", "", [] { if (!g_cam.keys.empty()) g_cam.go(g_cam.keys.back()); }, g_cam.on && !g_cam.keys.empty()));
    v.push_back(vm::sub("Keyframes", "Go to or remove single keyframes.", P_FILM_KEYS));
    v.push_back(vm::fslider("Time To Next Keyframe", "How long the camera takes from one keyframe to the next, in seconds.", &S.key_secs, 0.5f, 60.0f, 0.5f));
    v.push_back(vm::list("Blend To Next", "Cut holds each keyframe and then jumps. Linear goes in a straight line. Smooth eases in and out.",
                         &S.key_blend, {"Cut", "Linear", "Smooth"}));
    v.push_back(vm::list("Loop", "Once stops at the end. Loop starts over. Ping Pong plays back and forth.", &S.key_loop, {"Once", "Loop", "Ping Pong"}));
    v.push_back(vm::check("Stay At The End", "When a path finishes, the freecam stays where it ended. Off: it goes back to where you were.", &S.key_stay));
    v.push_back(vm::button("New Path", "Starts an empty path.", [] { g_cam.playing = false; g_cam.keys.clear(); }, !g_cam.keys.empty()));
}

inline void page_film_keys(std::vector<vm::item> &v, bool, bool) {
    if (g_cam.keys.empty()) v.push_back(info("No keyframes yet"));
    for (size_t i = 0; i < g_cam.keys.size(); ++i) {
        const size_t k = i;
        vm::item it = vm::button("Go To Keyframe " + std::to_string(i + 1), "", [k] { if (k < g_cam.keys.size()) g_cam.go(g_cam.keys[k]); }, g_cam.on);
        it.right = fmt_vec(g_cam.keys[i].pos);
        v.push_back(it);
        v.push_back(vm::button("Replace Keyframe " + std::to_string(i + 1) + " With Current Camera", "",
                               [k] { if (k < g_cam.keys.size()) g_cam.keys[k] = g_cam.current(); }, g_cam.on));
        v.push_back(vm::button("Remove Keyframe " + std::to_string(i + 1), "",
                               [k] { if (k < g_cam.keys.size()) g_cam.keys.erase(g_cam.keys.begin() + static_cast<long>(k)); }));
    }
}

// Display Settings.
inline void page_display(std::vector<vm::item> &v, bool, bool) {
    v.push_back(vm::check("Right Align Menu", "Press Enter to toggle left or right aligned menu.", &vm::g.right_side));
    v.push_back(vm::list("Speedometer", "Show how fast you are going while you are in a vehicle.", &S.speedo, {"Off", "KM/h", "MPH", "Both"}));
    v.push_back(vm::list("Speedometer Position", "Where the speedometer sits.", &S.speedo_pos, {"Bottom Right", "Bottom Middle"}));
    v.push_back(vm::check("Location Display", "Show which way you are facing, bottom left (street and area names have no native on this build).",
                          &S.location));
    v.push_back(vm::check("Coordinates Display", "Show your exact position and heading at the top of the screen. Handy when you are "
                          "building something.", &g_m.show_coords));
    v.push_back(vm::list("Weather Forecast", "Keep the weather now and the weather coming up on your screen.", &S.forecast, {"Off", "Compact"}));
    v.push_back(vm::check("Show Time On Screen", "Puts the in game clock bottom left; inside the weather forecast when that is on.", &S.clock));
    std::vector<std::string> tl;
    for (const auto &t : themes) tl.push_back(t.name);
    v.push_back(vm::list("Colour Theme", "Colours of the panels VI Menu draws (speedometer, clock, info). Saved with your settings.",
                         &S.theme, tl));
}

// Misc Settings and its pages.
inline void page_misc(std::vector<vm::item> &v, bool, bool) {
    v.push_back(info("Status: " + (g_settings_note.empty() ? std::string("-") : g_settings_note)));
    v.push_back(vm::check("Experimental Features", "Natives whose slot layout is not confirmed in game yet (spawning, particles, gravity...). "
                          "They may crash the game.", &g_m.experimental));
    v.push_back(vm::sub("World Chaos", "Explode, launch, set on fire, freeze traffic, black hole, meteors, riots.", P_CHAOS));
    v.push_back(vm::sub("Particle Effects", "One-shot and looped effects on you or your car.", P_FX));
    v.push_back(vm::sub("Population & Environment", "Traffic and people, trains, gravity, water, reveal the map.", P_ENV));
    v.push_back(vm::check("Controller Controls The Menu", "On: once F5 opens the menu, the "
                          "D-pad moves, A selects, B goes back (the game gets no controller input while it is open). Off: only the "
                          "keyboard opens and drives it, and the controller keeps playing the game. Saved in vimenu.ini.",
                          &vm::g_pad_menu, [] { if (vm::g_save_pad_menu) vm::g_save_pad_menu(); }));
    v.push_back(vm::sub("Keybinds", "Every key VI Menu uses.", P_KEYS));
    v.push_back(vm::check("Auto Save Settings", "Saves your settings to VIMenu-World.ini next to the add-on whenever they change.", &S.autosave));
    v.push_back(vm::button("Save Settings Now", "", [] { save_settings(); }));
    v.push_back(vm::button("Load Saved Settings", "", [] { load_settings(); }));
    v.push_back(vm::button("Reset Settings To Default", "", [] { reset_settings(); }));
}

inline void page_chaos(std::vector<vm::item> &v, bool p, bool x) {
    v.push_back(note_row(g_scan.busy ? std::string("looking around...") : g_fun_note));
    v.push_back(vm::button("Explode Nearby Vehicles", "Blows up the vehicles within about 70 m.",
                           [] { each_nearby(1, [](ent e) { g_jobs.add1("EXPLODE_VEHICLE", args().e(e).i(1).i(0).i(0).i(0)); }, "exploded vehicles"); }, p));
    v.push_back(vm::button("Launch Nearby Vehicles And Peds", "Throws everything around you into the sky.",
                           [] { each_nearby(3, [](ent e) { g_jobs.add1("SET_ENTITY_VELOCITY", args().e(e).p({frand(-4, 4), frand(-4, 4), 28.0f})); }, "launched"); }, p));
    v.push_back(vm::button("Set Nearby People On Fire", "",
                           [] { each_nearby(2, [](ent e) { g_jobs.add1("START_ENTITY_FIRE", args().e(e).f(1000.0f).i(static_cast<uint64_t>(-1)).i(0)); }, "set on fire"); }, p));
    v.push_back(vm::button("Kill Nearby Engines", "Switches off the engines of the vehicles around you.",
                           [] { each_nearby(1, [](ent e) { g_jobs.add1("SET_VEHICLE_ENGINE_ON", args().e(e).i(0).i(1).i(0)); }, "engines off"); }, p));
    v.push_back(vm::button("Everyone Hands Up", "The people around you surrender.",
                           [] { each_nearby(2, [](ent e) { g_jobs.add1("TASK_HANDS_UP", args().e(e).i(static_cast<uint64_t>(-1)).e(me_ent()).i(static_cast<uint64_t>(-1)).i(0)); }, "hands up"); }, p));
    v.push_back(vm::button("Riot", "The people around you start fighting each other.", [] {
        g_fun_note = "looking around...";
        g_scan.start([] {
            const auto &ps = g_scan.peds;
            for (size_t i = 0; i < ps.size() && ps.size() > 1; ++i) {
                // Someone other than themselves: 1 .. size-1 places further round the list.
                const size_t off = 1 + std::min(ps.size() - 2, static_cast<size_t>(frand(0.0f, static_cast<float>(ps.size() - 1))));
                g_jobs.add1("TASK_COMBAT_PED", args().e(ps[i]).e(ps[(i + off) % ps.size()]).i(0).i(0).i(0xFFFFFFFFull).i(0));
            }
            g_fun_note = "riot (" + std::to_string(ps.size()) + " people)";
        });
    }, p));
    v.push_back(vm::check("Panic", "Every ambient person flees.", &C.panic, {}, p));
    v.push_back(vm::check("Freeze Traffic", "The vehicles around you stop dead where they are.", &C.freeze_traffic,
                          [] { if (!C.freeze_traffic) unfreeze_traffic(); }, p));
    v.push_back(vm::check("Zero Gravity Around Me", "Vehicles and people around you float off.", &C.zero_g,
                          [] { if (!C.zero_g) restore_gravity(); }, p));
    v.push_back(vm::check("Black Hole", "Pulls the vehicles and people around you into a point 25 m ahead of you.", &C.black_hole,
                          [] { if (C.black_hole) C.magnet = false; }, p));
    v.push_back(vm::check("Magnet", "Pulls the vehicles and people around you toward you.", &C.magnet,
                          [] { if (C.magnet) C.black_hole = false; }, p));
    v.push_back(vm::fslider("Pull Strength (m/s)", "For Black Hole and Magnet.", &C.hole_speed, 5.0f, 60.0f, 5.0f));
    v.push_back(vm::button("Delete Nearby Vehicles", xnote(""), [] { each_nearby(1, [](ent e) { delete_entity(e); }, "deleted vehicles"); }, p && x));
    v.push_back(vm::button("Delete Nearby Peds", xnote(""), [] { each_nearby(2, [](ent e) { delete_entity(e); }, "deleted peds"); }, p && x));
    v.push_back(vm::button("Kill Nearby Peds", xnote(""),
                           [] { each_nearby(2, [](ent e) { g_jobs.add1("SET_ENTITY_HEALTH", args().e(e).i(0).i(0).i(0).i(0).i(0)); }, "killed"); }, p && x));
    v.push_back(vm::islider("Explosion Type", "For the explosions below (and the World Options page).", &g_m.explosion_type, 0, 40, 1));
    v.push_back(vm::button("Explosion Ring", xnote("Eight explosions in a ring 12 m around you."), [] {
        for (int i = 0; i < 8; ++i) {
            const float a = static_cast<float>(i) * 0.785398f;
            explosion_at({g_me.pos.x + std::cos(a) * 12.0f, g_me.pos.y + std::sin(a) * 12.0f, g_me.pos.z}, g_m.explosion_type);
        }
    }, p && x));
    v.push_back(vm::check("Meteor Shower", xnote("Explosions rain down around you."), &C.meteors, {}, p && x));
    v.push_back(vm::check("Raining Props", xnote("Props fall from the sky around you (the last 20 stay)."), &C.rain_props, [] {
        if (!C.rain_props) { for (const auto &e : g_props.rain) delete_entity(e); g_props.rain.clear(); }
    }, p && x));
    v.push_back(vm::button("Start A Fire Ahead", "A fire 8 m in front of you.",
                           [] { call("START_SCRIPT_FIRE", args().p(ahead_of(8.0f)).f(60.0f).i(0).f(5.0f).i(0)); }, p));
    v.push_back(vm::button("Put Out Fires Around Me", "", [] { call("STOP_FIRE_IN_RANGE", args().p(g_me.pos).f(40.0f)); }, p));
}

inline void page_fx(std::vector<vm::item> &v, bool p, bool x) {
    v.push_back(note_row(g_fx.note));
    std::vector<std::string> names;
    for (const auto &e : effects) names.push_back(std::string(e.label) + (e.seen ? "" : " *"));
    v.push_back(vm::list("Effect", "* = the effect name is in the game's data but not seen played by its scripts.", &g_fx_sel, names));
    v.push_back(vm::fslider("Effect Size", "", &g_fx.size, 0.2f, 5.0f, 0.2f));
    v.push_back(vm::button("Play Once In Front Of Me", xnote(""), [] { g_fx.start(g_fx_sel, false, false); }, p && x && !g_fx.step));
    v.push_back(vm::button("Start Looped On Me", xnote(""), [] { g_fx.start(g_fx_sel, true, false); }, p && x && !g_fx.step));
    v.push_back(vm::button("Start Looped On My Vehicle", xnote(""), [] { g_fx.start(g_fx_sel, true, true); }, p && x && !g_fx.step && g_me.in_vehicle));
    v.push_back(vm::button("Stop All Looped Effects", "", [] { g_fx.stop_all(); }, !g_fx.loops.empty()));
    v.push_back(vm::button("Remove Effects Around Me", "", [] { call("REMOVE_PARTICLE_FX_IN_RANGE", args().p(g_me.pos).f(30.0f)); }, p));
}

inline void page_env(std::vector<vm::item> &v, bool p, bool x) {
    v.push_back(vm::button("No Traffic", "Turns the population override on with no vehicles.", [] { g_m.density = true; g_m.vehicles = 0; }));
    v.push_back(vm::button("No People", "Turns the population override on with no people.", [] { g_m.density = true; g_m.peds = 0; }));
    v.push_back(vm::button("Empty World", "No vehicles and no people.", [] { g_m.density = true; g_m.vehicles = 0; g_m.peds = 0; }));
    v.push_back(vm::button("Normal Population", "Gives the population back to the game.", [] { g_m.density = false; g_m.vehicles = 1; g_m.peds = 1; }));
    v.push_back(vm::check("Population Override", "", &g_m.density));
    v.push_back(vm::fslider("Ped Density", "", &g_m.peds, 0, 1, 0.1f));
    v.push_back(vm::fslider("Vehicle Density", "", &g_m.vehicles, 0, 1, 0.1f));
    v.push_back(vm::button("Fill The Streets Now", "Fills the population around you at once.",
                           [] { call("INSTANTLY_FILL_PED_POPULATION", args()); call("INSTANTLY_FILL_VEHICLE_POPULATION", args()); }, p));
    v.push_back(vm::check("Ambient Road Traffic", "Off: no new traffic on the roads.", &E.road_pop, [] {
        if (E.road_pop) call("ENABLE_AMBIENT_ROAD_POPULATION", args());
        else call("DISABLE_AMBIENT_ROAD_POPULATION", args().i(1).i(1));
    }, p));
    v.push_back(vm::check("Random Trains", "", &E.trains, [] { call("SET_RANDOM_TRAINS", args().i(E.trains ? 1 : 0)); }, p));
    v.push_back(vm::button("Delete All Trains", "", [] { call("DELETE_ALL_TRAINS", args()); }, p));
    v.push_back(vm::button(E.reveal ? "Revealing The Map..." : "Reveal Map", "Lifts the fog off the map in a 12 km square around you "
                           "(stays in your save).", [] { E.reveal = true; E.reveal_i = 0; E.reveal_at = g_me.pos; }, p && !E.reveal));
    v.push_back(vm::check("Show Whole Map", xnote("Hides the fog on the whole map and minimap, with the game's own switch for it (the "
                          "one its scripts use). Nothing is written to your save: off brings the fog back as it was. Not yet tried "
                          "in the game."),
                          &E.hide_fow, {}, p && g_m.experimental));
    v.push_back(vm::list("Gravity", xnote(""), &E.gravity, {"Normal", "Low", "Very Low", "Zero"},
                         [] { call("SET_GRAVITY_LEVEL", args().i(static_cast<uint64_t>(E.gravity))); }));
    v.push_back(vm::fslider("Calm Wave Height", xnote("1 = the game's waves."), &E.waves, 0.0f, 3.0f, 0.1f,
                            [] { call("SET_CALMED_WAVE_HEIGHT_SCALER", args().f(E.waves)); }));
    v.push_back(vm::fslider("Water Override Strength", xnote(""), &E.water, 0.0f, 1.0f, 0.1f,
                            [] { call("WATER_OVERRIDE_SET_STRENGTH", args().f(E.water)); }));
    vm::item sea = vm::fslider("Sea Level", xnote("Floods or drains the sea: metres added to every water height the game works out "
                           "(0 = the game's own sea; -50 to +120). Stays until you set it back to 0 or restart. Not yet tried "
                           "in the game."), &E.sea, -50.0f, 120.0f, 1.0f, [] {
        if (g_m.experimental && call(&sea_level, {f32(E.sea)}) && g_log)
            g_log(("vimenu: world: Sea Level " + std::to_string(static_cast<int>(E.sea)) + " m (_SET_SEA_LEVEL_OFFSET)").c_str());
    });
    sea.enabled = g_m.experimental;
    v.push_back(sea);
    (void)x;
}

inline void page_keys(std::vector<vm::item> &v, bool, bool) {
    v.push_back(info("F5: open / close VI Menu"));
    v.push_back(info("Arrows or numpad 8/2/4/6: move / change"));
    v.push_back(info("Enter or numpad 5: select;  Backspace or numpad 0: back"));
    v.push_back(info("Controller: d-pad, A select, B back"));
    v.push_back(info("F3: freecam on / off (hold when stopping: stay there)"));
    v.push_back(info("Freecam: W A S D, Q / E down / up, arrows look"));
    v.push_back(info("Freecam: Shift fast, Ctrl slow"));
    v.push_back(info("NoClip: left stick, RT up, LT down, A fast (keys: W/S A/D, Space, Ctrl, Shift)"));
    v.push_back(info("Bullet Time: hold the right mouse button"));
}

inline void page_dev(std::vector<vm::item> &v, bool, bool) {
    v.push_back(vm::check("Show Entity Handles", "Draws the handle of the closest vehicle, what you aim at, and you.", &S.dev_handles));
    v.push_back(vm::check("Show Entity Models", "Draws the model id of the closest vehicle and of what you aim at.", &S.dev_models));
    v.push_back(vm::check("Ticks Overlay", "Shows a panel listing every loop VI Menu's world module runs and whether it is on.", &S.dev_ticks));
    v.push_back(vm::check("Coordinates Display", "Your position, heading and speed at the top of the screen.", &g_m.show_coords));
    tr::block *b = g_ch.get();
    char l[96];
    sprintf_s(l, "Channel: %s, %zu job(s) waiting", b ? (b->beat.load() ? "up" : "loading") : "none", g_jobs.waiting());
    v.push_back(info(l));
}

inline void page_about(std::vector<vm::item> &v, bool, bool) {
    v.push_back(info(std::string("VI Menu ") + version, "A trainer for the title on Windows, run through the Darner layer's host channel."));
    v.push_back(info("Inspired by vMenu (tomgrobbe/vMenu)", "Menu layout and labels follow vMenu, the FiveM trainer."));
    v.push_back(info("Natives from the game's own scripts", "Slot layouts read from the decompiled scripts; unconfirmed ones sit behind Experimental."));
    v.push_back(info("Settings: VIMenu-World.ini next to the add-on"));
}

// ---------------------------------------------------------------- registration

inline bool reg_pages = [] {
    vm::register_page(P_WORLD, "Weather & Time", page_world);
    vm::register_page(P_WORLD_MORE, "More Weather & Time", page_world_more);
    vm::register_page(P_WEATHER_UNNAMED, "Unnamed Weather Types", page_weather_unnamed);
    vm::register_page(P_PROPS, "Prop Spawner", page_props);
    vm::register_page(P_PROP_CATS, "Spawn Prop By Category", page_prop_cats);
    vm::register_page(P_PROP_CHUNKS, "Props", page_prop_chunks);
    vm::register_page(P_PROP_ITEMS, "Props", page_prop_items);
    vm::register_page(P_PROP_RECENT, "Recently Spawned", page_prop_recent);
    vm::register_page(P_PROP_MINE, "My Props", page_prop_mine);
    vm::register_page(P_PROP_EDIT, "Edit Prop", page_prop_edit);
    vm::register_page(P_PROP_SETS, "Saved Prop Sets", page_prop_sets);
    vm::register_page(P_PROP_SET, "Prop Set", page_prop_set);
    vm::register_page(P_FILM, "Filmmaker", page_film);
    vm::register_page(P_FILM_CAM, "Camera Settings", page_film_cam);
    vm::register_page(P_FILM_TARGET, "Target Lock", page_film_target);
    vm::register_page(P_FILM_SHOTS, "Saved Shots", page_film_shots);
    vm::register_page(P_FILM_PATH, "Camera Path", page_film_path);
    vm::register_page(P_FILM_KEYS, "Keyframes", page_film_keys);
    vm::register_page(P_DISPLAY, "Display Settings", page_display);
    vm::register_page(P_MISC, "Miscellaneous Settings", page_misc);
    vm::register_page(P_CHAOS, "World Chaos", page_chaos);
    vm::register_page(P_FX, "Particle Effects", page_fx);
    vm::register_page(P_ENV, "Population & Environment", page_env);
    vm::register_page(P_KEYS, "Keybinds", page_keys);
    vm::register_page(P_DEV, "Developer Features", page_dev);
    vm::register_page(P_ABOUT, "About VI Menu", page_about);
    return true;
}();

// Main menu entries in vMenu's order.
inline bool reg_main = vm::register_main([](std::vector<vm::item> &v, bool, bool) {
    v.push_back(vm::sub("World Related Options", "Weather and time of day, blackout, time-lapse.", P_WORLD));
    v.push_back(vm::sub("Prop Spawner", "Put objects into the world and push them around until they sit where you want them.", P_PROPS));
    v.push_back(vm::sub("Filmmaker", "Set up cinematic shots with the freecam: camera settings, target lock, saved shots and camera paths.", P_FILM));
    v.push_back(vm::sub("Display Settings", "Change what VI Menu draws on your screen, from the speedometer to the clock.", P_DISPLAY));
    v.push_back(vm::sub("Misc Settings", "World chaos, particles, population, keybinds and saved settings.", P_MISC));
    v.push_back(vm::sub("Developer Features", "Development and debugging tools.", P_DEV));
    v.push_back(vm::sub("About", "VI Menu, version and credits.", P_ABOUT));
});

inline bool reg_tick = vm::register_tick([] { tick(); });

} // namespace vx::vi::world
