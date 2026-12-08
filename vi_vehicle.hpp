// VI Menu module: VEHICLES / GARAGE / TELEPORT, laid out like vMenu (tomgrobbe/vMenu, GPL-3.0): "Vehicle Related Options"
// (Vehicle Options with its submenus, Vehicle Spawner, Saved Vehicles, Personal Vehicle) and "Teleport Options".
// Ideas from vMenu, gta6-menu-base (which natives work on this title) and VIMenu; all code our own.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Natives only through the host channel. Slot rules of this title: an entity and a vector take two slots each, floats
// sit in a slot's low 32 bits, models are 64-bit ids. Natives from natives.hpp (slot counts confirmed from the game's
// scripts, argument values copied from real call sites) run without Experimental; natives from natives_more.hpp
// (slot counts derived, source "derived") and guessed argument values only run with Experimental on. The guard is in
// fire()/ask() themselves, so a toggle left on stops calling a derived native when Experimental goes off.
// Not offered (no native on this build): plate style, mod kits/upgrade slots, liveries, extras, wheel type/rims,
// stance, xenon/headlight colour, tyre smoke, turbulence, radio, blips, horn tunes, torque multiplier. Paint, neon colour,
// window tint and styling are the game's look recipes (see add_recipe below). The plate's text goes through the game's own
// plate functions (vi_addr.hpp, Licence Plate).
// GET_CLOSEST_VEHICLE is not used (flags 70 froze the game); GET_PED_NEARBY_VEHICLES writes a VM array (not used).
//
// Page ids 400-699 (vmenu.hpp "VI Menu modules").
#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>
#include "vmenu.hpp"
#include "natives_any.hpp"
#include "vi_addr.hpp"
// The map's places and the vehicle look recipes: game-derived, so not in the public source. Without the file the
// Map categories and the look lists are left out.
#if __has_include("vi_vehicle_data.hpp")
#include "vi_vehicle_data.hpp"
#include "emergency_data.hpp"
#define VI_HAVE_VEHICLE_DATA 1
#else
#define VI_HAVE_VEHICLE_DATA 0
namespace vx::vi::vehicle::data {
struct place { const char *category; const char *name; float x, y, z; };
inline constexpr const char *place_categories[] = {""};
inline constexpr place places[] = {{"", "", 0, 0, 0}};
struct recipe { const char *group; const char *label; const char *name; };
inline constexpr const char *recipe_groups[] = {""};
inline constexpr recipe recipes[] = {{"", "", ""}};
} // namespace vx::vi::vehicle::data
#endif

namespace vx::vi::vehicle {

namespace vm = vx::vmenu;
namespace tn = vx::trainer;
using tn::f32;
using tn::vec;
using vm::item;

// ---------------------------------------------------------------- page ids

enum page : int {
    P_VRO = 400, P_VOPT = 401, P_MODS = 402, P_COLOURS = 403, P_LIVERIES = 404, P_EXTRAS = 405, P_NEON = 406,
    P_LIGHTS = 407, P_WHEELS = 408, P_PLATE = 409, P_DOORS = 410, P_WINDOWS = 411, P_GOD = 412, P_ENGINE = 413,
    P_HANDLING = 414, P_DAMAGE = 415,
    P_SPAWNER = 420, P_SPAWN_CATS = 421, P_SPAWN_LIST = 422, P_SPAWN_NAME = 423, P_SPAWN_POLICE = 424, P_SPAWN_FORCE = 425,
    P_SPAWN_PSETS = 426,
    P_SAVED = 430, P_SAVED_CAT = 431, P_SAVED_VEH = 432,
    P_PV = 440, P_PV_DOORS = 441, P_PV_WINDOWS = 442,
    P_TP = 500, P_TP_COORDS = 501, P_TP_CATS = 502, P_TP_CAT = 503, P_TP_DEL_CAT = 506, P_TP_DEL_POS = 507,
    P_TP_DEL_POS_IN = 508, P_TP_SEARCH = 509,
    P_TEXT = 600,
};

// ---------------------------------------------------------------- natives through the channel

// nat::find_any keeps its own index (a std::string made per lookup for a map here cost more than the lookup).
inline const nat::native *nat_of(const char *name) { return nat::find_any(name); }
inline bool derived(const nat::native *n) { return n && n->source && std::strcmp(n->source, "derived") == 0; }
inline bool exp_on() { return tn::g_m.experimental; }
// Whether a native can be called now (known, and Experimental on for derived ones).
inline bool usable(const char *name) {
    const nat::native *n = nat_of(name);
    return n && (!derived(n) || exp_on());
}
inline bool fire_n(const nat::native *n, const std::vector<uint64_t> &a, bool needs_exp) {
    if (!n || a.size() != n->argc) return false;
    if ((needs_exp || derived(n)) && !exp_on()) return false;
    if (tn::g_ch.fire(n, a)) return true;
    // All slots busy (bursts: car switch with god mode on): sent later by the base's queue.
    if (tn::g_queue.size() < 256) tn::g_queue.push_back({n, a});
    return true;
}
inline bool fire(const char *name, const std::vector<uint64_t> &a, bool needs_exp = false) {
    return fire_n(nat_of(name), a, needs_exp);
}

// A call whose results are wanted: done(ok, rets) runs once it ran (rets are zero when it failed).
using done_fn = std::function<void(bool, const uint64_t *)>;
struct pending { int slot; done_fn done; };
inline std::vector<pending> g_asks;
inline bool ask_n(const nat::native *n, const std::vector<uint64_t> &a, done_fn done, bool needs_exp = false) {
    static const uint64_t zero[4] = {0, 0, 0, 0};
    const bool ok = n && a.size() == n->argc && !((needs_exp || derived(n)) && !exp_on());
    const int s = ok ? tn::g_ch.post(n, a) : -1;
    if (s < 0) {
        if (done) done(false, zero);
        return false;
    }
    g_asks.push_back({s, std::move(done)});
    return true;
}
inline bool ask(const char *name, const std::vector<uint64_t> &a, done_fn done, bool needs_exp = false) {
    return ask_n(nat_of(name), a, std::move(done), needs_exp);
}
inline void asks_tick() {
    for (size_t i = 0; i < g_asks.size();) {
        const uint32_t st = tn::g_ch.state(g_asks[i].slot);
        if (st != tr::DONE && st != tr::FAILED) { ++i; continue; }
        uint64_t r[4] = {0, 0, 0, 0};
        if (st == tr::DONE)
            for (int k = 0; k < 4; ++k) r[k] = tn::g_ch.rets(g_asks[i].slot)[k];
        tn::g_ch.free(g_asks[i].slot);
        done_fn d = std::move(g_asks[i].done);
        g_asks.erase(g_asks.begin() + static_cast<std::ptrdiff_t>(i));
        if (d) d(st == tr::DONE, r);
    }
}

// ---------------------------------------------------------------- entities, notes, keys

struct ent {
    uint64_t a = 0, b = 0;
    bool ok() const { return (a | b) != 0; }
    bool operator==(const ent &o) const { return a == o.a && b == o.b; }
    bool operator!=(const ent &o) const { return !(*this == o); }
};
inline ent me() { return {tn::g_me.ped[0], tn::g_me.ped[1]}; }
inline ent car() { return tn::g_me.in_vehicle ? ent{tn::g_me.veh[0], tn::g_me.veh[1]} : ent{}; }
inline bool have() { return tn::g_me.have; }
inline bool in_car() { return tn::g_me.have && tn::g_me.in_vehicle; }
inline uint64_t i64(int v) { return static_cast<uint64_t>(static_cast<int64_t>(v)); }
inline uint64_t b64(bool v) { return v ? 1ull : 0ull; }
inline std::vector<uint64_t> with_vec(std::vector<uint64_t> a, vec v) { tn::pack(a, v); return a; }

inline std::string g_note;
inline DWORD g_note_at = 0;
inline void note(std::string s) { g_note = std::move(s); g_note_at = GetTickCount(); }
// Always one row (a row appearing and going would move the selection).
inline void status_item(std::vector<item> &v) {
    const bool fresh = !g_note.empty() && GetTickCount() - g_note_at < 10000;
    v.push_back(vm::button("Status: " + (fresh ? g_note : std::string("-")), "", {}, false));
}

// Press-again confirmation (vMenu asks before destructive actions).
inline std::string g_confirm;
inline DWORD g_confirm_until = 0;
inline bool confirmed(const std::string &key) {
    const DWORD now = GetTickCount();
    if (g_confirm == key && now < g_confirm_until) { g_confirm.clear(); return true; }
    g_confirm = key;
    g_confirm_until = now + 4000;
    return false;
}
inline std::string confirm_label(const std::string &key, const std::string &label) {
    return g_confirm == key && GetTickCount() < g_confirm_until ? "Press again to confirm: " + label : label;
}

inline bool foreground() {
    DWORD pid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    return pid == GetCurrentProcessId();
}
inline bool key_down(int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; }
// Keys the game should see as controls: only while the menu is closed and the game has the focus.
inline bool play_keys() { return !vm::g.open && foreground(); }

inline void open_page(int id) {
    if (id >= 0 && id < 2048) vm::g.sel[id] = vm::g.top[id] = 0;
    vm::g.stack.push_back(id);
}
inline void close_page() {
    if (vm::g.stack.size() > 1) vm::g.stack.pop_back();
}

inline std::string trim(std::string s) {
    while (!s.empty() && s.back() == ' ') s.pop_back();
    size_t i = 0;
    while (i < s.size() && s[i] == ' ') ++i;
    return s.substr(i);
}
inline std::string lower(std::string s) {
    for (auto &c : s) c = static_cast<char>(c >= 'A' && c <= 'Z' ? c + 32 : c);
    return s;
}

// ---------------------------------------------------------------- typing (there is no text item in the menu)

// Letters, the top-row digits, space, - _ . , ; Delete erases. Backspace and Enter stay the menu's keys.
struct typer {
    std::string buf;
    size_t max = 40;
    int frame = -100;
    bool down[256] = {};
    void poll() {
        vm::g_build_live = true; // edges are seen only on consecutive frames: the page is built every tick
        const int f = ImGui::GetFrameCount();
        if (f == frame) return;
        const bool fresh = f != frame + 1;
        frame = f;
        const bool fg = foreground();
        const bool shift = key_down(VK_SHIFT);
        auto edge = [&](int vk) {
            const bool d = fg && key_down(vk);
            const bool e = d && !down[vk] && !fresh;
            down[vk] = d;
            return e;
        };
        auto add = [&](char c) { if (buf.size() < max) buf += c; };
        for (int vk = 'A'; vk <= 'Z'; ++vk)
            if (edge(vk)) add(static_cast<char>(shift ? vk : vk + 32));
        for (int vk = '0'; vk <= '9'; ++vk)
            if (edge(vk)) add(static_cast<char>(vk));
        if (edge(VK_SPACE)) add(' ');
        if (edge(VK_OEM_MINUS)) add(shift ? '_' : '-');
        if (edge(VK_OEM_PERIOD)) add('.');
        if (edge(VK_OEM_COMMA)) add(',');
        if (edge(VK_SUBTRACT)) add('-');
        if (edge(VK_DELETE) && !buf.empty()) buf.pop_back();
    }
};

// The text entry page: a prompt, what was typed, OK / Clear / Cancel.
struct text_entry {
    typer t;
    std::string prompt;
    std::function<void(const std::string &)> ok;
};
inline text_entry g_text;
inline void open_text(std::string prompt, std::string initial, std::function<void(const std::string &)> ok) {
    g_text.prompt = std::move(prompt);
    g_text.t.buf = std::move(initial);
    g_text.ok = std::move(ok);
    open_page(P_TEXT);
}
inline void typed_line(std::vector<item> &v, const typer &t, const char *what) {
    item it = vm::button(std::string(what) + ": " + t.buf + "_", "Type with the keyboard; Delete erases the last character.", {}, false);
    v.push_back(it);
}

// ---------------------------------------------------------------- files next to the add-on

inline void dir_anchor() {}
inline std::wstring addon_file(const wchar_t *name) {
    HMODULE h = nullptr;
    wchar_t path[MAX_PATH] = {};
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCWSTR>(&dir_anchor), &h))
        GetModuleFileNameW(h, path, MAX_PATH);
    std::wstring p = path;
    const size_t cut = p.find_last_of(L"\\/");
    p = cut == std::wstring::npos ? std::wstring() : p.substr(0, cut + 1);
    return p + name;
}
inline std::vector<std::vector<std::string>> read_rows(const wchar_t *name) {
    std::vector<std::vector<std::string>> rows;
    FILE *f = nullptr;
    if (_wfopen_s(&f, addon_file(name).c_str(), L"r") != 0 || !f) return rows;
    char line[1024];
    while (fgets(line, sizeof(line), f)) {
        std::string s = line;
        while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();
        if (s.empty()) continue;
        std::vector<std::string> cols;
        size_t at = 0;
        for (;;) {
            const size_t tab = s.find('\t', at);
            cols.push_back(s.substr(at, tab == std::string::npos ? std::string::npos : tab - at));
            if (tab == std::string::npos) break;
            at = tab + 1;
        }
        rows.push_back(std::move(cols));
    }
    fclose(f);
    return rows;
}
inline void write_text(const wchar_t *name, const std::string &text) {
    FILE *f = nullptr;
    if (_wfopen_s(&f, addon_file(name).c_str(), L"w") != 0 || !f) { note("could not write the save file"); return; }
    fputs(text.c_str(), f);
    fclose(f);
}
inline std::string clean(std::string s) {
    for (auto &c : s) if (c == '\t' || c == '\n' || c == '\r') c = ' ';
    return trim(s);
}

// ---------------------------------------------------------------- vehicle names, recipes (paint, neon, styling)

inline std::string model_label(uint64_t model) {
    for (const auto &m : tn::vehicle_models)
        if (m.id == model) return m.label;
    char b[32];
    sprintf_s(b, "Model %016llX", static_cast<unsigned long long>(model));
    return b;
}

inline int recipe_count() { return VI_HAVE_VEHICLE_DATA ? static_cast<int>(sizeof(data::recipes) / sizeof(data::recipes[0])) : 0; }
inline const std::vector<uint32_t> &recipe_hashes() {
    static std::vector<uint32_t> h;
    if (h.empty())
        for (int i = 0; i < recipe_count(); ++i) h.push_back(tn::joaat(data::recipes[i].name));
    return h;
}
inline std::vector<int> recipes_in(const char *group) {
    std::vector<int> v;
    for (int i = 0; i < recipe_count(); ++i)
        if (std::strcmp(data::recipes[i].group, group) == 0) v.push_back(i);
    return v;
}
inline int recipe_index(uint32_t hash) {
    const auto &h = recipe_hashes();
    for (int i = 0; i < static_cast<int>(h.size()); ++i)
        if (h[i] == hash) return i;
    return -1;
}

// What this menu put on each vehicle (to save it in the garage and to take it off again).
inline std::map<std::pair<uint64_t, uint64_t>, std::vector<uint32_t>> g_applied;
inline std::vector<uint32_t> &applied(ent v) { return g_applied[{v.a, v.b}]; }
inline void record_look(ent v, uint32_t hash, bool add) {
    auto &l = applied(v);
    const int ri = recipe_index(hash);
    for (size_t i = 0; i < l.size();) {
        const int li = recipe_index(l[i]);
        const bool same = l[i] == hash || (add && ri >= 0 && li >= 0 && std::strcmp(data::recipes[ri].group, data::recipes[li].group) == 0);
        if (same) l.erase(l.begin() + static_cast<std::ptrdiff_t>(i)); else ++i;
    }
    if (add) l.push_back(hash);
}

// The game's look system. This build has no colour, livery, mod, extra, tint, plate or tyre-smoke setter in the vehicle
// block (the natives sort by name there: SET_VEHICLE_C*, SET_VEHICLE_EXTRA, SET_VEHICLE_LIVERY, SET_VEHICLE_WINDOW_TINT
// fall where only flag/float setters sit, e.g. 0xBF127666B81CD656 takes 3000/8000/20000, 0xDC8C912209CD9763 takes 2500).
// Every look is a recipe, put on with 0xF8D9720AB9633C40(vehicle, recipe hash) and taken off with 0xBAF45734DD937C4E:
// the scripts call the add straight, back to back, with no availability check, no wait and no apply step after it
// (0xA59181FFDB0364A6.ysc.cs:72000-72020, 0x224CF31C94E0534D.ysc.cs:967-974, 0x6F5A59B0B9E4FBBE.ysc.cs:33140 remove then
// 33347 add; 109 add sites in 26 scripts). The menu used to ask 0x2A3EF9B7C56C783A first and add only on a true answer:
// the scripts call that once (shared.ysc.cs:2262475, a wrapper nothing calls), and in game the add never ran. Now the
// add goes straight out. The slot layout (2 vehicle slots, the hash in one) is the scripts', so these run without
// Experimental.
//
// What the add does (b99f876b disassembly): 0x4A7E390 -> 0x4ABE000(ref16, u32 hash): the vehicle's look component
// ([object+0x9C] through 0x4E68150), then 0x3D1E490 looks the hash up in the recipe registry (global 0xAB83EB8, sorted
// u32 hashes at record+0x20; returns silently when it is not there or record+0x19 != 1) and 0x3D1E560 only QUEUES it on
// the component's pending-add list (+0x288; a pending remove at +0x290 is cancelled instead). Nothing on that path reads
// the calling script, so a plugin's add is not per-script like SET_ENTITY_INVINCIBLE. The hash form is right: the
// recipe code compares joaat of recipe names as immediates, POPULATION_CONTROL_NO_CARGO_LOAD / _NO_PROPSET_LIMITER /
// _NO_PROPS (0x280D3A72, 0x7D8583AD, 0x7FA2A4A9 at 0x38114F2-0x3811503) and GLOBAL_AMBIENT_STYLING_MILITARY (0x453EBC).
// The old read-backs proved nothing: 0x49332DB0E89E355E reads another table (global 0x93F35B8, a bit index into
// component+0x3D0), and it was asked in the same tick as the add, before the queue ran. 0x2A3EF9B7C56C783A answers
// whether the recipe is in the vehicle model's own list of recipes (0x3817CB0: the record for component+0x2E0, its
// list at +0x28 plus inherited ones, 0x32EC820); it was 0 for every paint and neon on a Dominatorclassic, whose recipe
// combinations in the game's data (common/00449000.xml) hold only its styling packs, no paint. The read-back now is the
// scripts' own: the recipe's category (0xAC7E989CA0303B7A, -1 when the game does not know the recipe; 0x3817BC0 searches
// the add's registry 0xAB83EB8) and, polled up to 4 s, the recipe the vehicle HAS in that category
// (0x5F92584040AFFA8B, reading the applied list at component+0x308: 0x1244DC0), as shared.ysc.cs:932294-932382
// does before it swaps a recipe.
inline constexpr nat::native add_recipe = {"_ADD_VEHICLE_RECIPE", 0xF8D9720AB9633C40ull, 0x04A7E390u, 3, 0, "0xA59181FFDB0364A6.ysc.cs:72000"};
inline constexpr nat::native remove_recipe = {"_REMOVE_VEHICLE_RECIPE", 0xBAF45734DD937C4Eull, 0x04A8CF40u, 3, 0, "0x6F5A59B0B9E4FBBE.ysc.cs:33140"};
inline constexpr nat::native recipe_avail = {"_IS_RECIPE_AVAILABLE_FOR_VEHICLE", 0x2A3EF9B7C56C783Aull, 0x04A89070u, 3, 1, "shared.ysc.cs:2262475"};
// (recipe hash) -> its category, -1 when the registry has no such recipe (0x4AAADF0).
inline constexpr nat::native recipe_category = {"_GET_VEHICLE_RECIPE_CATEGORY", 0xAC7E989CA0303B7Aull, 0x04A86C40u, 1, 1, "shared.ysc.cs:932294"};
// (vehicle, category) -> the recipe the vehicle has in it, 0 none, -1 no vehicle (0x4AB35E0).
inline constexpr nat::native recipe_in_category = {"_GET_VEHICLE_RECIPE_IN_CATEGORY", 0x5F92584040AFFA8Bull, 0x04A82780u, 3, 1, "0x6F5A59B0B9E4FBBE.ysc.cs:33123"};
// 0x2D3301DFFC5A2B99 (name inferred-medium) sits between STOP_PLAYBACK_RECORDED_VEHICLE and TASK_*; the scripts mostly
// call it beside the alarm natives (0x6823303D69F9EE39.ysc.cs:241131 after IS_VEHICLE_ALARM_ACTIVATED,
// 0x03A7BC8409368B54.ysc.cs:137917 with SET_VEHICLE_ALARM(v, 0)), so it may not be about neons at all. Low confidence.
inline constexpr nat::native neon_suppress = {"SUPPRESS_NEONS_ON_VEHICLE", 0x2D3301DFFC5A2B99ull, 0x04A959E0u, 3, 0, "0x6823303D69F9EE39.ysc.cs:241131"};
// Neon tubes one by one: native 0x10BB3CFC3250A9D5 (VISE calls it SET_VEHICLE_DAMAGE_SCALES). Its handler
// (image+0x4A927B0) passes the vehicle and four cells, each made 0 or 1, to image+0x4A9E430: that copies the vehicle's
// light state (36 bytes from +0x278 of its lights record), puts the four into the bytes at +0x280..+0x283 and hands the
// state to the lights' apply function (image+0xFB00B0), as the headlights (+0x278) and full beam (+0x279) setters next
// to it do. Four on/off bytes in the light state are taken to be the neon tubes; which byte is which side is not known.
inline constexpr nat::native neon_tubes = {"neon tubes (4 on/off cells)", 0x10BB3CFC3250A9D5ull, 0x04A927B0u, 6, 0, "image+0x4A9E430"};
// Licence Plate (vi_addr.hpp, run by vimenu.asi with the game's own functions): a made-up hash the asi takes itself.
// Cells (op, vehicle, vehicle, 0); the plate text in the slot's text. ret[0] vi_addr.hpp result, [1] / [2] the plate's
// 8 characters before / after.
inline constexpr nat::native addr_req = {"vimenu: plate text (the game's own plate functions)", addr::request_hash, 0, 4, 3, "vimenu"};

// The one RGB setter in the vehicle block: 0xF572D40E6E37C972(entity, r, g, b), handler 0x4A90010 -> 0x4AA19C0. It
// resolves the entity (0xD35050, as the recipe natives), takes component 0x15 of [object+0x28] (0x4F56F90), refuses any
// channel above 255, stores the colour as floats at +0x154/+0x158/+0x15C and marks the component dirty (0x50B6BD0).
// Called once in the scripts, on a script vehicle with (216, 136, 191) (0x1CA791F7440E8144.ysc.cs:53100). Which part
// of the vehicle the colour goes to is not known (body, a light, the neons), and nothing reads it back: Experimental.
inline constexpr nat::native rgb_tint = {"_SET_ENTITY_MATERIAL_TINT", 0xF572D40E6E37C972ull, 0x04A90010u, 5, 0, "0x1CA791F7440E8144.ysc.cs:53100"};

// The log (set by asi/vimenu_asi.cpp): one line per styling action, what was called and what was read back.
inline void (*g_log)(const char *) = nullptr;
inline void vlog(const std::string &s) { if (g_log) g_log(("vimenu: vehicle look: " + s).c_str()); }
inline std::string recipe_text(uint32_t h) {
    char b[16];
    sprintf_s(b, "%08X", h);
    const int i = recipe_index(h);
    return i >= 0 ? std::string(data::recipes[i].name) + " (" + b + ")" : std::string(b);
}

// Look changes go one at a time, 0.5 s apart, each with its read-back.
struct look_req { ent v; uint32_t hash; bool add; };
inline std::deque<look_req> g_look_q;
inline DWORD g_look_next = 0;
inline bool g_look_busy = false;
inline void queue_look(ent v, uint32_t hash, bool add) {
    if (!v.ok() || !hash) return;
    g_look_q.push_back({v, hash, add});
}
inline std::string hex32(uint32_t h) {
    char b[16];
    sprintf_s(b, "%08X", h);
    return b;
}
inline constexpr uint32_t no_recipe = 0xFFFFFFFFu; // the natives' -1 (low 32 bits)

// The delayed half of a look's read-back: what the vehicle has in the recipe's category once the game's queue ran
// (what runs that queue is not known): read every 0.5 s from 0.5 s after the call until it matches or 4 s have gone.
// A newer look on the same vehicle and category makes the older check moot (it would read the newer one).
struct look_check { look_req q; std::string did; bool cat_ok; uint32_t cat; int avail; DWORD due; uint32_t seq; DWORD start; };
inline std::deque<look_check> g_checks;
inline std::map<std::pair<std::pair<uint64_t, uint64_t>, uint32_t>, uint32_t> g_cat_seq; // (vehicle, category) -> last look
inline uint32_t g_look_seq = 0;
inline bool g_check_busy = false;
inline constexpr DWORD look_poll_ms = 500, look_give_up_ms = 4000;

inline void checks_tick() {
    if (g_checks.empty() || g_check_busy || GetTickCount() < g_checks.front().due) return;
    const look_check k = g_checks.front();
    g_checks.pop_front();
    std::string head = k.did + "; read back: category " + (!k.cat_ok ? std::string("?") : k.cat == no_recipe ? std::string("-1") : hex32(k.cat)) +
                       ", fits this model (0x2A3EF9B7C56C783A) " + (k.avail < 0 ? std::string("?") : std::to_string(k.avail));
    if (!k.cat_ok) {
        vlog(head + " (the category read failed: no in-category read)");
        return;
    }
    if (k.cat == no_recipe) {
        vlog(head + ": NOT TAKEN, the game has no recipe with this hash (not loaded, or not its name)");
        return;
    }
    if (g_cat_seq[{{k.q.v.a, k.q.v.b}, k.cat}] != k.seq) {
        vlog(head + "; in-category read skipped: a newer look in that category followed");
        return;
    }
    g_check_busy = true;
    ask_n(&recipe_in_category, {k.q.v.a, k.q.v.b, k.cat}, [k, head](bool ok, const uint64_t *r) {
        g_check_busy = false;
        const DWORD t = GetTickCount();
        const std::string after = "; in category after " + std::to_string(t - k.start) + " ms: ";
        if (!ok) { vlog(head + after + "? (the read failed)"); return; }
        const uint32_t now = static_cast<uint32_t>(r[0]);
        const bool took = now != no_recipe && (k.q.add ? now == k.q.hash : now != k.q.hash);
        if (!took && now != no_recipe && t - k.start < look_give_up_ms) {
            look_check again = k;
            again.due = t + look_poll_ms;
            g_checks.push_front(again);
            return;
        }
        std::string has = now == no_recipe ? std::string("-1 (no vehicle)") : now == 0 ? std::string("none") : recipe_text(now);
        std::string verdict;
        if (now == no_recipe) verdict = "? (the vehicle is gone)";
        else if (k.q.add) verdict = took ? "TOOK: the vehicle has it" : "NOT TAKEN: not on the vehicle after " + std::to_string(t - k.start) + " ms";
        else verdict = took ? "TOOK: taken off" : "NOT TAKEN: still on";
        if (k.q.add && !took && k.avail == 0) verdict += " (this model does not offer the recipe)";
        vlog(head + after + has + ": " + verdict);
        if (k.q.add) note(took ? "The look is on." : "This vehicle did not take that look (see the log).");
    });
}

// "Which Looks Fit": asks 0x2A3EF9B7C56C783A for every look of this menu on the current vehicle, then logs what the
// vehicle has in each look group's category now. One ask at a time.
struct look_scan { ent v; size_t i = 0; std::vector<std::string> fit; size_t g = 0; bool on = false; std::string has; };
inline look_scan g_scan;
inline bool g_scan_busy = false;
inline void start_look_scan(ent v) {
    if (!v.ok() || recipe_count() == 0) return;
    g_scan = look_scan{};
    g_scan.v = v;
    g_scan.on = true;
    note("Checking this vehicle's looks...");
}
inline void scan_tick() {
    if (!g_scan.on || g_scan_busy) return;
    const ent v = g_scan.v;
    if (g_scan.i < static_cast<size_t>(recipe_count())) {
        const size_t i = g_scan.i++;
        g_scan_busy = true;
        ask_n(&recipe_avail, {v.a, v.b, recipe_hashes()[i]}, [i](bool ok, const uint64_t *r) {
            g_scan_busy = false;
            if (ok && (r[0] & 0xFF)) g_scan.fit.push_back(std::string(data::recipes[i].group) + ": " + data::recipes[i].name);
        });
        return;
    }
    constexpr size_t groups = sizeof(data::recipe_groups) / sizeof(data::recipe_groups[0]);
    if (VI_HAVE_VEHICLE_DATA && g_scan.g < groups) {
        const char *group = data::recipe_groups[g_scan.g++];
        const std::vector<int> ids = recipes_in(group);
        if (ids.empty()) return;
        const uint32_t first = recipe_hashes()[static_cast<size_t>(ids[0])];
        g_scan_busy = true;
        ask_n(&recipe_category, {first}, [v, group](bool ok, const uint64_t *r) {
            const uint32_t cat = ok ? static_cast<uint32_t>(r[0]) : no_recipe;
            if (cat == no_recipe) {
                g_scan.has += std::string(g_scan.has.empty() ? "" : ", ") + group + (ok ? " -1 (recipe unknown to the game)" : " ? (read failed)");
                g_scan_busy = false;
                return;
            }
            ask_n(&recipe_in_category, {v.a, v.b, cat}, [group, cat](bool ok2, const uint64_t *r2) {
                g_scan_busy = false;
                const uint32_t now = ok2 ? static_cast<uint32_t>(r2[0]) : no_recipe;
                g_scan.has += std::string(g_scan.has.empty() ? "" : ", ") + group + " [" + hex32(cat) + "] " +
                              (now == no_recipe ? std::string("?") : now == 0 ? std::string("none") : recipe_text(now));
            });
        });
        return;
    }
    g_scan.on = false;
    std::string fit;
    for (const auto &f : g_scan.fit) fit += (fit.empty() ? "" : ", ") + f;
    vlog("Which Looks Fit: " + std::to_string(g_scan.fit.size()) + " of " + std::to_string(recipe_count()) +
         " offered by this model (0x2A3EF9B7C56C783A)" + (fit.empty() ? std::string("") : ": " + fit) +
         "; the vehicle has now (0x5F92584040AFFA8B by category): " + (g_scan.has.empty() ? std::string("-") : g_scan.has));
    note(std::to_string(g_scan.fit.size()) + " of " + std::to_string(recipe_count()) + " looks fit this vehicle (see the log).");
}

inline void looks_tick() {
    checks_tick();
    scan_tick();
    if (g_look_q.empty() || g_look_busy || GetTickCount() < g_look_next) return;
    const look_req q = g_look_q.front();
    g_look_q.pop_front();
    g_look_next = GetTickCount() + 500;
    std::string did;
    if (!q.add) {
        fire_n(&remove_recipe, {q.v.a, q.v.b, q.hash}, false);
        record_look(q.v, q.hash, false);
        did = "_REMOVE_VEHICLE_RECIPE(vehicle, " + recipe_text(q.hash) + ")";
    } else {
        // One of a group at a time: what this menu put on from the same group comes off first.
        const int ri = recipe_index(q.hash);
        for (uint32_t h : std::vector<uint32_t>(applied(q.v))) {
            const int li = recipe_index(h);
            if (h != q.hash && ri >= 0 && li >= 0 && std::strcmp(data::recipes[ri].group, data::recipes[li].group) == 0) {
                fire_n(&remove_recipe, {q.v.a, q.v.b, h}, false);
                did += "_REMOVE_VEHICLE_RECIPE(vehicle, " + recipe_text(h) + "), then ";
            }
        }
        fire_n(&add_recipe, {q.v.a, q.v.b, q.hash}, false);
        record_look(q.v, q.hash, true);
        did += "_ADD_VEHICLE_RECIPE(vehicle, " + recipe_text(q.hash) + ")";
    }
    g_look_busy = true;
    const uint32_t seq = ++g_look_seq;
    ask_n(&recipe_category, {q.hash}, [q, did, seq](bool ok, const uint64_t *r) {
        const uint32_t cat = ok ? static_cast<uint32_t>(r[0]) : no_recipe;
        if (ok && cat != no_recipe) g_cat_seq[{{q.v.a, q.v.b}, cat}] = seq;
        ask_n(&recipe_avail, {q.v.a, q.v.b, q.hash}, [q, did, seq, ok, cat](bool ok2, const uint64_t *r2) {
            g_look_busy = false;
            const int av = ok2 ? static_cast<int>(r2[0] & 0xFF) : -1;
            const DWORD t = GetTickCount();
            g_checks.push_back({q, did, ok, cat, av, t + look_poll_ms, seq, t});
        });
    });
}

// A list of one recipe group: "Stock" takes this menu's choice off again.
inline void recipe_list(std::vector<item> &v, const char *label, const char *desc, const char *group, int *index) {
    const std::vector<int> ids = recipes_in(group);
    if (ids.empty()) return; // no look data
    std::vector<std::string> opts = {"Stock"};
    for (int i : ids) opts.push_back(data::recipes[i].label);
    item it = vm::list(label, std::string(desc) + " (The game's own look recipe; not every vehicle may take it.)", index, opts, [ids, index, group] {
        const ent c = car();
        if (!c.ok()) return;
        if (*index == 0) {
            for (uint32_t h : applied(c)) {
                const int ri = recipe_index(h);
                if (ri >= 0 && std::strcmp(data::recipes[ri].group, group) == 0) queue_look(c, h, false);
            }
            return;
        }
        queue_look(c, recipe_hashes()[ids[static_cast<size_t>(*index - 1)]], true);
    });
    it.enabled = in_car();
    v.push_back(it);
}

// ---------------------------------------------------------------- teleporting (safe landing)

inline void set_coords(ent e, vec at) {
    std::vector<uint64_t> a = with_vec({e.a, e.b}, at);
    for (uint64_t t : {0ull, 1ull, 1ull, 0ull, f32(-1.0f)}) a.push_back(t);  // the scripts' tail
    fire("SET_ENTITY_COORDS", a);
}

inline float g_ground_z = 0.0f;
inline float g_ground_n[4] = {0, 0, 0, 0};

// Teleports the player (or the vehicle they are in). Without a height the entity waits frozen above the spot while
// the ground is asked for (the place streams in), then lands on it; no ground found: back where it came from.
struct tp_job {
    int step = 0;
    vec target, from;
    ent who;
    float probe = 1000.0f;
    bool keep_z = false;  // no ground found: stay at the target height (forward teleports)
    int tries = 0;
    DWORD next = 0;
    bool busy = false;
    uint32_t gen = 0;
    // load: wait for the destination to load before letting go (the waypoint teleport, with Experimental): collision is
    // asked for at the target with every ground probe, and once the entity stands on the ground it stays frozen until the
    // game says collision around it has loaded (or 3 s pass). The ground is asked for up to 12 s, not 6.
    bool load = false;
    int settle = 0;
    void go(vec t, bool known_z, float probe_from = 1000.0f, bool keep = false, bool wait_load = false) {
        if (!have()) return;
        if (step >= 1 && !keep_z) fire("FREEZE_ENTITY_POSITION", {who.a, who.b, 0});  // a teleport still landing
        step = 0;
        ++gen;
        busy = false;
        who = in_car() ? car() : me();
        from = tn::g_me.pos;
        target = t;
        load = wait_load;
        settle = 0;
        if (known_z && load) {
            // REQUEST_COLLISION_AT_COORD(position): the scripts' shape. Placed and held until it has loaded.
            fire("REQUEST_COLLISION_AT_COORD", with_vec({}, t));
            fire("FREEZE_ENTITY_POSITION", {who.a, who.b, 1});
            set_coords(who, t);
            keep_z = false;
            step = 2;
            next = GetTickCount() + 300;
            return;
        }
        if (known_z) {
            set_coords(who, t);
            step = 0;
            return;
        }
        probe = probe_from;
        keep_z = keep;
        if (!keep) {
            fire("FREEZE_ENTITY_POSITION", {who.a, who.b, 1});
            set_coords(who, {t.x, t.y, t.z > 1.0f ? t.z : 500.0f});
        }
        step = 1;
        tries = 0;
        next = GetTickCount() + (keep ? 0 : 400);
    }
    void tick() {
        if (step == 2) { settle_tick(); return; }
        if (step != 1 || busy || GetTickCount() < next) return;
        if (load) fire("REQUEST_COLLISION_AT_COORD", with_vec({}, {target.x, target.y, target.z > 1.0f ? target.z : 0.0f}));
        g_ground_z = 0.0f;
        std::vector<uint64_t> a = with_vec({}, {target.x, target.y, probe});
        a.push_back(reinterpret_cast<uint64_t>(&g_ground_z));
        a.push_back(reinterpret_cast<uint64_t>(g_ground_n));
        busy = true;
        const uint32_t my = gen;
        ask("GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD", a, [this, my](bool ok, const uint64_t *r) {
            if (my != gen) return;  // a newer teleport took over
            busy = false;
            if (ok && (r[0] & 1) && g_ground_z != 0.0f) {
                set_coords(who, {target.x, target.y, g_ground_z + 1.0f});
                if (load && !keep_z) { step = 2; next = GetTickCount() + 300; return; }  // held until it has loaded
                if (!keep_z) fire("FREEZE_ENTITY_POSITION", {who.a, who.b, 0});
                step = 0;
                return;
            }
            if (keep_z || ++tries > (load ? 30 : 15)) {
                if (keep_z) set_coords(who, target);
                else {
                    set_coords(who, from);
                    fire("FREEZE_ENTITY_POSITION", {who.a, who.b, 0});
                    note("Could not work out how high the ground is there.");
                }
                step = 0;
                return;
            }
            next = GetTickCount() + 400;
        });
    }
    // Step 2: standing on the target, frozen; HAS_COLLISION_LOADED_AROUND_ENTITY(entity) (the scripts' shape) every
    // 300 ms, then let go. Not loaded after 3 s: let go anyway (the ground was found, so the spot is there).
    void settle_tick() {
        if (busy || GetTickCount() < next) return;
        busy = true;
        const uint32_t my = gen;
        ask("HAS_COLLISION_LOADED_AROUND_ENTITY", {who.a, who.b}, [this, my](bool ok, const uint64_t *r) {
            if (my != gen) return;
            busy = false;
            const bool loaded = ok && (r[0] & 1);
            if (!loaded && ++settle < 10) { fire("REQUEST_COLLISION_AT_COORD", with_vec({}, target)); next = GetTickCount() + 300; return; }
            fire("FREEZE_ENTITY_POSITION", {who.a, who.b, 0});
            step = 0;
            if (g_log) {
                char b[160];
                sprintf_s(b, "vimenu: teleport: landed at (%.1f, %.1f), collision %s after %d checks", target.x, target.y,
                          loaded ? "loaded" : "not confirmed", settle + 1);
                g_log(b);
            }
        });
    }
};
inline tp_job g_tp;

// Waypoint: IS_WAYPOINT_ACTIVE, _GET_WAYPOINT_COORDS (medium name: Experimental, as the built-in page has it).
inline bool g_wp_busy = false;
inline void teleport_to_waypoint(bool clear_after = false) {
    if (g_wp_busy || !have()) return;
    g_wp_busy = true;
    ask("IS_WAYPOINT_ACTIVE", {}, [clear_after](bool ok, const uint64_t *r) {
        if (!ok || !(r[0] & 1)) { g_wp_busy = false; if (!clear_after) note("No waypoint currently set."); return; }
        ask("_GET_WAYPOINT_COORDS", {}, [clear_after](bool ok2, const uint64_t *r2) {
            g_wp_busy = false;
            if (!ok2) { note("Waypoint is invalid."); return; }
            const vec w = tn::unpack(r2);
            if (w.x == 0.0f && w.y == 0.0f) { note("Waypoint is invalid."); return; }
            // With Experimental: wait for the place to load before letting go (tp_job's load).
            g_tp.go(w, w.z > 1.0f, 1000.0f, false, exp_on());
            if (clear_after) fire("SET_WAYPOINT_OFF", {});
        }, true);
    }, true);
}

// Coordinates typed as "x y z" or "x, y, z" (z left out: the ground there).
inline typer g_coords;
inline vec g_last_coords;
inline bool g_have_coords = false;
inline bool parse_coords(const std::string &s, vec &out, bool &has_z) {
    std::string t = s;
    for (auto &c : t) if (c == ',') c = ' ';
    float a = 0, b = 0, c = 0;
    const int n = sscanf_s(t.c_str(), "%f %f %f", &a, &b, &c);
    if (n < 2) return false;
    out = {a, b, c};
    has_z = n >= 3;
    return true;
}
inline void teleport_to_coords(const std::string &s) {
    vec at;
    bool has_z = false;
    if (!parse_coords(s, at, has_z)) { note("Type three numbers separated by a comma or a space."); return; }
    g_last_coords = at;
    g_have_coords = true;
    g_tp.go(at, has_z && at.z != 0.0f);
}

// ---------------------------------------------------------------- spawning (Experimental: the async create native)

inline void delete_vehicle(ent v) {
    // DELETE_VEHICLE takes the address of the handle: kept in a ring so it stays valid until the host runs it.
    static uint64_t ring[8][2];
    static int at = 0;
    if (!v.ok()) return;
    uint64_t *h = ring[at++ & 7];
    h[0] = v.a;
    h[1] = v.b;
    fire("DELETE_VEHICLE", {reinterpret_cast<uint64_t>(h)}, true);
}

// vimp multiplayer: when vimp.asi is loaded and joined, a spawned vehicle is handed to it (vimp_network_entity) so
// the other players see it even parked; vimp deletes it for them when it is deleted here. Not loaded: nothing happens.
inline bool share_with_vimp(ent v) {
    using share_fn = int (*)(uint64_t, uint64_t, uint32_t);
    HMODULE m = GetModuleHandleW(L"vimp.asi");
    if (!m) m = GetModuleHandleW(L"vimp.dll");
    if (!m) return false;
    const auto f = reinterpret_cast<share_fn>(reinterpret_cast<void *>(GetProcAddress(m, "vimp_network_entity")));
    return f && f(v.a, v.b, 0) == 1; // kind 0: a vehicle
}

// Set by the vehicle state below (forget()), called when Replace Previous deletes a vehicle.
inline std::function<void(ent)> forget_hook = [](ent) {};

struct spawn_job {
    int step = 0;  // 0 idle, 1 loading the model, 2 creating, 3 waiting for the task, 4 asking the game for a set
    uint64_t model = 0;
    uint32_t style = 0;  // population set for request +0x08 (police cars: tn::vehicle_request)
    int32_t entry = -1;  // the set's entry for +0x3C
    uint64_t got_model = 0, got_entry = 0; // written by the set resolver while its call runs
    std::string label;
    std::vector<uint32_t> looks;
    uint64_t task = 0;
    DWORD deadline = 0, next = 0;
    bool busy = false;
    ent last;
    bool inside = true, replace = false;
    bool can_start() {
        if (!have()) return false;
        if (step) { note("still spawning the last one"); return false; }
        if (!exp_on()) { note("Spawning needs Experimental (Misc Settings)."); return false; }
        return true;
    }
    void start(uint64_t m, std::string lbl, std::vector<uint32_t> lk = {}) {
        if (!m || !can_start()) return;
        style = 0;
        entry = -1;
        load(m, std::move(lbl), std::move(lk));
    }
    void load(uint64_t m, std::string lbl, std::vector<uint32_t> lk) {
        model = m;
        label = std::move(lbl);
        looks = std::move(lk);
        fire("REQUEST_MODEL", {model, 0});
        step = 1;
        busy = false;
        deadline = GetTickCount() + 10000;
        next = 0;
        note("loading " + label + "...");
    }
    // A styled vehicle the game's way (a police car): the population set gives the model and entry (the resolver the
    // game's spawner uses, _0x132937CB80C520A3), then that model is made with the set at +0x08 and the entry at +0x3C.
    void start_set(uint32_t set, std::string lbl) {
        if (!set || !can_start()) return;
        label = std::move(lbl);
        step = 4;
        deadline = GetTickCount() + 12000;
        resolve(set);
    }
    // The police car of where the player is, as the game's scripts pick it (shared.ysc.cs:3123447): the player's
    // jurisdiction, its set for role 0x970DA494, then as start_set.
    void start_area_police() {
        if (!can_start()) return;
        label = "this area's police car";
        step = 4;
        busy = true;
        deadline = GetTickCount() + 12000;
        note("asking the game for this area's police car...");
        ask_n(&tn::ped_jurisdiction, {tn::g_me.ped[0], tn::g_me.ped[1]}, [this](bool ok, const uint64_t *r) {
            const uint32_t jur = static_cast<uint32_t>(r[0]);
            if (!ok || !jur) { busy = false; step = 0; note("The game gave no jurisdiction here."); return; }
            ask_n(&tn::jurisdiction_set, {jur, tn::role_police_vehicles}, [this, jur](bool ok2, const uint64_t *r2) {
                const uint32_t set = static_cast<uint32_t>(r2[0]);
                char b[96];
                sprintf_s(b, "police car (jurisdiction %08X, set %08X)", jur, set);
                label = b;
                if (!ok2 || !set) { busy = false; step = 0; note("This area has no police car set."); return; }
                resolve(set);
            }, true);
        }, true);
    }
    void resolve(uint32_t set) {
        busy = true;
        got_model = 0;
        got_entry = 0xFFFFFFFFull;
        note("asking the set for a model...");
        ask_n(&tn::pop_set_resolve, {set, reinterpret_cast<uint64_t>(&got_model), reinterpret_cast<uint64_t>(&got_entry)},
              [this, set](bool ok, const uint64_t *) {
                  busy = false;
                  if (!ok || !got_model || got_model == ~0ull) { step = 0; note(label + ": the set gave no model."); return; }
                  style = set;
                  entry = static_cast<int32_t>(static_cast<uint32_t>(got_entry));
                  load(got_model, label, {});
              }, true);
    }
    void tick() {
        if (!step || busy) return;
        const DWORD now = GetTickCount();
        if (now > deadline) { note(label + " was not made (timed out)"); step = 0; return; }
        if (now < next) return;
        next = now + 100;
        if (step == 1) {
            busy = true;
            ask("HAS_MODEL_LOADED", {model}, [this](bool ok, const uint64_t *r) {
                busy = false;
                if (!ok || !(r[0] & 1)) return;
                const float hd = tn::g_me.heading;
                const vec at = tn::ahead(inside ? 3.0f : 6.0f);
                std::vector<uint64_t> a = tn::vehicle_request(model, at, hd, style, entry);
                a.push_back(0);
                a.push_back(2810);
                step = 2;
                busy = true;
                ask_n(&tn::create_vehicle_async, a, [this](bool ok2, const uint64_t *r2) {
                    busy = false;
                    if (!ok2 || !r2[0]) { note(label + " could not be made"); step = 0; return; }
                    task = r2[0];
                    step = 3;
                }, true);
            });
        } else if (step == 3) {
            uint64_t h[2];
            if (!tn::read16(task + 0x28, h) || !(h[0] | h[1])) return;
            const ent v{h[0], h[1]};
            if (inside) fire("SET_PED_INTO_VEHICLE", {tn::g_me.ped[0], tn::g_me.ped[1], v.a, v.b, i64(-1)});
            if (replace && last.ok() && last != v) { const ent old = last; delete_vehicle(old); forget_hook(old); }
            last = v;
            fire("SET_MODEL_AS_NO_LONGER_NEEDED", {model});
            for (uint32_t lk : looks) queue_look(v, lk, true);
            note("Spawned " + label + (share_with_vimp(v) ? " (shared in multiplayer)." : "."));
            step = 0;
        }
    }
};
inline spawn_job g_spawn;

// ---------------------------------------------------------------- saved vehicles (garage file)

struct saved_vehicle { std::string name, cat; uint64_t model = 0; std::vector<uint32_t> looks; };
inline std::vector<std::string> g_gcats;
inline std::vector<saved_vehicle> g_garage;
inline bool g_garage_loaded = false;
constexpr const wchar_t *garage_file = L"VIMenu-garage.txt";

inline void load_garage() {
    g_garage_loaded = true;
    for (const auto &r : read_rows(garage_file)) {
        if (r.size() >= 2 && r[0] == "C") g_gcats.push_back(r[1]);
        if (r.size() >= 4 && r[0] == "V") {
            saved_vehicle s;
            s.cat = r[1];
            s.name = r[2];
            s.model = std::strtoull(r[3].c_str(), nullptr, 16);
            if (r.size() >= 5) {
                const char *p = r[4].c_str();
                while (*p) {
                    char *end = nullptr;
                    const unsigned long h = std::strtoul(p, &end, 16);
                    if (end == p) break;
                    if (h) s.looks.push_back(static_cast<uint32_t>(h));
                    p = *end == ',' ? end + 1 : end;
                }
            }
            if (s.model) g_garage.push_back(s);
        }
    }
}
inline void save_garage() {
    std::string out;
    char b[64];
    for (const auto &c : g_gcats) out += "C\t" + c + "\n";
    for (const auto &s : g_garage) {
        sprintf_s(b, "%016llX", static_cast<unsigned long long>(s.model));
        out += "V\t" + s.cat + "\t" + s.name + "\t" + b + "\t";
        for (size_t i = 0; i < s.looks.size(); ++i) {
            sprintf_s(b, "%s%08X", i ? "," : "", s.looks[i]);
            out += b;
        }
        out += "\n";
    }
    write_text(garage_file, out);
}
inline bool garage_name_taken(const std::string &n, int except = -1) {
    for (int i = 0; i < static_cast<int>(g_garage.size()); ++i)
        if (i != except && lower(g_garage[static_cast<size_t>(i)].name) == lower(n)) return true;
    return false;
}

// The current vehicle's model, kept up to date while in a vehicle.
inline tn::poller g_model_p;
inline uint64_t g_car_model = 0;

inline int g_gcat = -1;  // the category open in Saved Vehicles (-1 Uncategorised)
inline int g_gveh = -1;  // the saved vehicle open
inline int g_gmove = 0;

inline void save_current_vehicle(const std::string &name_in, int replace_index = -1) {
    const ent c = car();
    if (!c.ok()) { note("You have to be in a vehicle to save it."); return; }
    const std::string name = clean(name_in);
    if (name.empty()) return;
    if (garage_name_taken(name, replace_index)) { note("You already have a saved vehicle called " + name + "."); return; }
    const std::string cat = g_gcat >= 0 && g_gcat < static_cast<int>(g_gcats.size()) ? g_gcats[static_cast<size_t>(g_gcat)] : std::string();
    ask("GET_ENTITY_MODEL", {c.a, c.b}, [c, name, cat, replace_index](bool ok, const uint64_t *r) {
        if (!ok || !r[0]) { note("Could not save that vehicle."); return; }
        saved_vehicle s;
        s.name = name;
        s.model = r[0];
        s.looks = applied(c);
        if (replace_index >= 0 && replace_index < static_cast<int>(g_garage.size())) {
            s.cat = g_garage[static_cast<size_t>(replace_index)].cat;
            g_garage[static_cast<size_t>(replace_index)] = s;
            note(name + " now matches the vehicle you are driving.");
        } else {
            s.cat = cat;
            g_garage.push_back(s);
            note("Saved as " + name + ".");
        }
        save_garage();
    });
}

// ---------------------------------------------------------------- teleport categories (file) and the map's places

struct user_pos { std::string name; vec at; float heading = 0; };
struct user_cat { std::string name; std::vector<user_pos> pos; };
inline std::vector<user_cat> g_tcats;
inline bool g_tp_loaded = false;
inline int g_tp_key_mode = 0, g_tp_key = 1;
constexpr const wchar_t *teleports_file = L"VIMenu-teleports.txt";
inline constexpr const char *tp_key_names[] = {"F6", "F7", "F8", "F9", "F11", "Numpad *"};
inline constexpr int tp_key_vks[] = {VK_F6, VK_F7, VK_F8, VK_F9, VK_F11, VK_MULTIPLY};

inline user_cat &tcat_named(const std::string &n) {
    for (auto &c : g_tcats)
        if (c.name == n) return c;
    g_tcats.push_back({n, {}});
    return g_tcats.back();
}
inline void load_teleports() {
    g_tp_loaded = true;
    for (const auto &r : read_rows(teleports_file)) {
        if (r.size() >= 2 && r[0] == "C") tcat_named(r[1]);
        if (r.size() >= 6 && r[0] == "P") {
            user_pos p;
            p.name = r[2];
            p.at = {static_cast<float>(std::atof(r[3].c_str())), static_cast<float>(std::atof(r[4].c_str())),
                    static_cast<float>(std::atof(r[5].c_str()))};
            if (r.size() >= 7) p.heading = static_cast<float>(std::atof(r[6].c_str()));
            tcat_named(r[1]).pos.push_back(p);
        }
        if (r.size() >= 3 && r[0] == "K") {
            g_tp_key_mode = std::atoi(r[1].c_str()) % 3;
            g_tp_key = std::atoi(r[2].c_str()) % 6;
        }
    }
}
inline void save_teleports() {
    std::string out;
    char b[160];
    for (const auto &c : g_tcats) {
        out += "C\t" + c.name + "\n";
        for (const auto &p : c.pos) {
            sprintf_s(b, "\t%.2f\t%.2f\t%.2f\t%.1f\n", p.at.x, p.at.y, p.at.z, p.heading);
            out += "P\t" + c.name + "\t" + p.name + b;
        }
    }
    sprintf_s(b, "K\t%d\t%d\n", g_tp_key_mode, g_tp_key);
    out += b;
    write_text(teleports_file, out);
}

inline int place_count() { return VI_HAVE_VEHICLE_DATA ? static_cast<int>(sizeof(data::places) / sizeof(data::places[0])) : 0; }
inline int place_cat_count() { return VI_HAVE_VEHICLE_DATA ? static_cast<int>(sizeof(data::place_categories) / sizeof(data::place_categories[0])) : 0; }

inline int g_tcat = 0;        // the category open
inline bool g_tcat_user = true;
inline int g_tdel = 0;        // the user category whose positions are being deleted
inline typer g_search;

// ---------------------------------------------------------------- nearest person, last vehicle

inline uint64_t g_closest_out[2] = {0, 0};
inline void teleport_to_nearest_person() {
    if (!have()) return;
    g_closest_out[0] = g_closest_out[1] = 0;
    // GET_CLOSEST_PED(pos, radius, 0, 1, &ped, 0, 1, 1, 0): the scripts' own literal shape.
    std::vector<uint64_t> a = with_vec({}, tn::g_me.pos);
    for (uint64_t t : {f32(100.0f), 0ull, 1ull, reinterpret_cast<uint64_t>(g_closest_out), 0ull, 1ull, 1ull, 0ull}) a.push_back(t);
    ask("GET_CLOSEST_PED", a, [](bool ok, const uint64_t *r) {
        const ent p{g_closest_out[0], g_closest_out[1]};
        if (!ok || !(r[0] & 1) || !p.ok() || p == me()) { note("nobody within 100 m"); return; }
        ask("GET_ENTITY_COORDS", {p.a, p.b, 0}, [](bool ok2, const uint64_t *r2) {
            if (!ok2) return;
            vec at = tn::unpack(r2);
            at.x += 1.5f;
            g_tp.go(at, true);
        });
    });
}
inline void into_last_vehicle() {
    if (!have()) return;
    ask("GET_PLAYERS_LAST_VEHICLE", {}, [](bool ok, const uint64_t *r) {
        if (!ok || !(r[0] | r[1])) { note("no last vehicle"); return; }
        fire("SET_PED_INTO_VEHICLE", {tn::g_me.ped[0], tn::g_me.ped[1], r[0], r[1], i64(-1)});
    });
}

// ---------------------------------------------------------------- vehicle options state

struct options {
    // Vehicle Options
    int dirt = 0;
    bool keep_clean = false;
    bool god = false, god_inv = true, god_engine = true, god_visual = true, god_wheels = true, god_tyres = true, god_repair = false;
    bool engine_always = false, power_on = false;
    int power = 0;
    bool fuel_inf = false;
    int limit_kmh = 120, top_pct = 0;
    bool frozen = false, invisible = false, alarm = false, engine_running = true;
    int engine_health = 10, tyre = 0;
    bool tyre_burst[7] = {};
    bool delete_doors = true;
    int remove_door = 0;
    // Extras (gta6-menu-base / VIMenu)
    float boost = 40.0f, jump = 8.0f, nitro_max = 90.0f, fly_speed = 30.0f, grip = 0.5f;
    bool nitro = false, flying = false, drift = false, auto_flip = false, no_cap = false;
    int nitro_key = 0;
    float drive_speed = 25.0f;
    // Submenus
    int primary = 0, secondary = 0, premix = 0, styling = 0, ambient = 0, tint = 0, neon = 0;
    bool rainbow = false, rainbow_neon = false;
    float rainbow_secs = 3.0f;
    int tint_r = 216, tint_g = 136, tint_b = 191;
    bool neon_on = false, fullbeam = false, interior = false;
    bool neon_tube[4] = {true, true, true, true};
    int lights = 0;
    bool bp_tyres = false, drift_tyres = false;
    bool extra_off[15] = {};
    bool door_open[2][8] = {};
    int window_down[2][4] = {};
};
inline options o;
inline constexpr const char *nitro_key_names[] = {"Left Shift", "Left Alt", "X", "Caps Lock", "E"};
inline constexpr int nitro_key_vks[] = {VK_LSHIFT, VK_LMENU, 'X', VK_CAPITAL, 'E'};
inline constexpr int power_values[] = {2, 4, 8, 16, 32, 64, 128, 256, 512, 1000};
inline constexpr const char *door_names[] = {"Front Left Door", "Front Right Door", "Rear Left Door", "Rear Right Door", "Hood", "Trunk", "Extra Door 1", "Extra Door 2"};
inline constexpr const char *window_names[] = {"Front Left Window", "Front Right Window", "Rear Left Window", "Rear Right Window"};

// A setting held on the vehicle you are in: applied every `every` ms, taken back off that vehicle when the setting
// goes off or you leave it.
struct sticky {
    ent on;
    DWORD next = 0;
    template <class A, class R> void step(bool want, ent cur, DWORD every, A apply, R restore) {
        if (on.ok() && (!want || on != cur)) { restore(on); on = {}; next = 0; }
        if (want && cur.ok() && GetTickCount() >= next) { apply(cur); on = cur; next = GetTickCount() + every; }
    }
};
inline sticky s_god, s_clean, s_engine, s_power, s_fuel, s_freeze, s_invis, s_drift, s_nocap, s_fly, s_beam, s_interior;

// A vehicle that is gone: nothing may be called on it any more.
inline ent g_pv;
inline void forget(ent v) {
    if (!v.ok()) return;
    for (sticky *s : {&s_god, &s_clean, &s_engine, &s_power, &s_fuel, &s_freeze, &s_invis, &s_drift, &s_nocap, &s_fly, &s_beam, &s_interior})
        if (s->on == v) { s->on = {}; s->next = 0; }
    if (g_pv == v) g_pv = {};
    if (g_spawn.last == v) g_spawn.last = {};
    for (size_t i = 0; i < g_look_q.size();) {
        if (g_look_q[i].v == v) g_look_q.erase(g_look_q.begin() + static_cast<std::ptrdiff_t>(i)); else ++i;
    }
    g_applied.erase({v.a, v.b});
}

inline bool reg_forget = [] { forget_hook = [](ent v) { forget(v); }; return true; }();

inline void god_apply(ent c) {
    if (o.god_inv) {
        fire("SET_ENTITY_INVINCIBLE", {c.a, c.b, 1});
        fire("SET_VEHICLE_CAN_BREAK", {c.a, c.b, 0});
        fire("SET_DISABLE_VEHICLE_PETROL_TANK_FIRES", {c.a, c.b, 1});
        fire("SET_DISABLE_VEHICLE_ENGINE_FIRES", {c.a, c.b, 1});
        fire("SET_VEHICLE_EXPLODES_ON_HIGH_EXPLOSION_DAMAGE", {c.a, c.b, 0});
    }
    if (o.god_engine) {
        fire("SET_VEHICLE_ENGINE_CAN_DEGRADE", {c.a, c.b, 0});
        fire("SET_VEHICLE_ENGINE_HEALTH", {c.a, c.b, f32(1.0f)});
    }
    if (o.god_visual) fire("SET_VEHICLE_CAN_BE_VISIBLY_DAMAGED", {c.a, c.b, 0});
    if (o.god_wheels) {
        fire("SET_VEHICLE_WHEELS_CAN_BREAK", {c.a, c.b, 0});
        fire("SET_VEHICLE_HAS_STRONG_AXLES", {c.a, c.b, 1});
    }
    if (o.god_tyres) fire("SET_VEHICLE_TYRES_CAN_BURST", {c.a, c.b, 0});
    if (o.god_repair) fire("SET_VEHICLE_FIXED", {c.a, c.b});
}
inline void god_restore(ent c) {
    fire("SET_ENTITY_INVINCIBLE", {c.a, c.b, 0});
    fire("SET_VEHICLE_CAN_BREAK", {c.a, c.b, 1});
    fire("SET_DISABLE_VEHICLE_PETROL_TANK_FIRES", {c.a, c.b, 0});
    fire("SET_DISABLE_VEHICLE_ENGINE_FIRES", {c.a, c.b, 0});
    fire("SET_VEHICLE_EXPLODES_ON_HIGH_EXPLOSION_DAMAGE", {c.a, c.b, 1});
    fire("SET_VEHICLE_ENGINE_CAN_DEGRADE", {c.a, c.b, 1});
    fire("SET_VEHICLE_CAN_BE_VISIBLY_DAMAGED", {c.a, c.b, 1});
    fire("SET_VEHICLE_WHEELS_CAN_BREAK", {c.a, c.b, 1});
    fire("SET_VEHICLE_HAS_STRONG_AXLES", {c.a, c.b, 0});
    fire("SET_VEHICLE_TYRES_CAN_BURST", {c.a, c.b, 1});
}

inline void repair(ent c) { if (c.ok()) fire("SET_VEHICLE_FIXED", {c.a, c.b}); }
inline void wash(ent c) {
    if (!c.ok()) return;
    fire("SET_VEHICLE_DIRT_LEVEL", {c.a, c.b, f32(0.0f)});
    fire("_SET_VEHICLE_MUD_LEVEL", {c.a, c.b, f32(0.0f)});
}

// Flip: back on its wheels at its own heading (SET_ENTITY_ROTATION order 2, then on the ground as the scripts do).
inline void flip(ent c) {
    if (!c.ok()) return;
    ask("GET_ENTITY_HEADING", {c.a, c.b}, [c](bool ok, const uint64_t *r) {
        const float h = ok ? tn::as_f32(r[0]) : tn::g_me.heading;
        std::vector<uint64_t> a = with_vec({c.a, c.b}, {0.0f, 0.0f, h});
        a.push_back(2);
        a.push_back(0);
        fire("SET_ENTITY_ROTATION", a);
        fire("SET_VEHICLE_ON_GROUND_PROPERLY", {c.a, c.b, 1, 0, 0});
    });
}

inline void set_velocity(ent c, vec v) { fire("SET_ENTITY_VELOCITY", with_vec({c.a, c.b}, v)); }
inline void jump(ent c) {
    if (!c.ok()) return;
    ask("GET_ENTITY_VELOCITY", {c.a, c.b, i64(-1)}, [c](bool ok, const uint64_t *r) {
        vec v = ok ? tn::unpack(r) : vec{};
        v.z += o.jump;
        set_velocity(c, v);
    });
}

// Cycle Seat: the next free seat, back round to the driver's seat after the last one.
struct seat_cycler {
    int seat = -1, cand = -1, tries = 0, seats = 0;
    bool busy = false;
    ent v;
    void start() {
        const ent c = car();
        if (!c.ok()) { note("You have to be in a vehicle to change seats."); return; }
        if (busy) return;
        v = c;
        busy = true;
        ask("GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS", {c.a, c.b}, [this](bool ok, const uint64_t *r) {
            seats = ok ? static_cast<int>(static_cast<int32_t>(r[0])) : 0;
            cand = seat;
            tries = 0;
            next();
        });
    }
    void next() {
        cand = cand + 1 >= seats ? -1 : cand + 1;
        if (++tries > seats + 1) { busy = false; note("There is no free seat to move to."); return; }
        ask("IS_VEHICLE_SEAT_FREE", {v.a, v.b, i64(cand)}, [this](bool ok, const uint64_t *r) {
            if (ok && (r[0] & 1)) {
                fire("SET_PED_INTO_VEHICLE", {tn::g_me.ped[0], tn::g_me.ped[1], v.a, v.b, i64(cand)});
                seat = cand;
                busy = false;
                return;
            }
            next();
        });
    }
};
inline seat_cycler g_seat;

// Auto-drive to the waypoint (TASK_VEHICLE_DRIVE_TO_COORD: ped, vehicle, position, speed, 0, model, driving flags,
// stop range, straight-line distance, as the scripts call it; values partly guessed: Experimental).
inline void auto_drive() {
    const ent c = car();
    if (!c.ok()) { note("You need to be in a vehicle to do that."); return; }
    ask("IS_WAYPOINT_ACTIVE", {}, [c](bool ok, const uint64_t *r) {
        if (!ok || !(r[0] & 1)) { note("No waypoint currently set."); return; }
        ask("_GET_WAYPOINT_COORDS", {}, [c](bool ok2, const uint64_t *r2) {
            if (!ok2) return;
            const vec w = tn::unpack(r2);
            std::vector<uint64_t> a = {tn::g_me.ped[0], tn::g_me.ped[1], c.a, c.b};
            tn::pack(a, w);
            for (uint64_t t : {f32(o.drive_speed), 0ull, g_car_model, 0x104083ull, f32(5.0f), f32(10.0f)}) a.push_back(t);
            if (fire("TASK_VEHICLE_DRIVE_TO_COORD", a, true)) note("Driving to your waypoint.");
        }, true);
    }, true);
}

// ---------------------------------------------------------------- personal vehicle

inline uint64_t g_pv_model = 0;
inline bool g_pv_locked = false, g_pv_engine = true;
inline int g_pv_lights = 0;
inline ent door_target(int t) { return t ? g_pv : car(); }

// ---------------------------------------------------------------- per frame

inline DWORD g_rainbow_next = 0, g_flip_next = 0, g_nitro_next = 0, g_fly_next = 0;
inline int g_rainbow_i = 0, g_rainbow_n = 0;
inline float g_nitro_speed = 0.0f;
inline bool g_flip_busy = false, g_key_was = false;
inline ent g_prev_car;
inline tn::poller g_cam;
inline vec g_cam_rot;

inline void tick() {
    if (!g_garage_loaded) load_garage();
    if (!g_tp_loaded) load_teleports();
    asks_tick();
    g_tp.tick();
    g_spawn.tick();
    looks_tick();
    const ent c = car();
    const DWORD now = GetTickCount();
    if (c != g_prev_car) {
        g_prev_car = c;
        g_seat.seat = -1;
        g_car_model = 0;
        g_model_p.next = 0;
    }
    if (g_model_p.step(nat_of("GET_ENTITY_MODEL"), {c.a, c.b}, 1000, c.ok())) g_car_model = g_model_p.r[0];

    s_god.step(o.god, c, 1000, god_apply, god_restore);
    s_clean.step(o.keep_clean, c, 2000, [](ent v) { wash(v); }, [](ent) {});
    s_engine.step(o.engine_always, c, 3000, [](ent v) { fire("SET_VEHICLE_KEEP_ENGINE_ON_WHEN_ABANDONED", {v.a, v.b, 1}); },
                  [](ent v) { fire("SET_VEHICLE_KEEP_ENGINE_ON_WHEN_ABANDONED", {v.a, v.b, 0}); });
    s_power.step(o.power_on && exp_on(), c, 1000,
                 [](ent v) { fire("SET_VEHICLE_CHEAT_POWER_INCREASE", {v.a, v.b, f32(static_cast<float>(power_values[o.power]))}); },
                 [](ent v) { fire("SET_VEHICLE_CHEAT_POWER_INCREASE", {v.a, v.b, f32(1.0f)}, true); });
    s_fuel.step(o.fuel_inf && exp_on(), c, 2000, [](ent v) { fire("_SET_VEHICLE_FUEL_LEVEL", {v.a, v.b, f32(1.0f)}); }, [](ent) {});
    s_freeze.step(o.frozen, c, 2000, [](ent v) { fire("FREEZE_ENTITY_POSITION", {v.a, v.b, 1}); },
                  [](ent v) { fire("FREEZE_ENTITY_POSITION", {v.a, v.b, 0}); o.frozen = false; });
    s_invis.step(o.invisible, c, 2000, [](ent v) { fire("SET_ENTITY_VISIBLE", {v.a, v.b, 0}); },
                 [](ent v) {
                     fire("SET_ENTITY_VISIBLE", {v.a, v.b, 1});
                     fire("SET_ENTITY_VISIBLE", {tn::g_me.ped[0], tn::g_me.ped[1], 1});
                     o.invisible = false;
                 });
    s_drift.step((o.drift || o.drift_tyres) && exp_on(), c, 1000,
                 [](ent v) { fire("SET_VEHICLE_FRICTION_OVERRIDE", {v.a, v.b, f32(o.grip)}); },
                 [](ent v) { fire("SET_VEHICLE_FRICTION_OVERRIDE", {v.a, v.b, f32(1.0f)}, true); });
    s_nocap.step(o.no_cap && exp_on(), c, 2000, [](ent v) { fire("SET_ENTITY_MAX_SPEED", {v.a, v.b, f32(1000.0f)}); },
                 [](ent v) { fire("SET_ENTITY_MAX_SPEED", {v.a, v.b, f32(500.01f)}, true); });
    s_beam.step(o.fullbeam && exp_on(), c, 3000, [](ent v) { fire("SET_VEHICLE_FULLBEAM", {v.a, v.b, 1}); },
                [](ent v) { fire("SET_VEHICLE_FULLBEAM", {v.a, v.b, 0}, true); });
    s_interior.step(o.interior && exp_on(), c, 3000, [](ent v) { fire("SET_VEHICLE_INTERIORLIGHT", {v.a, v.b, 1}); },
                    [](ent v) { fire("SET_VEHICLE_INTERIORLIGHT", {v.a, v.b, 0}, true); });
    // Flying car: no gravity; W/S along the camera, Space up, Ctrl down, Shift faster; it hovers with no key held.
    s_fly.step(o.flying, c, 3000, [](ent v) { fire("SET_ENTITY_HAS_GRAVITY", {v.a, v.b, 0}); },
               [](ent v) { fire("SET_ENTITY_HAS_GRAVITY", {v.a, v.b, 1}); });
    if (o.flying && c.ok()) {
        if (g_cam.step(nat_of("GET_GAMEPLAY_CAM_ROT"), {2}, 50)) g_cam_rot = tn::unpack(g_cam.r);
        if (now >= g_fly_next) {
            g_fly_next = now + 50;
            const bool keys = play_keys();
            const float sp = o.fly_speed * (keys && key_down(VK_SHIFT) ? 2.5f : 1.0f);
            const float yaw = g_cam_rot.z * 3.14159265f / 180.0f, pitch = g_cam_rot.x * 3.14159265f / 180.0f;
            const float f = keys ? static_cast<float>(key_down('W')) - static_cast<float>(key_down('S')) : 0.0f;
            const float u = keys ? static_cast<float>(key_down(VK_SPACE)) - static_cast<float>(key_down(VK_LCONTROL)) : 0.0f;
            const vec vel = {-std::sin(yaw) * std::cos(pitch) * f * sp, std::cos(yaw) * std::cos(pitch) * f * sp,
                             std::sin(pitch) * f * sp + u * sp * 0.6f};
            set_velocity(c, vel);
            std::vector<uint64_t> a = with_vec({c.a, c.b}, {0.0f, 0.0f, g_cam_rot.z});
            a.push_back(2);
            a.push_back(0);
            fire("SET_ENTITY_ROTATION", a);
        }
    }
    // Nitro: the chosen key held pushes the speed up to the nitro top speed.
    if (o.nitro && c.ok() && play_keys() && key_down(nitro_key_vks[o.nitro_key])) {
        if (now >= g_nitro_next) {
            g_nitro_next = now + 100;
            g_nitro_speed = std::min(o.nitro_max, std::max(g_nitro_speed, tn::g_me.speed) + 2.5f);
            fire("SET_VEHICLE_FORWARD_SPEED", {c.a, c.b, f32(g_nitro_speed), 0});
        }
    } else {
        g_nitro_speed = 0.0f;
    }
    // Auto flip: upside down for a moment, put back on its wheels.
    if (o.auto_flip && c.ok() && !g_flip_busy && now >= g_flip_next) {
        g_flip_next = now + 700;
        g_flip_busy = true;
        ask("IS_ENTITY_UPSIDEDOWN", {c.a, c.b}, [c](bool ok, const uint64_t *r) {
            g_flip_busy = false;
            if (ok && (r[0] & 1)) flip(c);
        });
    }
    // Rainbow paint / neon: the next colour every few seconds.
    if ((o.rainbow || o.rainbow_neon) && c.ok() && now >= g_rainbow_next && g_look_q.empty()) {
        g_rainbow_next = now + static_cast<DWORD>(std::max(2.6f, o.rainbow_secs) * 1000.0f);
        const std::vector<int> paints = recipes_in("Primary Paint"), neons = recipes_in("Neon");
        ++g_rainbow_i;
        if (o.rainbow && !paints.empty()) queue_look(c, recipe_hashes()[static_cast<size_t>(paints[static_cast<size_t>(g_rainbow_i) % paints.size()])], true);
        if (o.rainbow_neon && !neons.empty()) queue_look(c, recipe_hashes()[static_cast<size_t>(neons[static_cast<size_t>(g_rainbow_i) % neons.size()])], true);
    }
    // Teleport Key.
    if (g_tp_key_mode) {
        const bool d = play_keys() && key_down(tp_key_vks[g_tp_key]);
        if (d && !g_key_was) {
            if (g_tp_key_mode == 1) teleport_to_waypoint();
            else if (g_have_coords) g_tp.go(g_last_coords, g_last_coords.z != 0.0f);
            else note("Type coords in Teleport To Coords first.");
        }
        g_key_was = d;
    }
}

// ---------------------------------------------------------------- pages: Vehicle Related Options

// Always one row: the vehicle you are in, or "Not In A Vehicle".
inline void need_car_item(std::vector<item> &v) {
    if (!in_car()) v.push_back(vm::button("Not In A Vehicle", "Get into the driver's seat of a vehicle and open this menu again.", {}, false));
    else v.push_back(vm::button("Vehicle: " + (g_car_model ? model_label(g_car_model) : std::string("...")), "", {}, false));
}
inline void nothing_here(std::vector<item> &v) {
    v.push_back(vm::button("Nothing To Change Here", "This vehicle does not offer any of these options. (No native for it on this build yet.)", {}, false));
}

inline void page_vro(std::vector<item> &v, bool p, bool x) {
    (void)p; (void)x;
    v.push_back(vm::sub("Vehicle Options", "Options for your current vehicle.", P_VOPT));
    v.push_back(vm::sub("Vehicle Spawner", "Spawn a vehicle.", P_SPAWNER));
    v.push_back(vm::sub("Saved Vehicles", "Save the vehicle you are driving, and bring your saved ones back.", P_SAVED));
    v.push_back(vm::sub("Personal Vehicle", "Mark a vehicle you spawned as your own, and look after it wherever it has got to.", P_PV));
}

inline void page_vopt(std::vector<item> &v, bool p, bool x) {
    (void)p;
    const bool c = in_car();
    status_item(v);
    need_car_item(v);
    v.push_back(vm::button(confirm_label("delveh", "Delete Vehicle"),
                           std::string("Deletes the vehicle you are driving.") + vm::exp_note, [] {
        if (!confirmed("delveh")) return;
        const ent cc = car();
        forget(cc);
        delete_vehicle(cc);
        note("Vehicle deleted.");
    }, c && x));
    v.push_back(vm::button("Repair Vehicle", "Repairs all visual and mechanical damage on the vehicle you're driving.",
                           [] { repair(car()); note("Vehicle repaired."); }, c));
    v.push_back(vm::button("Wash Vehicle", "Cleans the dirt and the scrape marks off the vehicle you're driving.",
                           [] { wash(car()); note("Vehicle washed."); }, c));
    v.push_back(vm::button("Cycle Seat", "Moves you to the next free seat, and back round to the driver's seat after the last one. "
                           "Seats somebody else is in are skipped.", [] { g_seat.start(); }, c));
    v.push_back(vm::sub("Modifications", "The game's styling packs and window tint for this vehicle.", P_MODS));
    v.push_back(vm::sub("Colours", "Paint this vehicle with the game's paint recipes.", P_COLOURS));
    v.push_back(vm::sub("Neon Lights", "Neon colour, the neons on or off, and each tube on its own.", P_NEON));
    v.push_back(vm::sub("Licence Plate", "Set the plate's text, or a random plate (Experimental).", P_PLATE));
    v.push_back(vm::sub("Headlights", "Lights mode, full beam, interior light.", P_LIGHTS));
    v.push_back(vm::sub("Wheels & Tyres", "Bulletproof tyres and drift tyres.", P_WHEELS));
    v.push_back(vm::sub("Doors", "Open, close and remove this vehicle's doors.", P_DOORS));
    v.push_back(vm::sub("Windows", "Roll the windows up and down, or smash them.", P_WINDOWS));
    std::vector<std::string> dirt = {"Spotless"};
    for (int i = 1; i <= 15; ++i) dirt.push_back("Level " + std::to_string(i));
    item d = vm::list("Dirt Level", "How dirty the vehicle looks, from spotless on the left to filthy on the right.", &o.dirt, dirt, [] {
        const ent cc = car();
        if (cc.ok()) fire("SET_VEHICLE_DIRT_LEVEL", {cc.a, cc.b, f32(static_cast<float>(o.dirt) / 15.0f)});
    });
    d.enabled = c;
    v.push_back(d);
    v.push_back(vm::check("Keep Vehicle Clean", "Washes dust and dirt off again as soon as it appears.", &o.keep_clean));
    v.push_back(vm::check("Vehicle God Mode", "Stops your vehicle taking damage. Which kinds of damage it stops is up to the options below.", &o.god));
    v.push_back(vm::sub("God Mode Options", "Choose which kinds of damage god mode turns off.", P_GOD));
    v.push_back(vm::sub("Engine", "Start and stop the engine, keep it running after you get out, turn the power up, fuel.", P_ENGINE));
    v.push_back(vm::sub("Handling", "Cap your speed, freeze the vehicle, flip it back onto its wheels, hide it, set the alarm off; "
                        "boost, jump, nitro, flying car, drift, auto-drive.", P_HANDLING));
    v.push_back(vm::sub("Damage", "Wreck the engine, nurse it back, and burst or fix the tyres.", P_DAMAGE));
    v.push_back(vm::check("Delete Removed Doors", "When on, a door you rip off with Remove Door vanishes instead of being left lying in the road.",
                          &o.delete_doors));
    // The pages that could never do anything (Liveries, Extras, and the rims row of Wheels & Tyres), as one line at the
    // end; their pages stay registered (not_in_game) but are not linked.
    v.push_back(vm::button("Not In VI: Liveries, Extras, Rims", "GTA VI has no way for scripts to change a vehicle's "
                           "livery, extras, plate style, rims, wheel type or tyre smoke. The game's looks are recipes: see "
                           "Colours, Modifications and Neon Lights. The plate's text: see Licence Plate.", {}, false));
}

// A god mode part switched off while god mode is on: take everything back off, the rest is put on again at once.
inline void god_option_changed() {
    if (s_god.on.ok()) god_restore(s_god.on);
    s_god.next = 0;
}
inline void page_god(std::vector<item> &v, bool p, bool x) {
    (void)p; (void)x;
    v.push_back(vm::check("Invincible", "Bullets, fire, explosions and collisions stop hurting the vehicle.", &o.god_inv, god_option_changed));
    v.push_back(vm::check("Protect Engine", "The engine stops wearing out, and any damage it has already taken is undone.", &o.god_engine, god_option_changed));
    v.push_back(vm::check("Prevent Visual Damage", "Keeps scratches and other damage marks off the paint.", &o.god_visual, god_option_changed));
    v.push_back(vm::check("Strong Wheels", "Wheels stop bending out of shape and ruining the handling.", &o.god_wheels, god_option_changed));
    v.push_back(vm::check("Bulletproof Tyres", "Tyres stop bursting when they are shot or scraped, on every vehicle you drive.", &o.god_tyres, god_option_changed));
    v.push_back(vm::check("Auto Repair", "Repairs the vehicle every second. Best left off, it fixes the car out from under you.", &o.god_repair, god_option_changed));
}

inline void page_engine(std::vector<item> &v, bool p, bool x) {
    (void)p;
    const bool c = in_car();
    status_item(v);
    v.push_back(vm::check("Engine Always On", "Leaves the engine running when you get out, instead of the game switching it off behind you.",
                          &o.engine_always));
    v.push_back(vm::button("Toggle Engine On/Off", "Starts the engine if it is off, stops it if it is running.", [] {
        const ent cc = car();
        if (!cc.ok()) return;
        auto set = [cc](bool on) {
            fire("SET_VEHICLE_ENGINE_ON", {cc.a, cc.b, b64(on), 1, 0});
            o.engine_running = on;
            note(on ? "Engine started." : "Engine stopped.");
        };
        if (usable("GET_IS_VEHICLE_ENGINE_RUNNING"))
            ask("GET_IS_VEHICLE_ENGINE_RUNNING", {cc.a, cc.b}, [set](bool ok, const uint64_t *r) { set(ok ? !(r[0] & 1) : !o.engine_running); });
        else
            set(!o.engine_running);
    }, c));
    v.push_back(vm::check("Enable Power Multiplier", std::string("Switches on the power multiplier picked below.") + vm::exp_note, &o.power_on, {}, x));
    std::vector<std::string> pw;
    for (int n : power_values) pw.push_back("x" + std::to_string(n));
    v.push_back(vm::list("Engine Power Multiplier", "How many times the normal engine power your vehicle gets.", &o.power, pw, [] { s_power.next = 0; }));
    v.push_back(vm::check("Infinite Fuel", std::string("Keeps the tank full.") + vm::exp_note, &o.fuel_inf, {}, x));
    v.push_back(vm::button("Refill Fuel", std::string("") + vm::exp_note, [] { const ent cc = car(); fire("_SET_VEHICLE_FUEL_LEVEL", {cc.a, cc.b, f32(1.0f)}); }, c && x));
    v.push_back(vm::button("Empty Fuel", std::string("") + vm::exp_note, [] { const ent cc = car(); fire("_SET_VEHICLE_FUEL_LEVEL", {cc.a, cc.b, f32(0.0f)}); }, c && x));
}

inline void page_handling(std::vector<item> &v, bool p, bool x) {
    (void)p;
    const bool c = in_car();
    status_item(v);
    v.push_back(vm::button("Speed Limiter: Set To Current Speed", std::string("Caps the vehicle at the speed you are doing right now.") + vm::exp_note, [] {
        const ent cc = car();
        if (tn::g_me.speed < 1.0f) { note("You are not moving. Get up to the speed you want to be capped at first, or use Custom Speed."); return; }
        fire("SET_ENTITY_MAX_SPEED", {cc.a, cc.b, f32(tn::g_me.speed)});
        note("Top speed is now " + std::to_string(static_cast<int>(tn::g_me.speed * 3.6f + 0.5f)) + " km/h.");
    }, c && x));
    v.push_back(vm::button("Speed Limiter: Reset", std::string("Takes the cap off again.") + vm::exp_note, [] {
        const ent cc = car();
        fire("SET_ENTITY_MAX_SPEED", {cc.a, cc.b, f32(500.01f)});
        note("Your top speed is no longer capped.");
    }, c && x));
    v.push_back(vm::islider("Custom Speed (km/h)", "The top speed Speed Limiter: Custom Speed sets.", &o.limit_kmh, 10, 500, 10));
    v.push_back(vm::button("Speed Limiter: Custom Speed", std::string("Caps the vehicle at the speed above.") + vm::exp_note, [] {
        const ent cc = car();
        fire("SET_ENTITY_MAX_SPEED", {cc.a, cc.b, f32(static_cast<float>(o.limit_kmh) / 3.6f)});
        note("Top speed is now " + std::to_string(o.limit_kmh) + " km/h.");
    }, c && x));
    v.push_back(vm::check("Freeze Vehicle", "Pins the vehicle exactly where it is. It thaws out on its own when you get out.", &o.frozen, {}, c));
    v.push_back(vm::button("Flip Vehicle", "Drops the vehicle back onto all four wheels, the right way up.",
                           [] { flip(car()); note("Vehicle set back on its wheels."); }, c));
    v.push_back(vm::check("Toggle Vehicle Visibility", "Makes the vehicle invisible. Visible again the moment you get out.", &o.invisible, [] {
        note(o.invisible ? "Vehicle is now invisible." : "Vehicle is visible again.");
    }, c));
    v.push_back(vm::button("Toggle Vehicle Alarm", std::string("Sets the alarm off, or shuts it up if it is already going.") + vm::exp_note, [] {
        const ent cc = car();
        o.alarm = !o.alarm;
        if (o.alarm) fire("START_VEHICLE_ALARM", {cc.a, cc.b});
        else fire("SET_VEHICLE_ALARM", {cc.a, cc.b, 0});
        note(o.alarm ? "Alarm going off." : "Alarm silenced.");
    }, c && x));
    // Extras from gta6-menu-base / VIMenu.
    v.push_back(vm::islider("Top Speed Modifier (%)", "MODIFY_VEHICLE_TOP_SPEED as the scripts use it: 0 is stock.", &o.top_pct, -50, 500, 10, [] {
        const ent cc = car();
        if (cc.ok()) fire("MODIFY_VEHICLE_TOP_SPEED", {cc.a, cc.b, f32(static_cast<float>(o.top_pct))});
    }));
    v.push_back(vm::check("No Speed Cap", std::string("Lifts the vehicle's maximum speed.") + vm::exp_note, &o.no_cap, {}, x));
    v.push_back(vm::fslider("Boost Speed (m/s)", "", &o.boost, 10, 150, 5));
    v.push_back(vm::button("Speed Boost", "Launches the vehicle forward at the speed above.", [] {
        const ent cc = car();
        fire("SET_VEHICLE_FORWARD_SPEED", {cc.a, cc.b, f32(o.boost), 0});
    }, c));
    v.push_back(vm::button("Instant Stop", "Stops the vehicle dead.", [] {
        const ent cc = car();
        fire("SET_VEHICLE_FORWARD_SPEED", {cc.a, cc.b, f32(0.0f), 0});
        set_velocity(cc, {});
    }, c));
    v.push_back(vm::fslider("Jump Strength (m/s)", "", &o.jump, 2, 30, 1));
    v.push_back(vm::button("Vehicle Jump", "Throws the vehicle up in the air.", [] { jump(car()); }, c));
    v.push_back(vm::check("Nitro", "Hold the key below (menu closed) to push the speed up to the nitro top speed.", &o.nitro));
    std::vector<std::string> nk(std::begin(nitro_key_names), std::end(nitro_key_names));
    v.push_back(vm::list("Nitro Key", "", &o.nitro_key, nk));
    v.push_back(vm::fslider("Nitro Top Speed (m/s)", "", &o.nitro_max, 30, 150, 5));
    v.push_back(vm::check("Flying Car", "No gravity: W/S fly along the camera, Space up, Left Ctrl down, Shift faster (menu closed); hovers otherwise.",
                          &o.flying));
    v.push_back(vm::fslider("Flying Speed (m/s)", "", &o.fly_speed, 5, 120, 5));
    v.push_back(vm::check("Auto Flip", "Puts the vehicle back on its wheels whenever it ends up on its roof.", &o.auto_flip));
    v.push_back(vm::check("Drift Mode", std::string("Lowers the tyre grip to the value below.") + vm::exp_note, &o.drift, {}, x));
    v.push_back(vm::fslider("Drift Grip", "1 is the normal grip.", &o.grip, 0.1f, 1.0f, 0.1f, [] { s_drift.next = 0; }));
    v.push_back(vm::fslider("Auto-Drive Speed (m/s)", "", &o.drive_speed, 5, 60, 5));
    v.push_back(vm::button("Auto-Drive To Waypoint", std::string("The game drives you to the waypoint.") + vm::exp_note, [] { auto_drive(); }, c && x));
    v.push_back(vm::button("Stop Auto-Drive", "Takes the wheel back.", [] {
        fire("CLEAR_PED_TASKS", {tn::g_me.ped[0], tn::g_me.ped[1], 1, 0});
    }, c));
}

inline void page_damage(std::vector<item> &v, bool p, bool x) {
    (void)p;
    const bool c = in_car();
    status_item(v);
    need_car_item(v);
    item eh = vm::islider("Engine Health", "Sets how healthy the engine is, from dead on the left to perfect on the right.", &o.engine_health, 0, 10, 1, [] {
        const ent cc = car();
        if (cc.ok()) fire("SET_VEHICLE_ENGINE_HEALTH", {cc.a, cc.b, f32(static_cast<float>(o.engine_health) / 10.0f)});
    });
    eh.enabled = c;
    v.push_back(eh);
    v.push_back(vm::button(confirm_label("engine", "Destroy Engine"), "Kills the engine outright. Repairing the vehicle brings it back.", [] {
        if (!confirmed("engine")) return;
        const ent cc = car();
        fire("SET_VEHICLE_ENGINE_HEALTH", {cc.a, cc.b, f32(0.0f)});
        o.engine_health = 0;
        note("Engine destroyed.");
    }, c));
    std::vector<std::string> ty = {"All Tyres"};
    for (int i = 1; i <= 6; ++i) ty.push_back("Tyre #" + std::to_string(i));
    v.push_back(vm::list("Fix / Destroy Tyres", "Pick a tyre, then Burst or Fix below.", &o.tyre, ty));
    auto tyres = [](bool burst) {
        const ent cc = car();
        const int from = o.tyre == 0 ? 0 : o.tyre - 1, to = o.tyre == 0 ? 5 : o.tyre - 1;
        for (int i = from; i <= to; ++i) {
            if (burst) fire("SET_VEHICLE_TYRE_BURST", {cc.a, cc.b, i64(i), 1, f32(1000.0f)});
            else fire("SET_VEHICLE_TYRE_FIXED", {cc.a, cc.b, i64(i)});
        }
        note(o.tyre == 0 ? (burst ? "All tyres burst." : "All tyres fixed.") : (burst ? "Tyre burst." : "Tyre fixed."));
    };
    v.push_back(vm::button("Burst Tyre", std::string("") + vm::exp_note, [tyres] { tyres(true); }, c && x));
    v.push_back(vm::button("Fix Tyre", std::string("") + vm::exp_note, [tyres] { tyres(false); }, c && x));
    v.push_back(vm::button(confirm_label("explode", "Explode Vehicle"), "Blows the vehicle up.", [] {
        if (!confirmed("explode")) return;
        const ent cc = car();
        fire("EXPLODE_VEHICLE", {cc.a, cc.b, 1, 0, 0, 0});
    }, c));
}

inline void page_mods(std::vector<item> &v, bool p, bool x) {
    (void)p; (void)x;
    status_item(v);
    need_car_item(v);
    recipe_list(v, "Mod Shop Styling", "A mod shop styling pack (fitted after a short wait).", "Mod Shop Styling", &o.styling);
    recipe_list(v, "Ambient Styling", "The styling packs the game puts on street vehicles.", "Ambient Styling", &o.ambient);
    recipe_list(v, "Window Tint", "How dark the windows are.", "Window Tint", &o.tint);
}

inline void page_colours(std::vector<item> &v, bool p, bool x) {
    (void)p;
    status_item(v);
    need_car_item(v);
    recipe_list(v, "Primary Colour", "The main body colour.", "Primary Paint", &o.primary);
    recipe_list(v, "Secondary Colour", "The second body colour.", "Secondary Paint", &o.secondary);
    recipe_list(v, "Premix Colour", "The game's ready-mixed paints.", "Premix Paint", &o.premix);
    v.push_back(vm::islider("Custom Colour Red", "0-255, for Apply Custom Colour.", &o.tint_r, 0, 255, 8));
    v.push_back(vm::islider("Custom Colour Green", "0-255, for Apply Custom Colour.", &o.tint_g, 0, 255, 8));
    v.push_back(vm::islider("Custom Colour Blue", "0-255, for Apply Custom Colour.", &o.tint_b, 0, 255, 8));
    v.push_back(vm::button("Apply Custom Colour", std::string("The game's one RGB colour setter for a vehicle (0xF572D40E6E37C972); which part it colours is not known.") + vm::exp_note, [] {
        const ent c = car();
        if (!c.ok()) return;
        const auto ch = [](int x) { return static_cast<uint64_t>(std::clamp(x, 0, 255)); };
        const bool sent = fire_n(&rgb_tint, {c.a, c.b, ch(o.tint_r), ch(o.tint_g), ch(o.tint_b)}, true);
        vlog("0xF572D40E6E37C972(vehicle, " + std::to_string(o.tint_r) + ", " + std::to_string(o.tint_g) + ", " + std::to_string(o.tint_b) + ")" +
             (sent ? "; no read-back native exists: look at the vehicle" : ": not sent (Experimental is off)"));
        note(sent ? "Custom colour sent: look at the vehicle." : "Turn Experimental on in Misc Settings first.");
    }, in_car() && exp_on()));
    if (recipe_count() > 0)
        v.push_back(vm::button("Which Looks Fit", "Asks the game which of this menu's looks (paint, neon, tint, styling) this vehicle's model offers, and what it has on now; the answer goes to the log.",
                               [] { start_look_scan(car()); }, in_car() && !g_scan.on));
    (void)x;
    v.push_back(vm::check("Rainbow Paint", "Cycles the primary colours.", &o.rainbow, [] {
        vlog(std::string("Rainbow Paint ") + (o.rainbow ? "on: a primary paint recipe added every few seconds" : "off"));
    }, in_car()));
    v.push_back(vm::fslider("Rainbow Speed (s)", "Seconds per colour (the game needs at least 2.6).", &o.rainbow_secs, 2.6f, 10.0f, 0.5f));
}

// Not in this game: no SET_VEHICLE_EXTRA on this build. 0xADABD80B915ED8C2 (called SET_VEHICLE_EXTRA here before) sorts
// among the A... vehicle natives, and the scripts pass it (vehicle, 0..11, 1) right after _CLEAR_VEHICLE_TASKS
// (0x01DEF83E0F656A0F.ysc.cs:14355-14366): no evidence it is about extras, so it is no longer called.
inline void not_in_game(std::vector<item> &v, const char *what) {
    v.push_back(vm::button("Not In This Game", std::string("GTA VI has no way for scripts to change ") + what + ". The game's looks are recipes: see Colours, Modifications and Neon Lights.", {}, false));
}
inline void page_extras(std::vector<item> &v, bool p, bool x) {
    (void)p; (void)x;
    not_in_game(v, "a vehicle's extras");
}

// Neon Lights: the colour is a recipe (the Neon group). The on/off is 0x2D3301DFFC5A2B99 (SUPPRESS_NEONS_ON_VEHICLE, an
// inferred name, low confidence: see neon_suppress): on = not suppressed (0) plus a neon colour recipe, off = suppressed
// (1) and this menu's neon recipe taken off. Fired once per change, never held.
inline void neon_changed() {
    const ent c = car();
    if (!c.ok()) return;
    fire_n(&neon_suppress, {c.a, c.b, o.neon_on ? 0ull : 1ull}, false);
    const std::vector<int> neons = recipes_in("Neon");
    std::string what = std::string("Neon Lights ") + (o.neon_on ? "on: SUPPRESS_NEONS_ON_VEHICLE(vehicle, 0)" : "off: SUPPRESS_NEONS_ON_VEHICLE(vehicle, 1)");
    if (o.neon_on && !neons.empty()) {
        bool have = false;
        for (uint32_t h : applied(c)) {
            const int ri = recipe_index(h);
            have |= ri >= 0 && std::strcmp(data::recipes[ri].group, "Neon") == 0;
        }
        if (!have) {
            const int pick = o.neon > 0 && o.neon <= static_cast<int>(neons.size()) ? neons[static_cast<size_t>(o.neon - 1)] : neons[0];
            queue_look(c, recipe_hashes()[static_cast<size_t>(pick)], true);
            what += ", then a neon colour recipe";
        }
    } else if (!o.neon_on) {
        for (uint32_t h : applied(c)) {
            const int ri = recipe_index(h);
            if (ri >= 0 && std::strcmp(data::recipes[ri].group, "Neon") == 0) queue_look(c, h, false);
        }
        o.rainbow_neon = false;
    }
    vlog(what + " (no read-back exists for it)");
}
inline void neon_tubes_changed() {
    const ent c = car();
    if (!c.ok()) return;
    fire_n(&neon_tubes, {c.a, c.b, b64(o.neon_tube[0]), b64(o.neon_tube[1]), b64(o.neon_tube[2]), b64(o.neon_tube[3])}, true);
    vlog(std::string("Neon tubes ") + (o.neon_tube[0] ? "1" : "-") + (o.neon_tube[1] ? "2" : "-") + (o.neon_tube[2] ? "3" : "-") +
         (o.neon_tube[3] ? "4" : "-") + ": 0x10BB3CFC3250A9D5(vehicle, 4 on/off) (no read-back exists for it)");
}
inline void page_neon(std::vector<item> &v, bool p, bool x) {
    (void)p; (void)x;
    status_item(v);
    need_car_item(v);
    v.push_back(vm::check("Neon Lights", "Neons on (with the colour below) or off. The on/off native's name is a guess from the game's code.",
                          &o.neon_on, neon_changed, in_car()));
    recipe_list(v, "Neon Colour", "What colour the neons glow.", "Neon", &o.neon);
    v.push_back(vm::check("Rainbow Neon", "Cycles the neon colours.", &o.rainbow_neon, [] {
        vlog(std::string("Rainbow Neon ") + (o.rainbow_neon ? "on: a neon recipe added every few seconds" : "off"));
    }, in_car()));
    // Each tube on its own (neon_tubes): all four sent on every change.
    static const char *const tube_names[4] = {"Neon Tube 1", "Neon Tube 2", "Neon Tube 3", "Neon Tube 4"};
    for (int i = 0; i < 4; ++i)
        v.push_back(vm::check(tube_names[i], std::string("Four on/off switches in the vehicle's light state, taken to be the neon tubes "
                              "(a guess from the game's code; which one is which side is not known). Each change sends all four, the "
                              "others as their rows show (on at first). Neon Lights must be on. Not yet tried in the game.") + vm::exp_note,
                              &o.neon_tube[i], neon_tubes_changed, in_car() && x));
}

// Licence Plate: the text from the clipboard (A-Z, 0-9 and spaces, at most 8), or a random plate as the game makes one,
// through vi_addr.hpp (vimenu.asi). The result and the plate's text before and after go to Status and the log.
inline std::string plate_clipboard() {
    std::string s;
    if (!OpenClipboard(nullptr)) return s;
    if (HANDLE h = GetClipboardData(CF_TEXT)) {
        if (const char *p = static_cast<const char *>(GlobalLock(h))) {
            s.assign(p, strnlen(p, 60));
            GlobalUnlock(h);
        }
    }
    CloseClipboard();
    while (!s.empty() && (s.back() == '\r' || s.back() == '\n' || s.back() == '\t' || s.back() == ' ')) s.pop_back();
    return s;
}
inline bool g_plate_busy = false;
inline void plate_request(uint32_t op, const std::string &text, const char *what) {
    const ent c = car();
    if (!c.ok()) { note("Not in a vehicle."); return; }
    if (!exp_on()) { note("Turn on Experimental Features first."); return; }
    const std::string label = what;
    const int slot = tn::g_ch.post(&addr_req, {op, c.a, c.b, 0}, text.empty() ? nullptr : text.c_str(), -1);
    if (slot < 0) { note(label + ": not sent (the channel is busy or missing)."); return; }
    g_plate_busy = true;
    g_asks.push_back({slot, [label](bool ok, const uint64_t *r) {
        g_plate_busy = false;
        if (!ok) { note(label + ": refused."); vlog(label + ": the request was refused"); return; }
        char was[addr::plate_chars + 1], now[addr::plate_chars + 1];
        addr::unpack(r[1], was);
        addr::unpack(r[2], now);
        const uint32_t res = static_cast<uint32_t>(r[0]);
        std::string s = label + ": ";
        if (res == addr::OK || res == addr::NOT_KEPT) s += std::string("\"") + was + "\" -> \"" + now + "\"";
        if (res != addr::OK) s += std::string(res == addr::NOT_KEPT ? " (" : "") + addr::text(res) + (res == addr::NOT_KEPT ? ")" : "");
        note(s);
        vlog(s + " (the log's \"vimenu: addr:\" line says more)");
    }});
}
inline void page_plate(std::vector<item> &v, bool p, bool x) {
    (void)p;
    status_item(v);
    need_car_item(v);
    const bool can = in_car() && x && !g_plate_busy;
    v.push_back(vm::button("Set Plate From Clipboard", std::string("Copy the text (A-Z, 0-9 and spaces, up to 8), then press this: "
                           "the plate is rebuilt with it, the way the game makes a new plate, and read back. Not yet tried in the "
                           "game.") + vm::exp_note, [] {
        const std::string t = plate_clipboard();
        char want[addr::plate_chars + 1];
        if (addr::plate_text(t.c_str(), want) == 0) { note("Set Plate: copy some letters or digits first."); return; }
        plate_request(addr::PLATE_SET, want, "Set Plate");
    }, can));
    v.push_back(vm::button("Random Plate", std::string("A new random plate, made by the game's own function for it, then read back. "
                           "Not yet tried in the game.") + vm::exp_note, [] { plate_request(addr::PLATE_RANDOM, "", "Random Plate"); }, can));
    v.push_back(vm::button("Read Plate", std::string("Shows the plate's text in Status.") + vm::exp_note,
                           [] { plate_request(addr::PLATE_READ, "", "Read Plate"); }, can));
}

inline void page_lights(std::vector<item> &v, bool p, bool x) {
    (void)p;
    const bool c = in_car();
    need_car_item(v);
    item l = vm::list("Lights", "Leaves the lights to the game, forces them off, or forces them on.", &o.lights, {"Automatic", "Off", "On"}, [] {
        const ent cc = car();
        if (cc.ok()) fire("SET_VEHICLE_LIGHTS", {cc.a, cc.b, i64(o.lights)});
    });
    l.enabled = c;
    v.push_back(l);
    v.push_back(vm::check("Full Beam", std::string("") + vm::exp_note, &o.fullbeam, {}, x));
    v.push_back(vm::check("Interior Light", std::string("") + vm::exp_note, &o.interior, {}, x));
}

inline void page_wheels(std::vector<item> &v, bool p, bool x) {
    (void)p;
    const bool c = in_car();
    need_car_item(v);
    v.push_back(vm::check("Bulletproof Tyres", "Stops these tyres bursting when they are shot or scraped. Applies to this vehicle only.", &o.bp_tyres, [] {
        const ent cc = car();
        fire("SET_VEHICLE_TYRES_CAN_BURST", {cc.a, cc.b, b64(!o.bp_tyres)});
    }, c && !o.god));
    v.push_back(vm::check("Drift Tyres", std::string("Low grip tyres that make the back end step out (grip from Handling, Drift Grip).") + vm::exp_note,
                          &o.drift_tyres, {}, c && x));
}

inline bool g_lock_cur = false;
inline void page_doors(std::vector<item> &v, int t) {
    const ent d = door_target(t);
    const bool ok = d.ok();
    if (!ok) v.push_back(vm::button(t ? "You have not marked a personal vehicle yet." : "Not In A Vehicle", "", {}, false));
    for (int i = 0; i < 8; ++i) {
        v.push_back(vm::check(door_names[i], "Open or close this door.", &o.door_open[t][i], [t, i] {
            const ent e = door_target(t);
            if (o.door_open[t][i]) fire("SET_VEHICLE_DOOR_OPEN", {e.a, e.b, i64(i), 0, 0});
            else fire("SET_VEHICLE_DOOR_SHUT", {e.a, e.b, i64(i), 1});
        }, ok));
    }
    v.push_back(vm::button("Open All Doors", "Opens every door this vehicle has, including the hood and trunk.", [t] {
        const ent e = door_target(t);
        for (int i = 0; i < 8; ++i) { fire("SET_VEHICLE_DOOR_OPEN", {e.a, e.b, i64(i), 0, 0}); o.door_open[t][i] = true; }
    }, ok));
    v.push_back(vm::button("Close All Doors", "Shuts every door this vehicle has.", [t] {
        const ent e = door_target(t);
        fire("SET_VEHICLE_DOORS_SHUT", {e.a, e.b, 1});
        for (auto &b : o.door_open[t]) b = false;
    }, ok));
    if (t == 0) {
        v.push_back(vm::check("Lock Doors", "Locks or unlocks the vehicle you are in.", &g_lock_cur, [] {
            const ent e = car();
            fire("SET_VEHICLE_DOORS_LOCKED", {e.a, e.b, g_lock_cur ? 2ull : 1ull});
        }, ok));
        std::vector<std::string> dn(std::begin(door_names), std::end(door_names));
        v.push_back(vm::list("Door To Remove", "", &o.remove_door, dn));
        v.push_back(vm::button(confirm_label("rmdoor", "Remove Door"), "Rips the chosen door off the vehicle. Repairing the vehicle puts it back.", [] {
            if (!confirmed("rmdoor")) return;
            const ent e = car();
            fire("SET_VEHICLE_DOOR_BROKEN", {e.a, e.b, i64(o.remove_door), b64(o.delete_doors)});
        }, ok));
    }
}

inline void page_windows(std::vector<item> &v, int t, bool x) {
    const ent d = door_target(t);
    const bool ok = d.ok();
    if (!ok) v.push_back(vm::button(t ? "You have not marked a personal vehicle yet." : "Not In A Vehicle", "", {}, false));
    for (int i = 0; i < 4; ++i) {
        item it = vm::list(window_names[i], std::string("Pick whether this window goes up or down.") + vm::exp_note, &o.window_down[t][i],
                           {"Roll Up", "Roll Down"}, [t, i] {
            const ent e = door_target(t);
            fire(o.window_down[t][i] ? "ROLL_DOWN_WINDOW" : "ROLL_UP_WINDOW", {e.a, e.b, i64(i)});
        });
        it.enabled = ok && x;
        v.push_back(it);
    }
    v.push_back(vm::button("Roll Down All Windows", std::string("Winds every window all the way down.") + vm::exp_note, [t] {
        const ent e = door_target(t);
        fire("ROLL_DOWN_WINDOWS", {e.a, e.b});
        for (auto &w : o.window_down[t]) w = 1;
    }, ok && x));
    v.push_back(vm::button("Roll Up All Windows", std::string("Winds every window all the way up.") + vm::exp_note, [t] {
        const ent e = door_target(t);
        for (int i = 0; i < 4; ++i) fire("ROLL_UP_WINDOW", {e.a, e.b, i64(i)});
        for (auto &w : o.window_down[t]) w = 0;
    }, ok && x));
    if (t == 0)
        v.push_back(vm::button(confirm_label("smash", "Smash All Windows"), "Breaks every window. Repairing the vehicle puts them back.", [] {
            if (!confirmed("smash")) return;
            const ent e = car();
            for (int i = 0; i < 4; ++i) fire("REMOVE_VEHICLE_WINDOW", {e.a, e.b, i64(i)});
        }, ok));
}

// ---------------------------------------------------------------- pages: Vehicle Spawner

inline int g_vcat = 0;
inline void page_spawner(std::vector<item> &v, bool p, bool x) {
    status_item(v);
    v.push_back(vm::sub("Spawn Vehicle By Category", "Spawn a vehicle from a list of vehicle categories.", P_SPAWN_CATS));
    v.push_back(vm::sub("Police & Emergency", "Police cars of every force, ambulances, fire trucks and the coast guard, styled as the game styles them.", P_SPAWN_POLICE));
    v.push_back(vm::button("Spawn Vehicle By Name", "Spawn a vehicle by typing its model name.", [] {
        g_search.buf.clear();
        open_page(P_SPAWN_NAME);
    }));
    v.push_back(vm::check("Spawn Inside Vehicle", "When turned on, spawns you inside of the vehicle. Turn it off and it will spawn the car in front of you instead.",
                          &g_spawn.inside));
    v.push_back(vm::check("Replace Previous Vehicle", std::string("Delete the vehicle you spawned last when you spawn a new one.") + vm::exp_note,
                          &g_spawn.replace));
    if (!x) v.push_back(vm::button("(spawning needs Experimental, Misc Settings)", "", {}, false));
    (void)p;
}
inline void page_spawn_cats(std::vector<item> &v, bool p, bool x) {
    (void)p; (void)x;
    for (int i = 0; i < static_cast<int>(sizeof(tn::vehicle_categories) / sizeof(tn::vehicle_categories[0])); ++i) {
        item it = vm::button(tn::vehicle_categories[i], std::string("Spawn a vehicle from the ") + tn::vehicle_categories[i] + " category.",
                             [i] { g_vcat = i; open_page(P_SPAWN_LIST); });
        it.right = "\xE2\x86\x92";
        v.push_back(it);
    }
}
inline void spawn_button(std::vector<item> &v, const tn::vehicle_model &m, bool p, bool x) {
    const uint64_t id = m.id;
    const std::string label = m.label;
    v.push_back(vm::button(m.label, std::string(m.name) + (m.high ? "" : " (name not confirmed)") + "." + vm::exp_note,
                           [id, label] { g_spawn.start(id, label); }, p && x && g_spawn.step == 0));
}
inline void page_spawn_list(std::vector<item> &v, bool p, bool x) {
    status_item(v);
    for (const auto &m : tn::vehicle_models)
        if (std::strcmp(m.category, tn::vehicle_categories[g_vcat]) == 0) spawn_button(v, m, p, x);
}
// Police & Emergency. Two ways, both Experimental:
// - the game's own: a police population set (request +0x08, as the game spawns its police cars; see vehicle_request);
// - by force: the base model plus the force's recipes (the recipe combinations the game lists in its tint table,
//   common/00449000.xml), added after the spawn with _ADD_VEHICLE_RECIPE like the Mod Shop looks.
namespace em = vx::vi::vehicle::emergency;
inline int g_force = 0;
inline void page_spawn_police(std::vector<item> &v, bool p, bool x) {
    status_item(v);
    v.push_back(vm::button("Police Car For This Area", std::string("The police car the game would send here: your jurisdiction's police vehicle set, its model "
                           "and style chosen by the game (the way its own scripts spawn police cars).") + vm::exp_note,
                           [] { g_spawn.start_area_police(); }, p && x && g_spawn.step == 0));
    v.push_back(vm::sub("Police Vehicle Sets (game data)", "Every jurisdiction's police vehicle set from the game's dispatch data; the game picks the model and style.", P_SPAWN_PSETS));
    for (int i = 0; i < static_cast<int>(sizeof(em::forces) / sizeof(em::forces[0])); ++i) {
        item it = vm::button(em::forces[i], std::string("Vehicles styled for ") + em::forces[i] + " (base model + the force's recipes).",
                             [i] { g_force = i; open_page(P_SPAWN_FORCE); });
        it.right = "\xE2\x86\x92";
        v.push_back(it);
    }
}
inline void page_spawn_force(std::vector<item> &v, bool p, bool x) {
    status_item(v);
    const char *force = em::forces[g_force];
    for (const auto &st : em::styles) {
        if (std::strcmp(st.force, force) != 0) continue;
        const uint64_t id = st.id;
        const std::string label = std::string(force) + " " + st.label;
        std::vector<uint32_t> looks;
        for (uint32_t h : st.looks)
            if (h) looks.push_back(h);
        v.push_back(vm::button(st.label, std::string(st.model) + " + " + st.recipes + " (recipes added after the spawn; unverified in game)." + vm::exp_note,
                               [id, label, looks] { g_spawn.start(id, label, looks); }, p && x && g_spawn.step == 0));
    }
}
inline void page_spawn_psets(std::vector<item> &v, bool p, bool x) {
    status_item(v);
    int n = 0;
    for (const auto &ps : em::police_sets) {
        char b[64];
        sprintf_s(b, "Police Set %d (%08X)", ++n, ps.set);
        const uint32_t set = ps.set;
        const std::string label = b;
        v.push_back(vm::button(b, std::string("The game picks the model and style from this set.") + (ps.seen[0] ? std::string(" ") + ps.seen + "." : "") + vm::exp_note,
                               [set, label] { g_spawn.start_set(set, label); }, p && x && g_spawn.step == 0));
    }
}
inline void page_spawn_name(std::vector<item> &v, bool p, bool x) {
    g_search.poll();
    status_item(v);
    typed_line(v, g_search, "Model name");
    const std::string t = lower(trim(g_search.buf));
    if (!t.empty()) {
        v.push_back(vm::button("Spawn \"" + t + "\"", std::string("Spawns the model with exactly this name.") + vm::exp_note, [t] {
            g_spawn.start(tn::model_id(t.c_str()), t);
        }, p && x && g_spawn.step == 0));
        int n = 0;
        for (const auto &m : tn::vehicle_models) {
            if (lower(m.name).find(t) == std::string::npos && lower(m.label).find(t) == std::string::npos) continue;
            spawn_button(v, m, p, x);
            if (++n >= 40) break;
        }
    }
}

// ---------------------------------------------------------------- pages: Saved Vehicles

inline std::string gcat_name(int i) {
    return i >= 0 && i < static_cast<int>(g_gcats.size()) ? g_gcats[static_cast<size_t>(i)] : std::string();
}
inline void page_saved(std::vector<item> &v, bool p, bool x) {
    (void)p; (void)x;
    status_item(v);
    v.push_back(vm::button("Save Current Vehicle", "Stores the vehicle you are driving, with the paint and styling this menu put on it, on this computer.", [] {
        g_gcat = -1;
        open_text("Give this vehicle a name", g_car_model ? model_label(g_car_model) : "", [](const std::string &s) { save_current_vehicle(s); });
    }, in_car()));
    v.push_back(vm::button("Create Category", "Make a new group to sort your saved vehicles into.", [] {
        open_text("Category name", "", [](const std::string &s) {
            const std::string n = clean(s);
            if (n.empty()) return;
            for (const auto &c : g_gcats)
                if (lower(c) == lower(n)) { note("You already have a category called " + n + "."); return; }
            g_gcats.push_back(n);
            save_garage();
            note("Created the " + n + " category.");
        });
    }));
    auto count = [](const std::string &cat) {
        int n = 0;
        for (const auto &s : g_garage) n += s.cat == cat ? 1 : 0;
        return n;
    };
    for (int i = -1; i < static_cast<int>(g_gcats.size()); ++i) {
        const std::string name = i < 0 ? "Uncategorised" : g_gcats[static_cast<size_t>(i)];
        item it = vm::button(name, "The " + std::to_string(count(gcat_name(i))) + " vehicle(s) you saved into this category.",
                             [i] { g_gcat = i; open_page(P_SAVED_CAT); });
        it.right = std::to_string(count(gcat_name(i)));
        v.push_back(it);
    }
}
inline void page_saved_cat(std::vector<item> &v, bool p, bool x) {
    (void)p; (void)x;
    status_item(v);
    const std::string cat = gcat_name(g_gcat);
    if (g_gcat >= 0) {
        v.push_back(vm::button("Edit Category", "Give this category a different name. The vehicles in it come along.", [] {
            open_text("Category name", gcat_name(g_gcat), [](const std::string &s) {
                const std::string n = clean(s), old = gcat_name(g_gcat);
                if (n.empty() || old.empty()) return;
                for (auto &sv : g_garage) if (sv.cat == old) sv.cat = n;
                g_gcats[static_cast<size_t>(g_gcat)] = n;
                save_garage();
                note("That category is now " + n + ".");
            });
        }));
        v.push_back(vm::button(confirm_label("delgcat", "Delete Category"), "Removes this category. The vehicles in it move to Uncategorised.", [] {
            if (!confirmed("delgcat")) return;
            const std::string old = gcat_name(g_gcat);
            for (auto &sv : g_garage) if (sv.cat == old) sv.cat.clear();
            g_gcats.erase(g_gcats.begin() + g_gcat);
            save_garage();
            note("Category deleted.");
            close_page();
        }));
    }
    bool any = false;
    for (int i = 0; i < static_cast<int>(g_garage.size()); ++i) {
        const auto &s = g_garage[static_cast<size_t>(i)];
        if (s.cat != cat) continue;
        any = true;
        item it = vm::button(s.name, "A " + model_label(s.model) + ". Press enter for what you can do with it.",
                             [i] { g_gveh = i; open_page(P_SAVED_VEH); });
        it.right = "\xE2\x86\x92";
        v.push_back(it);
    }
    if (!any) v.push_back(vm::button("Nothing Saved Yet", "Get into a vehicle you like and use Save Current Vehicle, and it will show up here.", {}, false));
}
inline void page_saved_veh(std::vector<item> &v, bool p, bool x) {
    status_item(v);
    if (g_gveh < 0 || g_gveh >= static_cast<int>(g_garage.size())) { v.push_back(vm::button("(gone)", "", {}, false)); return; }
    const saved_vehicle s = g_garage[static_cast<size_t>(g_gveh)];
    v.push_back(vm::button(s.name, model_label(s.model) + ", " + std::to_string(s.looks.size()) + " look option(s).", {}, false));
    v.push_back(vm::button("Spawn Vehicle", std::string("Brings this vehicle back as you saved it.") + vm::exp_note, [s] {
        g_spawn.start(s.model, s.name, s.looks);
    }, p && x && g_spawn.step == 0));
    v.push_back(vm::button("Edit", "Give this saved vehicle a different name.", [] {
        open_text("Give this vehicle a name", g_garage[static_cast<size_t>(g_gveh)].name, [](const std::string &t) {
            const std::string n = clean(t);
            if (n.empty() || g_gveh < 0 || g_gveh >= static_cast<int>(g_garage.size())) return;
            if (garage_name_taken(n, g_gveh)) { note("You already have a saved vehicle called " + n + "."); return; }
            g_garage[static_cast<size_t>(g_gveh)].name = n;
            save_garage();
            note("Saved as " + n + ".");
        });
    }));
    v.push_back(vm::button("Duplicate", "Saves a second copy of this vehicle under another name, leaving this one alone.", [s] {
        open_text("Name for the copy of " + s.name, s.name + " 2", [s](const std::string &t) {
            const std::string n = clean(t);
            if (n.empty()) return;
            if (garage_name_taken(n)) { note("You already have a saved vehicle called " + n + "."); return; }
            saved_vehicle c = s;
            c.name = n;
            g_garage.push_back(c);
            save_garage();
            note("Copied to " + n + ".");
        });
    }));
    std::vector<std::string> cats = {"Uncategorised"};
    for (const auto &c : g_gcats) cats.push_back(c);
    g_gmove = 0;
    for (int i = 0; i < static_cast<int>(g_gcats.size()); ++i)
        if (g_gcats[static_cast<size_t>(i)] == s.cat) g_gmove = i + 1;
    v.push_back(vm::list("Move To Category", "Put this vehicle into a different category.", &g_gmove, cats, [] {
        g_garage[static_cast<size_t>(g_gveh)].cat = g_gmove == 0 ? std::string() : g_gcats[static_cast<size_t>(g_gmove - 1)];
        save_garage();
        note("Moved to " + (g_gmove == 0 ? std::string("Uncategorised") : g_gcats[static_cast<size_t>(g_gmove - 1)]) + ".");
    }));
    v.push_back(vm::button(confirm_label("replveh", "Replace With Current Vehicle"),
                           "Overwrites this save with the vehicle you are driving right now, keeping the name and the category.", [s] {
        if (!confirmed("replveh")) return;
        save_current_vehicle(s.name, g_gveh);
    }, in_car()));
    v.push_back(vm::button(confirm_label("delsaved", "Delete"), "Forgets this saved vehicle for good.", [] {
        if (!confirmed("delsaved")) return;
        g_garage.erase(g_garage.begin() + g_gveh);
        g_gveh = -1;
        save_garage();
        note("Saved vehicle deleted.");
        close_page();
    }));
}

// ---------------------------------------------------------------- pages: Personal Vehicle

inline void page_pv(std::vector<item> &v, bool p, bool x) {
    status_item(v);
    const bool has = g_pv.ok();
    v.push_back(vm::button("Set Current Vehicle", "Marks the vehicle you are driving as your personal vehicle.", [] {
        g_pv = car();
        g_pv_model = g_car_model;
        note(model_label(g_pv_model) + " is now your personal vehicle.");
    }, in_car()));
    item cur = vm::button("Current Vehicle", has ? "" : "You have not marked a vehicle yet. Spawn one, get in it, and pick Set Current Vehicle above.", {}, false);
    cur.right = has ? model_label(g_pv_model) : "None";
    v.push_back(cur);
    v.push_back(vm::button("Kick Everyone Out", "Everybody in your personal vehicle gets out (you too, if you are in it).", [] {
        fire("TASK_EVERYONE_LEAVE_VEHICLE", {g_pv.a, g_pv.b, 0});
    }, has));
    v.push_back(vm::button(confirm_label("delpv", "Delete Vehicle"), std::string("Removes your personal vehicle from the world, wherever it happens to be.") + vm::exp_note, [] {
        if (!confirmed("delpv")) return;
        const ent pv = g_pv;
        forget(pv);
        delete_vehicle(pv);
        note("Your personal vehicle has been deleted.");
    }, has && x));
    v.push_back(vm::button("Forget Vehicle", "Stops treating this vehicle as yours. The vehicle itself is left where it is.", [] {
        g_pv = {};
        note("That is no longer your personal vehicle.");
    }, has));
    v.push_back(vm::check("Lock Doors", "Locks or unlocks your personal vehicle from wherever you are.", &g_pv_locked, [] {
        fire("SET_VEHICLE_DOORS_LOCKED", {g_pv.a, g_pv.b, g_pv_locked ? 2ull : 1ull});
        note(g_pv_locked ? "Your vehicle is now locked." : "Your vehicle is now unlocked.");
    }, has));
    v.push_back(vm::check("Engine", "Starts or stops your personal vehicle's engine, wherever it is parked.", &g_pv_engine, [] {
        fire("SET_VEHICLE_ENGINE_ON", {g_pv.a, g_pv.b, b64(g_pv_engine), 1, 0});
        note(g_pv_engine ? "Your vehicle's engine is running." : "Your vehicle's engine is off.");
    }, has));
    item l = vm::list("Lights", "Leaves your vehicle's lights to the game, forces them off, or forces them on.", &g_pv_lights, {"Automatic", "Off", "On"}, [] {
        fire("SET_VEHICLE_LIGHTS", {g_pv.a, g_pv.b, i64(g_pv_lights)});
    });
    l.enabled = has;
    v.push_back(l);
    v.push_back(vm::sub("Doors", "Opens and closes the doors, bonnet and boot of your personal vehicle from a distance.", P_PV_DOORS));
    v.push_back(vm::sub("Windows", "Winds the windows of your personal vehicle up or down from a distance.", P_PV_WINDOWS));
    v.push_back(vm::button(confirm_label("explpv", "Explode Vehicle"), "Blows your personal vehicle up where it stands, and forgets it afterwards.", [] {
        if (!confirmed("explpv")) return;
        const ent pv = g_pv;
        fire("EXPLODE_VEHICLE", {pv.a, pv.b, 1, 0, 0, 0});
        forget(pv);
        note("Your personal vehicle has been blown up.");
    }, has));
    v.push_back(vm::button("Teleport Vehicle To Me", "Brings your personal vehicle next to you.", [] {
        vec at = tn::ahead(5.0f);
        set_coords(g_pv, at);
    }, has && p));
    v.push_back(vm::button("Teleport Into Vehicle", "Puts you in its driver's seat.", [] {
        fire("SET_PED_INTO_VEHICLE", {tn::g_me.ped[0], tn::g_me.ped[1], g_pv.a, g_pv.b, i64(-1)});
    }, has && p));
    (void)x;
}

// ---------------------------------------------------------------- pages: Teleport Options

inline bool g_auto_wp = false;
inline float g_fwd = 10.0f;
inline DWORD g_auto_wp_next = 0;

inline void page_tp(std::vector<item> &v, bool p, bool x) {
    status_item(v);
    v.push_back(vm::button("Teleport To Waypoint", std::string("Teleports you to your set waypoint on the map. You wait frozen above it while "
                           "the place loads: the game is asked to load collision there, then you are put on the ground and let go "
                           "once the ground around you has loaded (up to 12 s to find the ground, else back where you were).") + vm::exp_note,
                           [] { teleport_to_waypoint(); }, p && x && !g_wp_busy && g_tp.step == 0));
    v.push_back(vm::button("Clear Waypoint", std::string("Removes the waypoint from the map (SET_WAYPOINT_OFF).") + vm::exp_note,
                           [] { fire("SET_WAYPOINT_OFF", {}); note("Waypoint cleared."); }, p && x));
    v.push_back(vm::button("Teleport To Coords", "Teleports you to the coords you type in.", [] {
        g_coords.buf.clear();
        open_page(P_TP_COORDS);
    }));
    v.push_back(vm::sub("Teleport Categories", "Your own saved positions and the map's places, by category.", P_TP_CATS));
    v.push_back(vm::button("Create Category", "Creates a teleportation category.", [] {
        open_text("Name of the category you are creating", "", [](const std::string &s) {
            const std::string n = clean(s);
            if (n.empty()) return;
            for (const auto &c : g_tcats) if (lower(c.name) == lower(n)) { note("Something with that name already exists."); return; }
            g_tcats.push_back({n, {}});
            save_teleports();
            note("Created the " + n + " category.");
        });
    }));
    v.push_back(vm::button("Create Position", "Saves where you are into a category (the one you opened last, or \"Saved\").", [] {
        const std::string cat = g_tcat_user && g_tcat >= 0 && g_tcat < static_cast<int>(g_tcats.size()) ? g_tcats[static_cast<size_t>(g_tcat)].name : "Saved";
        open_text("Name of the position you are creating", "", [cat](const std::string &s) {
            const std::string n = clean(s);
            if (n.empty()) return;
            tcat_named(cat).pos.push_back({n, tn::g_me.pos, tn::g_me.heading});
            save_teleports();
            note("Saved " + n + " in " + cat + ".");
        });
    }, p));
    v.push_back(vm::sub("Delete Category", "Pick a category and press enter to delete it.", P_TP_DEL_CAT));
    v.push_back(vm::sub("Delete Position", "Pick a position and press enter to delete it.", P_TP_DEL_POS));
    item k = vm::list("Teleport Key", "What your teleport key does (menu closed).", &g_tp_key_mode, {"Disabled", "To Waypoint", "To Coords"},
                      [] { save_teleports(); });
    v.push_back(k);
    std::vector<std::string> keys(std::begin(tp_key_names), std::end(tp_key_names));
    v.push_back(vm::list("Teleport Key Binding", "Which key is the teleport key.", &g_tp_key, keys, [] { save_teleports(); }));
    // Extras (gta6-menu-base).
    v.push_back(vm::check("Auto Teleport To Waypoint", std::string("Teleports you as soon as you set a waypoint, then clears it.") + vm::exp_note,
                          &g_auto_wp, {}, x));
    v.push_back(vm::fslider("Forward Distance (m)", "", &g_fwd, 2, 100, 2));
    v.push_back(vm::button("Teleport Forward", "Moves you ahead by the distance above, onto the ground there.", [] {
        const vec at = tn::ahead(g_fwd);
        g_tp.go(at, false, tn::g_me.pos.z + 5.0f, true);
    }, p && g_tp.step == 0));
    v.push_back(vm::button("Teleport 50 m Up", "", [] { g_tp.go({tn::g_me.pos.x, tn::g_me.pos.y, tn::g_me.pos.z + 50.0f}, true); }, p));
    v.push_back(vm::button("Teleport To Nearest Person", "Next to the closest person within 100 m.", [] { teleport_to_nearest_person(); }, p));
    v.push_back(vm::button("Teleport Into Last Vehicle", "Back in the driver's seat of the vehicle you used last.", [] { into_last_vehicle(); }, p));
}

inline void page_tp_coords(std::vector<item> &v, bool p, bool x) {
    (void)x;
    g_coords.poll();
    status_item(v);
    typed_line(v, g_coords, "X Y Z");
    v.push_back(vm::button("Teleport", "Type three numbers separated by a comma or a space (leave Z out for the ground there).",
                           [] { teleport_to_coords(g_coords.buf); }, p && g_tp.step == 0));
    v.push_back(vm::button("Use My Position", "Fills in where you are.", [] {
        char b[96];
        sprintf_s(b, "%.1f %.1f %.1f", tn::g_me.pos.x, tn::g_me.pos.y, tn::g_me.pos.z);
        g_coords.buf = b;
    }, p));
    v.push_back(vm::button("Clear", "", [] { g_coords.buf.clear(); }));
}

inline void page_tp_cats(std::vector<item> &v, bool p, bool x) {
    (void)p; (void)x;
    v.push_back(vm::button("Search All Places", "Type part of a place's name.", [] { g_search.buf.clear(); open_page(P_TP_SEARCH); }));
    if (g_tcats.empty() && place_cat_count() == 0) v.push_back(vm::button("No Categories", "", {}, false));
    for (int i = 0; i < static_cast<int>(g_tcats.size()); ++i) {
        item it = vm::button(g_tcats[static_cast<size_t>(i)].name, "Your own positions.", [i] { g_tcat = i; g_tcat_user = true; open_page(P_TP_CAT); });
        it.right = std::to_string(g_tcats[static_cast<size_t>(i)].pos.size());
        v.push_back(it);
    }
    for (int i = 0; i < place_cat_count(); ++i) {
        int n = 0;
        for (const auto &pl : data::places) n += std::strcmp(pl.category, data::place_categories[i]) == 0 ? 1 : 0;
        item it = vm::button(std::string("Map: ") + data::place_categories[i], "Places on the map.", [i] { g_tcat = i; g_tcat_user = false; open_page(P_TP_CAT); });
        it.right = std::to_string(n);
        v.push_back(it);
    }
}
inline void place_button(std::vector<item> &v, const std::string &name, vec at, bool p) {
    char r[64];
    sprintf_s(r, "%.0f %.0f", at.x, at.y);
    item it = vm::button(name, "Teleports you there.", [at] { g_tp.go(at, at.z != 0.0f); }, p);
    it.right = r;
    v.push_back(it);
}
inline void page_tp_cat(std::vector<item> &v, bool p, bool x) {
    (void)x;
    status_item(v);
    if (g_tcat_user) {
        if (g_tcat < 0 || g_tcat >= static_cast<int>(g_tcats.size())) return;
        const user_cat &c = g_tcats[static_cast<size_t>(g_tcat)];
        if (c.pos.empty()) v.push_back(vm::button("No Locations", "This category has no locations in it.", {}, false));
        for (const auto &ps : c.pos) place_button(v, ps.name, ps.at, p);
        return;
    }
    if (g_tcat < 0 || g_tcat >= place_cat_count()) return;
    for (const auto &pl : data::places)
        if (std::strcmp(pl.category, data::place_categories[g_tcat]) == 0) place_button(v, pl.name, {pl.x, pl.y, pl.z}, p);
}
inline void page_tp_search(std::vector<item> &v, bool p, bool x) {
    (void)x;
    g_search.poll();
    typed_line(v, g_search, "Search");
    const std::string t = lower(trim(g_search.buf));
    if (t.empty()) return;
    int n = 0;
    for (const auto &c : g_tcats)
        for (const auto &ps : c.pos)
            if (lower(ps.name).find(t) != std::string::npos && n++ < 60) place_button(v, ps.name, ps.at, p);
    for (int i = 0; i < place_count(); ++i) {
        const auto &pl = data::places[i];
        if (lower(pl.name).find(t) != std::string::npos && n++ < 60) place_button(v, pl.name, {pl.x, pl.y, pl.z}, p);
    }
    if (!n) v.push_back(vm::button("No Locations", "", {}, false));
}
inline void page_tp_del_cat(std::vector<item> &v, bool p, bool x) {
    (void)p; (void)x;
    status_item(v);
    if (g_tcats.empty()) v.push_back(vm::button("No Categories", "You have no categories of your own.", {}, false));
    for (int i = 0; i < static_cast<int>(g_tcats.size()); ++i) {
        const std::string key = "deltcat" + std::to_string(i), name = g_tcats[static_cast<size_t>(i)].name;
        v.push_back(vm::button(confirm_label(key, name), "Deletes this category and every position in it.", [i, key] {
            if (!confirmed(key)) return;
            g_tcats.erase(g_tcats.begin() + i);
            save_teleports();
            note("Deleted.");
        }));
    }
}
inline void page_tp_del_pos(std::vector<item> &v, bool p, bool x) {
    (void)p; (void)x;
    if (g_tcats.empty()) v.push_back(vm::button("No Categories", "", {}, false));
    for (int i = 0; i < static_cast<int>(g_tcats.size()); ++i) {
        item it = vm::button(g_tcats[static_cast<size_t>(i)].name, "", [i] { g_tdel = i; open_page(P_TP_DEL_POS_IN); });
        it.right = std::to_string(g_tcats[static_cast<size_t>(i)].pos.size());
        v.push_back(it);
    }
}
inline void page_tp_del_pos_in(std::vector<item> &v, bool p, bool x) {
    (void)p; (void)x;
    status_item(v);
    if (g_tdel < 0 || g_tdel >= static_cast<int>(g_tcats.size())) return;
    auto &c = g_tcats[static_cast<size_t>(g_tdel)];
    if (c.pos.empty()) v.push_back(vm::button("No Locations", "", {}, false));
    for (int i = 0; i < static_cast<int>(c.pos.size()); ++i) {
        const std::string key = "deltpos" + std::to_string(i);
        v.push_back(vm::button(confirm_label(key, c.pos[static_cast<size_t>(i)].name), "Deletes this position.", [i, key] {
            if (!confirmed(key)) return;
            auto &cc = g_tcats[static_cast<size_t>(g_tdel)];
            if (i < static_cast<int>(cc.pos.size())) cc.pos.erase(cc.pos.begin() + i);
            save_teleports();
            note("Deleted.");
        }));
    }
}

inline void page_text(std::vector<item> &v, bool p, bool x) {
    (void)p; (void)x;
    g_text.t.poll();
    v.push_back(vm::button(g_text.prompt, "Type with the keyboard; Delete erases the last character.", {}, false));
    typed_line(v, g_text.t, "Text");
    v.push_back(vm::button("OK", "", [] {
        auto ok = g_text.ok;
        const std::string s = g_text.t.buf;
        close_page();
        if (ok) ok(s);
    }));
    v.push_back(vm::button("Clear", "", [] { g_text.t.buf.clear(); }));
    v.push_back(vm::button("Cancel", "", [] { close_page(); }));
}

// Auto teleport to waypoint (polled while on).
inline void auto_wp_tick() {
    if (!g_auto_wp || !exp_on() || g_wp_busy || g_tp.step || GetTickCount() < g_auto_wp_next) return;
    g_auto_wp_next = GetTickCount() + 700;
    teleport_to_waypoint(true);
}

// ---------------------------------------------------------------- registration

inline bool reg_pages = [] {
    using pb = vm::page_builder;
    auto reg = [](int id, const char *title, pb b) { vm::register_page(id, title, std::move(b)); };
    reg(P_VRO, "Vehicle Related Options", page_vro);
    reg(P_VOPT, "Vehicle Options", page_vopt);
    reg(P_MODS, "Vehicle Modifications", page_mods);
    reg(P_COLOURS, "Vehicle Colours", page_colours);
    reg(P_LIVERIES, "Vehicle Liveries", [](std::vector<item> &v, bool, bool) { not_in_game(v, "a vehicle's livery"); });
    reg(P_EXTRAS, "Vehicle Extras", page_extras);
    reg(P_NEON, "Vehicle Neon Lights", page_neon);
    reg(P_LIGHTS, "Vehicle Headlights", page_lights);
    reg(P_WHEELS, "Vehicle Wheels & Tyres", page_wheels);
    reg(P_PLATE, "Vehicle Licence Plate", page_plate);
    reg(P_DOORS, "Vehicle Doors", [](std::vector<item> &v, bool, bool) { page_doors(v, 0); });
    reg(P_WINDOWS, "Vehicle Windows", [](std::vector<item> &v, bool, bool x) { page_windows(v, 0, x); });
    reg(P_GOD, "Vehicle God Mode Options", page_god);
    reg(P_ENGINE, "Engine Options", page_engine);
    reg(P_HANDLING, "Handling Options", page_handling);
    reg(P_DAMAGE, "Damage Options", page_damage);
    reg(P_SPAWNER, "Vehicle Spawner", page_spawner);
    reg(P_SPAWN_CATS, "Spawn Vehicle By Category", page_spawn_cats);
    reg(P_SPAWN_LIST, "Vehicle Spawner", page_spawn_list);
    reg(P_SPAWN_NAME, "Spawn Vehicle By Name", page_spawn_name);
    reg(P_SPAWN_POLICE, "Police & Emergency", page_spawn_police);
    reg(P_SPAWN_FORCE, "Police & Emergency", page_spawn_force);
    reg(P_SPAWN_PSETS, "Police Vehicle Sets", page_spawn_psets);
    reg(P_SAVED, "Saved Vehicles", page_saved);
    reg(P_SAVED_CAT, "Saved Vehicles", page_saved_cat);
    reg(P_SAVED_VEH, "Saved Vehicle", page_saved_veh);
    reg(P_PV, "Personal Vehicle", page_pv);
    reg(P_PV_DOORS, "Personal Vehicle Doors", [](std::vector<item> &v, bool, bool) { page_doors(v, 1); });
    reg(P_PV_WINDOWS, "Personal Vehicle Windows", [](std::vector<item> &v, bool, bool x) { page_windows(v, 1, x); });
    reg(P_TP, "Teleport Options", page_tp);
    reg(P_TP_COORDS, "Teleport To Coords", page_tp_coords);
    reg(P_TP_CATS, "Teleport Categories", page_tp_cats);
    reg(P_TP_CAT, "Teleport Categories", page_tp_cat);
    reg(P_TP_SEARCH, "Search Places", page_tp_search);
    reg(P_TP_DEL_CAT, "Delete Category", page_tp_del_cat);
    reg(P_TP_DEL_POS, "Delete Position", page_tp_del_pos);
    reg(P_TP_DEL_POS_IN, "Delete Position", page_tp_del_pos_in);
    reg(P_TEXT, "Enter Text", page_text);
    return true;
}();

inline bool reg_main = vm::register_main([](std::vector<item> &v, bool p, bool x) {
    (void)p; (void)x;
    v.push_back(vm::sub("Vehicle Related Options", "Vehicle Options, Vehicle Spawner, Saved Vehicles, Personal Vehicle.", P_VRO));
    v.push_back(vm::sub("Teleport Options", "Waypoint, coords, categories with saved positions, teleport key.", P_TP));
});

inline bool reg_tick = vm::register_tick([] {
    tick();
    auto_wp_tick();
});

} // namespace vx::vi::vehicle
