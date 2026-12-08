// Offline check of vimenu.asi, with no game: loads the real ScriptHookVI.dll with a stand-in host table (natives
// answered from a small table), loads vimenu.asi with a stand-in larp table, runs its script on a fiber tick by tick,
// presses pad buttons, and checks what it asks larp to draw and which natives it calls.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// harness.exe <ScriptHookVI.dll> <vimenu.asi> [larp-image-b99f876b74d4a77f.dll]   (exit 0: every check passed)
// The third argument, larp's prepared copy of the game image (mapped, never run): the rows that check the game's code
// and write its memory (Snow On The Ground, Set Cash To) are then checked against the real bytes; without it, that they
// say why and change nothing.
#include <windows.h>
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>
#include "../../natives.hpp"
#include "../../trainer.h"
#include "../larp_api.h"
#pragma comment(lib, "user32.lib") // the clipboard (Licence Plate check)

namespace {

using script_main = void (*)();
using keyboard_handler = void (*)(uint32_t, uint16_t, uint8_t, int32_t, int32_t, int32_t, int32_t);

// darner/larp shvi::Api, version 1.
struct api {
    uint32_t version;
    void (*script_register)(uintptr_t, script_main);
    void (*script_unregister)(uintptr_t);
    void (*script_wait)(uint32_t);
    void (*native_init)(uint64_t);
    void (*native_push64)(uint64_t);
    uint64_t *(*native_call)();
    void (*keyboard_register)(keyboard_handler);
    void (*keyboard_unregister)(keyboard_handler);
    const char *(*game_build)();
    void (*log)(const char *);
};

script_main g_main = nullptr;
void *g_main_fiber = nullptr, *g_script_fiber = nullptr;
uint64_t g_hash = 0;
std::vector<uint64_t> g_args;
uint64_t g_ret[16];
std::map<std::string, int> g_calls;          // native name -> calls
std::map<std::string, std::vector<uint64_t>> g_last_args;
std::vector<std::string> g_logs;
// The player's cash (currency_cash 0x7C407083) as the inventory count native answers it; the give wrapper adds to it
// while g_cash_takes (the game taking the item), else leaves it.
int64_t g_cash = 1000;
bool g_cash_takes = true;
int g_failures = 0;
std::string g_run_dir; // the folder of the vimenu.asi under test (its vimenu.ini is there)
int32_t g_tid = 0; // the script thread GET_ID_OF_THIS_THREAD answers (larp runs the plugin under a different one each frame)
bool g_in_car = false;   // GET_VEHICLE_PED_IS_USING answers vehicle 0x3333:0x4444 (else 0: on foot)
float g_speed = 7.5f;     // GET_ENTITY_SPEED answers it
// Super Jump and Fast Run move the player by coordinates: while g_echo, GET_ENTITY_COORDS on the player answers where
// SET_ENTITY_COORDS last put them (g_pos), and each frame they move g_run_x along x by themselves (their own running).
bool g_echo = false;
float g_pos[3] = {-5457.2f, -7297.6f, 6.7f};
float g_run_x = 0.0f;
long g_frames = 0; // ticks run
// ViceHook ideas (MIT) in our menu: the other story character's ped (VI_GET_SECONDARY_PLAYER_PED answers 0x7777:0x8888,
// GET_ENTITY_COORDS on it answers (100, 200, g_other_z)); IS_PED_SHOOTING answers g_shooting; while g_aiming,
// GET_ENTITY_PLAYER_IS_FREE_AIMING_AT writes 0x5555:0x6666 and answers 1.
float g_other_z = 30.0f;
bool g_shooting = false, g_aiming = false;
// The game image, mapped (not run: no imports bound, no entry point) when harness.exe has a third argument; 0 if not.
uint64_t g_image = 0;

const char *name_of(uint64_t h) {
    for (const auto &n : vx::nat::all)
        if (n.hash == h) return n.name;
    // The vehicle look natives the menu declares itself (vi_vehicle.hpp), not in natives.hpp.
    if (h == 0xF8D9720AB9633C40ull) return "_ADD_VEHICLE_RECIPE";
    if (h == 0xBAF45734DD937C4Eull) return "_REMOVE_VEHICLE_RECIPE";
    if (h == 0xAC7E989CA0303B7Aull) return "_GET_VEHICLE_RECIPE_CATEGORY";
    if (h == 0x5F92584040AFFA8Bull) return "_GET_VEHICLE_RECIPE_IN_CATEGORY";
    if (h == 0x2A3EF9B7C56C783Aull) return "_IS_RECIPE_AVAILABLE_FOR_VEHICLE";
    if (h == 0x2D3301DFFC5A2B99ull) return "SUPPRESS_NEONS_ON_VEHICLE";
    // vi_self.hpp's own entry (natives_more's _GET_LOCAL_PLAYER hash).
    if (h == 0xDA47D31E9BE29968ull) return "VI_GET_SECONDARY_PLAYER_PED";
    // natives_more.hpp entries the more2 checks look at (harness_features.inc).
    if (h == 0x7EC277E8679C958Full) return "_SET_STORY_CHARACTER_TEMPERAMENT_SUPPRESSED";
    if (h == 0xDE5E897C76041647ull) return "_CLEAR_CRIME_RECORD_FOR_PED";
    if (h == 0x86C2F731EA528E4Dull) return "_ABSOLVE_PED_CRIMES";
    if (h == 0x26C0FED09E467C98ull) return "_DISCARD_CRIMES_OF_PED";
    if (h == 0x1B95E258670B3C14ull) return "SET_MINIMAP_HIDE_FOW";
    // The rows next to the plate and body requests (vi_vehicle.hpp neon_tubes, vi_self.hpp height_cm, vi_world.hpp sea_level).
    if (h == 0x10BB3CFC3250A9D5ull) return "NEON_TUBES";
    if (h == 0x895DCFB4698674C9ull) return "HEIGHT_CM";
    if (h == 0x0E6AB09603F21411ull) return "_SET_SEA_LEVEL_OFFSET";
    return nullptr;
}
uint64_t hash_of(const char *name) {
    for (const auto &n : vx::nat::all)
        if (std::strcmp(n.name, name) == 0) return n.hash;
    return 0;
}
uint64_t f32(float f) { uint32_t u; std::memcpy(&u, &f, 4); return u; }
float as_f32(uint64_t v) { uint32_t u = static_cast<uint32_t>(v); float f; std::memcpy(&f, &u, 4); return f; }

void script_register(uintptr_t, script_main m) { g_main = m; }
void script_unregister(uintptr_t) {}
void script_wait(uint32_t) { SwitchToFiber(g_main_fiber); }
void native_init(uint64_t h) { g_hash = h; g_args.clear(); }
void native_push64(uint64_t v) { g_args.push_back(v); }
std::set<uint64_t> g_hashes; // every native hash that reached the game
std::vector<std::vector<uint64_t>> g_switches; // CHANGE_PLAYER_PED's arguments, each call (it answers 1: switched)
// The Clothing picker's reads (vi_clothes.hpp), answered by a rule on the item key so any item list works: a piece fits
// your model when key % 3 == 0 (its variant 0x7A000000 | the key's low 16 bits), its slot is hats when the key is odd,
// shirts when even. _0x702229C7017811F7 (add a piece to a request) is recorded with the finalize calls made before it.
int g_fit_calls = 0, g_fit_yes = 0, g_slot_calls = 0;
struct add_seen { std::vector<uint64_t> args; size_t script_calls_before; };
std::vector<add_seen> g_adds;
std::vector<std::vector<uint64_t>> g_removes;
size_t script_calls_now();
bool features_answer(const std::string &name); // harness_features.inc
uint64_t *native_call() {
    std::memset(g_ret, 0, sizeof(g_ret));
    g_hashes.insert(g_hash);
    if (g_hash == 0x0AB768C90340657Cull) { g_switches.push_back(g_args); g_ret[0] = 1; return g_ret; }
    if (g_hash == 0x8822848B713C385Eull) {
        ++g_fit_calls;
        const bool fit = g_args.size() == 3 && g_args[0] == 0x1111 && g_args[1] == 0x2222 && g_args[2] % 3 == 0;
        g_fit_yes += fit;
        g_ret[0] = fit ? (0x7A000000ull | (g_args[2] & 0xFFFF)) : 0;
        return g_ret;
    }
    if (g_hash == 0xDD880D8F2B9452E2ull) {
        ++g_slot_calls;
        g_ret[0] = g_args.size() == 1 && (g_args[0] & 1) ? 0x9925C067ull : 0x1B3E549Cull;
        return g_ret;
    }
    if (g_hash == 0x702229C7017811F7ull) { g_adds.push_back({g_args, script_calls_now()}); g_ret[0] = 1; return g_ret; }
    // _REMOVE_LOOK_SLOT(request, slot): recorded for the Undress, Keep Hair & Beard check; answers 1 (emptied).
    if (g_hash == 0xE046A2B252AF148Full) { g_removes.push_back(g_args); g_ret[0] = 1; return g_ret; }
    // Appearance requests: a new request is 0x60043; the captures say they read the ped.
    if (g_hash == 0xF3C87E2F9F2FF6B1ull) { g_ret[0] = 0x60043; return g_ret; }
    if (g_hash == 0xC4A66B60B1AB2291ull || g_hash == 0x01905CE10F8F2159ull || g_hash == 0xB50C7619AE6B8700ull) { g_ret[0] = 1; return g_ret; }
    const char *n = name_of(g_hash);
    std::string name = n ? n : "?" + std::to_string(g_hash);
    ++g_calls[name];
    g_last_args[name] = g_args;
    if (features_answer(name)) return g_ret;
    // The height native: 1 (the game's height table has it) for 177 cm only.
    if (name == "HEIGHT_CM") { g_ret[0] = g_args.size() == 3 && g_args[2] == 177 ? 1 : 0; return g_ret; }
    if (name == "PLAYER_PED_ID") { g_ret[0] = 0x1111; g_ret[1] = 0x2222; }
    else if (name == "GET_ID_OF_THIS_THREAD") { g_ret[0] = static_cast<uint64_t>(static_cast<int64_t>(g_tid)); }
    else if (name == "VI_GET_SECONDARY_PLAYER_PED") { g_ret[0] = 0x7777; g_ret[1] = 0x8888; }
    else if (name == "GET_ENTITY_COORDS" && g_args.size() >= 2 && g_args[0] == 0x7777 && g_args[1] == 0x8888) {
        g_ret[0] = f32(100.0f) | (f32(200.0f) << 32);
        g_ret[1] = f32(g_other_z);
    }
    else if (name == "IS_PED_SHOOTING") { g_ret[0] = g_shooting ? 1 : 0; }
    else if (name == "GET_ENTITY_PLAYER_IS_FREE_AIMING_AT" && g_args.size() == 2 && g_args[1] && g_aiming) {
        auto *out = reinterpret_cast<uint64_t *>(g_args[1]);
        out[0] = 0x5555;
        out[1] = 0x6666;
        g_ret[0] = 1;
    }
    else if (name == "GET_ENTITY_COORDS" && g_echo) { g_ret[0] = f32(g_pos[0]) | (f32(g_pos[1]) << 32); g_ret[1] = f32(g_pos[2]); }
    else if (name == "SET_ENTITY_COORDS" && g_echo && g_args.size() == 9 && g_args[0] == 0x1111 && g_args[1] == 0x2222) {
        g_pos[0] = as_f32(g_args[2]);
        g_pos[1] = as_f32(g_args[2] >> 32);
        g_pos[2] = as_f32(g_args[3]);
    }
    else if (name == "GET_ENTITY_COORDS") { g_ret[0] = f32(-5457.2f) | (f32(-7297.6f) << 32); g_ret[1] = f32(6.7f); }
    else if (name == "GET_ENTITY_HEADING") { g_ret[0] = f32(90.0f); }
    else if (name == "GET_ENTITY_SPEED") { g_ret[0] = f32(g_speed); }
    else if (name == "GET_PED_MAX_HEALTH") { g_ret[0] = 200; }
    else if (name == "GET_ENTITY_MODEL" && g_args.size() == 2 && g_args[0] == 0x1111 && g_args[1] == 0x2222) { g_ret[0] = 0xFBF1DAE41545B75Dull; } // Jason
    else if (name == "HAS_MODEL_LOADED") { g_ret[0] = 1; }
    // Vehicle looks: every recipe is in category 0x77; the vehicle has in it the last recipe added (as if the game's
    // queue ran), so the menu's delayed read-back says TOOK.
    else if (name == "_GET_VEHICLE_RECIPE_CATEGORY") { g_ret[0] = 0x77; }
    else if (name == "_GET_VEHICLE_RECIPE_IN_CATEGORY") {
        const auto &a = g_last_args["_ADD_VEHICLE_RECIPE"];
        g_ret[0] = a.size() == 3 ? a[2] : 0;
    }
    else if (name == "GET_VEHICLE_PED_IS_USING" && g_in_car) { g_ret[0] = 0x3333; g_ret[1] = 0x4444; }
    else if (name == "_INVENTORY_GET_INVENTORY_ID_FROM_PED") { g_ret[0] = 0x77; }
    // The cash slot's limit (Money > Read Cash Slot Limit): cash's default slot under the holder the scripts pass, then
    // $95,000 for cash in it.
    else if (name == "_GET_DEFAULT_ITEM_SLOT_INFO") {
        g_ret[0] = g_args.size() == 3 && static_cast<uint32_t>(g_args[0]) == 0x7C407083u && static_cast<uint32_t>(g_args[1]) == 0xD74179C5u ? 0x5EC1A55Eu : 0xA1212100u;
    }
    else if (name == "_GET_ITEM_SLOT_MAX_COUNT") {
        g_ret[0] = g_args.size() == 3 && static_cast<uint32_t>(g_args[0]) == 0x7C407083u && static_cast<uint32_t>(g_args[1]) == 0x5EC1A55Eu ? 95000 : static_cast<uint64_t>(-1);
    }
    else if (name == "_INVENTORY_GET_INVENTORY_ITEM_COUNT_WITH_ITEMID") {
        g_ret[0] = g_args.size() == 3 && g_args[0] == 0x77 && static_cast<uint32_t>(g_args[1]) == 0x7C407083u ? static_cast<uint64_t>(g_cash) : 0;
    }
    else if (name == "HAS_ANIM_DICT_LOADED") { g_ret[0] = 1; }
    else if (name == "GET_CLOSEST_PED" && g_args.size() == 10) {
        // As the game can: around you it answers you; asked again elsewhere, someone else (0xCCCC:0xDDDD).
        auto *out = reinterpret_cast<uint64_t *>(g_args[5]);
        static int asked = 0;
        out[0] = asked == 0 ? 0x1111 : 0xCCCC;
        out[1] = asked == 0 ? 0x2222 : 0xDDDD;
        ++asked;
        g_ret[0] = 1;
    }
    return g_ret;
}
void keyboard_register(keyboard_handler) {}
void keyboard_unregister(keyboard_handler) {}
const char *game_build() { return "b99f876b74d4a77f"; }
void log(const char *t) { g_logs.push_back(t); std::printf("  [plugin] %s\n", t); }

api g_api = {1, script_register, script_unregister, script_wait, native_init, native_push64, native_call,
             keyboard_register, keyboard_unregister, game_build, log};

// The stand-in larp.
std::string g_menu, g_hud;
uint32_t g_menu_columns = 0, g_hud_columns = 0;
int g_menu_shows = 0, g_hold = -1;
bool g_menu_shown = false;
uint32_t g_pad = 0;
void menu_show(const char *rows, uint32_t columns, int32_t) { g_menu = rows; g_menu_columns = columns; g_menu_shown = true; ++g_menu_shows; }
void menu_hide() { g_menu_shown = false; }
void hud_show(const char *rows, uint32_t columns) { g_hud = rows; g_hud_columns = columns; }
void hud_hide() { g_hud.clear(); }
void hold_input(int32_t on) { g_hold = on; }
uint32_t pad_buttons() { return g_pad; }
// larp's pad_press (version 3): each change of the pressed buttons, in order.
std::vector<uint32_t> g_presses;
void pad_press(uint32_t buttons) {
    if (g_presses.empty() || g_presses.back() != buttons) g_presses.push_back(buttons);
}
// larp's pad_axes and pad_hold (version 4): the sticks we say, and each change of what is held from the title.
float g_axes[6] = {};
std::vector<std::pair<uint32_t, uint32_t>> g_holds;
void pad_axes(float *out) { std::memcpy(out, g_axes, sizeof(g_axes)); }
void pad_hold(uint32_t buttons, uint32_t axes) {
    if (g_holds.empty() || g_holds.back() != std::make_pair(buttons, axes)) g_holds.push_back({buttons, axes});
}
// larp's script_call (version 2): records the call, waits a tick as larp's does, and hands back a task of ours: status 3
// (running), or 5 with nothing made while g_turn_down > 0 (an engine gate said no). Pin ids count up from 1.
struct script_call_seen { uint32_t program, offset, argc; std::vector<uint64_t> cells; uint64_t task, pin; };
std::vector<script_call_seen> g_script_calls;
std::vector<uint64_t> g_unpins;
alignas(16) uint8_t g_tasks[16][64];
int g_turn_down = 0;
uint64_t g_pins = 0;
int32_t script_call(uint32_t program, uint32_t offset, const uint64_t *args, uint32_t argc, uint64_t *ret, uint32_t retc, uint64_t *pin) {
    SwitchToFiber(g_main_fiber);
    uint8_t *t = g_tasks[g_script_calls.size() % 16];
    std::memset(t, 0, 64);
    t[0x12] = g_turn_down > 0 ? 5 : 3;
    if (g_turn_down > 0) --g_turn_down;
    // The player switch answers 1 (switched); the cash call 1 (the game's playercash body ran).
    if (retc) ret[0] = offset == 0xFFFFFF04u || offset == 0xFFFFFF09u ? 1 : reinterpret_cast<uint64_t>(t);
    if (pin) *pin = ++g_pins;
    // The game's playercash body adds $250,000 while g_cash_takes: the pocket (what the count reads) up to the $20,000
    // you can carry, the rest to the bank (not read here).
    if (offset == 0xFFFFFF09u && g_cash_takes && g_cash < 20000)
        g_cash = g_cash + 250000 < 20000 ? g_cash + 250000 : 20000;
    g_script_calls.push_back({program, offset, argc, std::vector<uint64_t>(args, args + argc), reinterpret_cast<uint64_t>(t), pin ? g_pins : 0});
    return 0;
}
int32_t script_unpin(uint64_t pin) { g_unpins.push_back(pin); return 0; }
size_t script_calls_now() { return g_script_calls.size(); }
void finish_task(uint64_t task) {
    auto *t = reinterpret_cast<uint8_t *>(task);
    t[0x12] = 5;
    const uint64_t made[2] = {0xAAAA, 0xBBBB};
    std::memcpy(t + 0x28, made, 16);
}
vx_asi::larp_api g_larp = {4, sizeof(vx_asi::larp_api), menu_show, menu_hide, hud_show, hud_hide, hold_input, pad_buttons, script_call, script_unpin, pad_press, pad_axes, pad_hold};
// A larp from before script_call (version 1): the menu still works, creations are refused.
vx_asi::larp_api g_larp_v1 = {1, static_cast<uint32_t>(offsetof(vx_asi::larp_api, script_call)), menu_show, menu_hide, hud_show, hud_hide, hold_input, pad_buttons, nullptr, nullptr};

void ticks(int n) {
    for (int i = 0; i < n; ++i) {
        ++g_frames;
        if (g_echo) g_pos[0] += g_run_x; // the frame before this tick: the player's own running
        SwitchToFiber(g_script_fiber);
    }
}
// Holds `buttons` for a tick, then lets go for a tick.
void press(uint32_t buttons) {
    g_pad = buttons;
    ticks(1);
    g_pad = 0;
    ticks(1);
}

void check(bool ok, const char *what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++g_failures;
}

size_t chars(const std::string &s) {
    size_t n = 0;
    for (unsigned char c : s) n += (c & 0xC0) != 0x80;
    return n;
}

struct row { char band; std::vector<std::pair<size_t, std::string>> spans; };
std::vector<row> rows_of(const std::string &text) {
    std::vector<row> out;
    size_t at = 0;
    while (at <= text.size()) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos) end = text.size();
        const std::string line = text.substr(at, end - at);
        row r{line.empty() ? '?' : line[0], {}};
        size_t p = line.find('\x1f');
        while (p != std::string::npos) {
            size_t q = line.find('\x1f', p + 1);
            const std::string span = line.substr(p + 1, (q == std::string::npos ? line.size() : q) - p - 1);
            const size_t a = span.find('\x1e'), b = span.find('\x1e', a + 1);
            r.spans.push_back({static_cast<size_t>(std::atoi(span.substr(0, a).c_str())), span.substr(b + 1)});
            p = q;
        }
        out.push_back(r);
        at = end + 1;
    }
    return out;
}
std::string selected(const std::string &text) {
    for (const auto &r : rows_of(text))
        if (r.band == 'S' && !r.spans.empty()) return r.spans[0].second;
    return "";
}
std::string title(const std::string &text) {
    for (const auto &r : rows_of(text))
        if (r.band == 'T' && !r.spans.empty()) return r.spans[0].second;
    return "";
}
// The title bar's "n / count".
int count_of(const std::string &text) {
    for (const auto &r : rows_of(text))
        if (r.band == 'T' && r.spans.size() >= 2) {
            const size_t slash = r.spans[1].second.find('/');
            return slash == std::string::npos ? 0 : std::atoi(r.spans[1].second.c_str() + slash + 1);
        }
    return 0;
}
// The selected row's value on the right ("" if none; ">" for a row that opens a page).
std::string right_of_selected(const std::string &text) {
    for (const auto &r : rows_of(text))
        if (r.band == 'S' && r.spans.size() >= 2) return r.spans.back().second;
    return "";
}
void ticks(int n);
void press(uint32_t buttons);
// Ticks at the title's pace for `ms` (the pages' polls go by the clock).
void wait_real(int ms) {
    for (int t = 0; t < ms; t += 100) {
        Sleep(100);
        ticks(1);
    }
}
// Every page reached through rows that open pages (no other row pressed): the natives a page calls just by being
// open, beyond the reads polled all the time.
const std::set<std::string> g_idle = {"PLAYER_PED_ID", "GET_ENTITY_COORDS", "GET_VEHICLE_PED_IS_USING",
                                      "GET_PLAYER_WANTED_LEVEL", "GET_PED_MAX_HEALTH", "GET_ENTITY_HEADING",
                                      "GET_ENTITY_SPEED", "GET_PLAYER_INDEX", "GET_CLOCK_HOURS", "GET_CLOCK_MINUTES"};
std::set<std::string> g_swept;
int g_swept_pages = 0;
void sweep(const std::string &path, int depth) {
    const std::string here = title(g_menu);
    if (depth > 6 || !g_swept.insert(here).second) return;
    const int n = count_of(g_menu);
    for (int i = 0; i < n; ++i) {
        const std::string label = selected(g_menu);
        if (right_of_selected(g_menu) == ">") {
            const auto before = g_calls;
            press(0x4);
            wait_real(400);
            if (title(g_menu) != here) {
                ++g_swept_pages;
                std::string made;
                for (const auto &c : g_calls) {
                    const auto b = before.find(c.first);
                    const int d = c.second - (b == before.end() ? 0 : b->second);
                    if (d > 0 && !g_idle.count(c.first)) made += " " + c.first + " x" + std::to_string(d);
                }
                if (!made.empty()) std::printf("  page %s > %s:%s\n", path.c_str(), label.c_str(), made.c_str());
                sweep(path + " > " + label, depth + 1);
                press(0x8);
            }
        }
        press(0x80);
    }
}
bool fits(const std::string &text, uint32_t columns, std::string *bad) {
    for (const auto &r : rows_of(text)) {
        size_t end = 0;
        for (const auto &s : r.spans) {
            const size_t w = chars(s.second) * (r.band == 'H' && &s == &r.spans[0] ? 2 : 1);
            if (s.first < end || s.first + w > columns) { *bad = s.second; return false; }
            end = s.first + w;
        }
    }
    return true;
}
void show(const char *what) {
    std::printf("---- %s (columns %u)\n", what, g_menu_columns);
    for (const auto &r : rows_of(g_menu)) {
        std::string line(g_menu_columns + 2, ' ');
        line[0] = r.band;
        for (const auto &s : r.spans)
            for (size_t i = 0; i < s.second.size() && s.first + 2 + i < line.size(); ++i) line[s.first + 2 + i] = s.second[i];
        std::printf("%s\n", line.c_str());
    }
}

void CALLBACK script_fiber(void *) {
    g_main();
    for (;;) SwitchToFiber(g_main_fiber);
}

#include "harness_features.inc"

} // namespace

int main(int argc, char **argv) {
    if (argc < 3) { std::printf("harness.exe <ScriptHookVI.dll> <vimenu.asi>\n"); return 2; }
    HMODULE shvi = LoadLibraryA(argv[1]);
    if (!shvi) { std::printf("FAIL ScriptHookVI.dll not loaded (%lu)\n", GetLastError()); return 1; }
    auto set_host = reinterpret_cast<int (*)(const api *)>(reinterpret_cast<void *>(GetProcAddress(shvi, "shvi_set_host")));
    check(set_host && set_host(&g_api) == 1, "ScriptHookVI.dll takes the host table (version 1)");
    if (argc > 3) {
        g_image = reinterpret_cast<uint64_t>(LoadLibraryExA(argv[3], nullptr, DONT_RESOLVE_DLL_REFERENCES));
        check(g_image != 0 && GetModuleHandleW(L"larp-image-b99f876b74d4a77f.dll") == reinterpret_cast<HMODULE>(g_image),
              "the game image is mapped as larp-image-b99f876b74d4a77f.dll (not run)");
    }
    HMODULE asi = LoadLibraryA(argv[2]);
    check(asi != nullptr, "vimenu.asi loads");
    {
        char full[MAX_PATH] = {};
        GetFullPathNameA(argv[2], MAX_PATH, full, nullptr);
        g_run_dir = full;
        g_run_dir = g_run_dir.substr(0, g_run_dir.find_last_of("\\/") + 1);
    }
    if (!asi) return 1;
    auto set_larp = reinterpret_cast<int (*)(const vx_asi::larp_api *)>(reinterpret_cast<void *>(GetProcAddress(asi, "larp_set_host")));
    check(set_larp && set_larp(&g_larp) == 1, "vimenu.asi exports larp_set_host and takes larp's table (version 2)");
    check(g_main != nullptr, "vimenu.asi registered a script");
    if (!g_main) return 1;

    g_main_fiber = ConvertThreadToFiber(nullptr);
    g_script_fiber = CreateFiber(1 << 20, script_fiber, nullptr); // larp's script fibers are 1 MiB
    ticks(30);
    // Idle, closed, at the title's pace (30 ticks a second) for 4 s: what the menu calls on its own.
    for (int i = 0; i < 120; ++i) {
        Sleep(33);
        ticks(1);
    }
    std::printf("---- natives called in the first 4 s, menu closed:\n");
    for (const auto &c : g_calls) {
        std::printf("  %5d %s(", c.second, c.first.c_str());
        for (size_t i = 0; i < g_last_args[c.first].size(); ++i)
            std::printf("%s%llx", i ? "," : "", static_cast<unsigned long long>(g_last_args[c.first][i]));
        std::printf(")\n");
    }
    check(g_calls["PLAYER_PED_ID"] > 0, "the menu asks for the player (PLAYER_PED_ID called)");
    check(g_calls["GET_ENTITY_COORDS"] > 0, "the player's position is polled (GET_ENTITY_COORDS)");
    check(!g_menu_shown && g_hold == 0, "closed at start: nothing drawn, input not held");

    if (std::getenv("VIMENU_HARNESS_DEFAULTS")) {
        // Run with no vimenu.ini: only F5 opens the menu (RB + d-pad right switches characters in the game), and the
        // controller does not drive it until vimenu.ini says so.
        press(0x800 | 0x200);
        ticks(5);
        check(!g_menu_shown && g_hold == 0, "defaults: RB + right does not open the menu (the game's character switch)");
        char v[32] = {};
        char full[MAX_PATH] = {};
        GetFullPathNameA(argv[2], MAX_PATH, full, nullptr); // a bare relative name would be looked up in the Windows folder
        const std::string asi_path = full;
        const std::string ini = asi_path.substr(0, asi_path.find_last_of("\\/") + 1) + "vimenu.ini";
        GetPrivateProfileStringA("VIMenu", "PadOpenButtons", "", v, sizeof(v), ini.c_str());
        check(std::strcmp(v, "0") == 0, ("defaults: vimenu.ini PadOpenButtons=0 (got '" + std::string(v) + "')").c_str());
        GetPrivateProfileStringA("VIMenu", "ControllerDrivesMenu", "", v, sizeof(v), ini.c_str());
        check(std::strcmp(v, "0") == 0, ("defaults: vimenu.ini ControllerDrivesMenu=0 (got '" + std::string(v) + "')").c_str());
        std::printf("%s: %d failure(s)\n", g_failures ? "FAILED" : "ALL PASSED", g_failures);
        return g_failures ? 1 : 0;
    }
    // Run.cmd's vimenu.ini turns the controller on and sets RB + d-pad right to open the menu, so the pad can walk it.
    press(0x800 | 0x200);
    check(g_menu_shown, "RB + right opens the menu (opted in through vimenu.ini)");
    check(g_hold == 1, "while open larp is asked to hold the title's input");
    show("main menu");
    check(g_menu.find("Status:") == std::string::npos, "no 'Status:' row on the main menu (channel up, player known)");
    check(g_menu.find("VI Menu") != std::string::npos, "the banner reads VI Menu");
    std::string bad;
    check(fits(g_menu, g_menu_columns, &bad), ("every span fits its row " + bad).c_str());
    const std::string first = selected(g_menu);
    press(0x80); // down
    const std::string second = selected(g_menu);
    check(!first.empty() && first != second, ("d-pad down moves the selection: '" + first + "' -> '" + second + "'").c_str());
    press(0x40); // up
    check(selected(g_menu) == first, "d-pad up moves it back");

    // Into the first entry (Search, then vMenu's order), and back.
    const std::string main_title = title(g_menu);
    press(0x4); // A
    show("after A on the first entry");
    check(title(g_menu) != main_title, ("A opens the selected page: '" + main_title + "' -> '" + title(g_menu) + "'").c_str());
    check(fits(g_menu, g_menu_columns, &bad), ("every span fits its row " + bad).c_str());

    // Walk every row of this page and every page one level down, checking each fits (no natives pressed).
    int pages = 0;
    for (int i = 0; i < 40; ++i) {
        press(0x80);
        if (!fits(g_menu, g_menu_columns, &bad)) { check(false, ("a row fits: " + bad).c_str()); break; }
    }
    press(0x8); // B back to main
    check(title(g_menu) == main_title, "B goes back to the main menu");
    for (int e = 0; e < 12; ++e) {
        // Only rows that open pages (a toggle on the main menu, No Clip, is tested by itself below).
        if (right_of_selected(g_menu) == ">") press(0x4);
        if (title(g_menu) != main_title) {
            ++pages;
            for (int i = 0; i < 30; ++i) {
                press(0x80);
                if (!fits(g_menu, g_menu_columns, &bad)) { check(false, ("a row fits on '" + title(g_menu) + "': " + bad).c_str()); break; }
            }
            press(0x8);
        }
        press(0x80);
    }
    std::printf("     (%d pages walked)\n", pages);
    check(pages >= 5, "the main menu's entries open their pages");

    // A toggle on the classic Player page: God Mode holds SET_ENTITY_CAN_BE_DAMAGED(player, 0) (the damage flag; the
    // per-script SET_ENTITY_INVINCIBLE stayed on after its off in game) and sets it back to 1 when it goes off.
    // Find "Classic Pages" from the main menu.
    bool found = false;
    for (int i = 0; i < 20 && !found; ++i) {
        if (selected(g_menu) == "Classic Pages") found = true;
        else press(0x80);
    }
    check(found, "Classic Pages is on the main menu");
    if (found) {
        press(0x4);
        found = false;
        for (int i = 0; i < 20 && !found; ++i) {
            if (selected(g_menu).rfind("Player Options", 0) == 0) found = true;
            else press(0x80);
        }
        check(found, "Player Options (classic) is on Classic Pages");
        press(0x4);
        show("classic player page");
        check(selected(g_menu) == "God Mode", "God Mode is the first row");
        const int before = g_calls["SET_ENTITY_CAN_BE_DAMAGED"], invincible = g_calls["SET_ENTITY_INVINCIBLE"];
        press(0x4);
        ticks(5);
        check(g_calls["SET_ENTITY_CAN_BE_DAMAGED"] > before, "A on God Mode runs SET_ENTITY_CAN_BE_DAMAGED");
        const auto a = g_last_args["SET_ENTITY_CAN_BE_DAMAGED"];
        check(a.size() == 3 && a[0] == 0x1111 && a[1] == 0x2222 && a[2] == 0, "... on the player (both handle slots), damage off");
        check(g_calls["SET_ENTITY_INVINCIBLE"] == invincible, "... and not the per-script SET_ENTITY_INVINCIBLE");
        check(g_menu.find("[x]") != std::string::npos, "its box is ticked");
        press(0x4); // off again
        ticks(5);
        const auto off = g_last_args["SET_ENTITY_CAN_BE_DAMAGED"];
        check(off.size() == 3 && off[0] == 0x1111 && off[1] == 0x2222 && off[2] == 1, "God Mode off sets damage back on (SET_ENTITY_CAN_BE_DAMAGED(player, 1))");
        // A button: Clear Wanted Level (third row).
        press(0x80); press(0x80);
        const int clears = g_calls["CLEAR_PLAYER_WANTED_LEVEL"];
        check(selected(g_menu) == "Clear Wanted Level", "Clear Wanted Level is the third row");
        press(0x4);
        ticks(2);
        check(g_calls["CLEAR_PLAYER_WANTED_LEVEL"] == clears + 1, "A on Clear Wanted Level calls it once");
        // The log names what was pressed and the calls it made, before they run; not the reads polled all the time.
        auto logged = [](const char *text) {
            for (const auto &l : g_logs)
                if (l.find(text) != std::string::npos) return true;
            return false;
        };
        check(logged("vimenu: menu opened"), "the log says the menu opened");
        check(logged("vimenu: select on \"God Mode\""), "the log names the row pressed");
        check(logged("vimenu: calls SET_ENTITY_CAN_BE_DAMAGED(1111, 2222, 0) every 500 ms"), "the log names the held call with its arguments");
        check(logged("vimenu: calls CLEAR_PLAYER_WANTED_LEVEL(1111, 2222)"), "the log names a one-off call");
        check(!logged("calls PLAYER_PED_ID") && !logged("calls GET_ENTITY_COORDS"), "the polled reads stay out of the log");
    }

    // The HUD: Show Coordinates (Classic Pages > Menu Settings) puts the position in larp's bottom-right panel.
    press(0x8); // back to Classic Pages
    found = false;
    for (int i = 0; i < 20 && !found; ++i) {
        if (selected(g_menu).rfind("Menu Settings", 0) == 0) found = true;
        else press(0x80);
    }
    check(found, "Menu Settings (classic) is on Classic Pages");
    if (found) {
        press(0x4);
        found = false;
        for (int i = 0; i < 10 && !found; ++i) {
            if (selected(g_menu) == "Show Coordinates") found = true;
            else press(0x80);
        }
        check(found, "Show Coordinates is on Menu Settings");
        press(0x4);
        for (int i = 0; i < 4; ++i) { Sleep(150); ticks(1); } // the HUD is sent at most four times a second
        std::printf("---- hud: %s\n", g_hud.c_str());
        check(g_hud.find("X -5457.2") != std::string::npos && g_hud.find("Y -7297.6") != std::string::npos,
              "the coordinates show in larp's bottom-right panel");
        std::string badh;
        check(fits(g_hud, g_hud_columns, &badh), "the HUD's rows fit");
        press(0x4); // off
        for (int i = 0; i < 4; ++i) { Sleep(150); ticks(1); }
        check(g_hud.empty(), "and go away when it is turned off");
        press(0x8);
    }
    press(0x8);

    // Async natives (they crash the game when a plugin calls them): refused by the channel's host, and the rows that
    // use them greyed out. Posted straight to the channel, as a page would:
    {
        wchar_t name[64];
        swprintf_s(name, L"Local\\VictoryTrainer.%lu", GetCurrentProcessId());
        HANDLE m = OpenFileMappingW(FILE_MAP_ALL_ACCESS, FALSE, name);
        auto *b = m ? static_cast<vx::tr::block *>(MapViewOfFile(m, FILE_MAP_ALL_ACCESS, 0, 0, 0)) : nullptr;
        check(b != nullptr, "the request channel is open to the pages");
        if (b) {
            vx::tr::slot *s = nullptr;
            for (auto &x : b->s)
                if (x.state.load() == vx::tr::FREE) { s = &x; break; }
            const uint64_t finalize = 0x7CB2C44217AD78A0ull;
            s->hash = finalize;
            s->argc = 3;
            s->arg[0] = 0x60043; s->arg[1] = 0; s->arg[2] = 0x85b7;
            s->text_arg = 0xFFFFFFFFu;
            s->repeat_ms = 0;
            s->error = 0;
            s->state.store(vx::tr::POSTED, std::memory_order_release);
            const size_t fin0 = g_script_calls.size();
            ticks(2);
            check(s->state.load() == vx::tr::DONE && g_script_calls.size() == fin0 + 1,
                  "_FINALIZE_APPEARANCE_REQUEST posted to the channel goes to larp's look wrapper");
            if (g_script_calls.size() == fin0 + 1) {
                const auto &c = g_script_calls.back();
                check(c.offset == 0xFFFFFF05u && c.argc == 13 && c.cells[0] == 0x60043 && c.cells[1] == 0 && c.cells[2] == 0xF80,
                      "... (0xFFFFFF05: the request, token 0, Task<Look> 0xF80 in the native's third cell)");
            }
            check(!g_hashes.count(finalize), "... and never reaches the game as a native");
            s->state.store(vx::tr::FREE, std::memory_order_release);

            // The ped outfit native goes to larp's outfit wrapper: ped (2), outfit, token 0, Task<Look> in the 5th cell.
            const uint64_t outfit = 0x0D705C30D6E46F42ull;
            s->hash = outfit;
            s->argc = 5;
            s->arg[0] = 0x1111; s->arg[1] = 0x2222; s->arg[2] = 0x8F3A2B1Cull; s->arg[3] = 0; s->arg[4] = 34231;
            s->error = 0;
            s->state.store(vx::tr::POSTED, std::memory_order_release);
            const size_t out0 = g_script_calls.size();
            ticks(2);
            check(s->state.load() == vx::tr::DONE && g_script_calls.size() == out0 + 1,
                  "the ped outfit native posted to the channel goes to larp's outfit wrapper");
            if (g_script_calls.size() == out0 + 1) {
                const auto &c = g_script_calls.back();
                check(c.offset == 0xFFFFFF07u && c.argc == 13 && c.cells[0] == 0x1111 && c.cells[1] == 0x2222 &&
                          c.cells[2] == 0x8F3A2B1Cull && c.cells[3] == 0 && c.cells[4] == 0xF80,
                      "... (0xFFFFFF07: the ped, the outfit, token 0, Task<Look> 0xF80 in the native's fifth cell)");
            }
            check(!g_hashes.count(outfit), "... and never reaches the game as a native");
            s->state.store(vx::tr::FREE, std::memory_order_release);

            // VI_GIVE_ITEM_TO_PED_ASYNC goes to larp's give wrapper: ped (2), request (6), token 0, Task<Look> 10th.
            const uint64_t givew = 0xF6B90B9A3B4F8493ull;
            s->hash = givew;
            s->argc = 10;
            for (int i = 0; i < 10; ++i) s->arg[i] = 0x100 + i;
            s->error = 0;
            s->state.store(vx::tr::POSTED, std::memory_order_release);
            const size_t give0 = g_script_calls.size();
            ticks(2);
            check(s->state.load() == vx::tr::DONE && g_script_calls.size() == give0 + 1,
                  "the give-weapon native posted to the channel goes to larp's give wrapper");
            if (g_script_calls.size() == give0 + 1) {
                const auto &c = g_script_calls.back();
                bool cells = c.offset == 0xFFFFFF08u && c.argc == 13 && c.cells[8] == 0 && c.cells[9] == 0xF80;
                for (int i = 0; i < 8; ++i) cells = cells && c.cells[i] == 0x100u + i;
                check(cells, "... (0xFFFFFF08: the ped, the request, token 0, Task<Look> 0xF80 in the native's tenth cell)");
            }
            check(!g_hashes.count(givew), "... and never reaches the game as a native");
            s->state.store(vx::tr::FREE, std::memory_order_release);

            // Creations go to the game's own wrappers through larp's script_call, never to the native.
            auto post = [&](uint64_t hash, const std::vector<uint64_t> &a) {
                vx::tr::slot *x = nullptr;
                for (auto &y : b->s)
                    if (y.state.load() == vx::tr::FREE) { x = &y; break; }
                x->hash = hash;
                x->argc = static_cast<uint32_t>(a.size());
                for (size_t i = 0; i < a.size(); ++i) x->arg[i] = a[i];
                x->text_arg = 0xFFFFFFFFu;
                x->repeat_ms = 0;
                x->error = 0;
                std::memset(x->ret, 0, sizeof(x->ret));
                x->state.store(vx::tr::POSTED, std::memory_order_release);
                ticks(4);
                return x;
            };
            const uint64_t vehicle = 0xE964952958DEF7B3ull, object = 0xB5D931480F975EE7ull, weapon = 0xF6B90B9A3B4F8493ull;
            const uint64_t model = 0x6B13B6B43F959856ull, xy = f32(-5457.2f) | (f32(-7297.6f) << 32), z = f32(6.7f), hd = f32(90.0f);
            // The trainer page's request (vehicle_request), its own flags, then context 0 and "call site" 2810.
            std::vector<uint64_t> req = {model, 0, 0, 0xFFFFFFFFull << 32, xy, z, hd, 0x0001010000000000ull, 0x0000000101000000ull, 0, 0xBF80000000000000ull, 0, 0, 2810};
            size_t calls0 = g_script_calls.size();
            vx::tr::slot *v = post(vehicle, req);
            check(v->state.load() == vx::tr::DONE, "_CREATE_VEHICLE_ASYNC posted to the channel is done through larp's script_call");
            check(!g_hashes.count(vehicle), "... and the native itself never reaches the game");
            if (g_script_calls.size() == calls0 + 1) {
                const auto &c = g_script_calls.back();
                check(c.program == 0x48391B87u && c.offset == 0xFFFFFF01u && c.argc == 13, "... as larp's vehicle wrapper in program 0x48391B87, 13 cells");
                const uint64_t want[13] = {model, 0, 0, 0xFFFFFFFFull << 32, xy, z, hd, 1ull << 16, 1ull << 40, 0, 0xBF800000ull << 32, 0, 0};
                check(std::memcmp(c.cells.data(), want, sizeof(want)) == 0, "... its cells as chiev-vi's (model, -1, position, heading, flags, -1.0, no token)");
                check(v->ret[0] == c.task && c.pin != 0, "... the task comes back to the page and is held");
                finish_task(c.task);
                const size_t unpins0 = g_unpins.size();
                wait_real(5600);
                check(g_unpins.size() == unpins0 + 1 && g_unpins.back() == c.pin, "... and let go some seconds after it made the vehicle");
            } else {
                check(false, "... one script_call made");
            }
            v->state.store(vx::tr::FREE, std::memory_order_release);

            // A police car (a population set at +0x08, its entry at +0x3C): both reach the wrapper's cells.
            std::vector<uint64_t> styled = req;
            styled[1] = 0xE7E465F8ull;
            styled[7] = (styled[7] & 0xFFFFFFFFull) | (3ull << 32);
            calls0 = g_script_calls.size();
            v = post(vehicle, styled);
            if (g_script_calls.size() == calls0 + 1) {
                const auto &c = g_script_calls.back();
                check(c.cells[1] == 0xE7E465F8ull && c.cells[7] == ((1ull << 16) | (3ull << 32)) && c.cells[0] == model,
                      "a styled vehicle keeps its population set (+0x08) and entry (+0x3C) in the wrapper's cells");
                finish_task(c.task);
                wait_real(5600);
            } else {
                check(false, "a styled vehicle makes one script_call");
            }
            v->state.store(vx::tr::FREE, std::memory_order_release);

            vx::tr::slot *o = post(object, {model, xy, z, 1, 1, 0, 0, 1, 0, 0, 1443});
            check(o->state.load() == vx::tr::DONE && !g_hashes.count(object), "_CREATE_OBJECT_ASYNC is done through script_call, not the native");
            if (!g_script_calls.empty()) {
                const auto &c = g_script_calls.back();
                const uint64_t want[10] = {model, xy, z, 0, 0, 0, 0, 0, 0, 0};
                check(c.offset == 0x1BE38u && c.argc == 10 && std::memcmp(c.cells.data(), want, sizeof(want)) == 0,
                      "... as native.func_01BE38(model, position, all else 0), as chiev-vi");
            }
            o->state.store(vx::tr::FREE, std::memory_order_release);

            // Finished at once with nothing made (an engine gate): tried again, the refused tasks let go.
            g_turn_down = 2;
            calls0 = g_script_calls.size();
            size_t unpins1 = g_unpins.size();
            v = post(vehicle, req);
            ticks(4);
            check(v->state.load() == vx::tr::DONE && g_script_calls.size() == calls0 + 3 && g_unpins.size() == unpins1 + 2,
                  "a creation turned down at once is tried again (3 calls, the 2 turned-down tasks let go)");
            v->state.store(vx::tr::FREE, std::memory_order_release);
            g_turn_down = 6;
            calls0 = g_script_calls.size();
            unpins1 = g_unpins.size();
            v = post(vehicle, req);
            ticks(12);
            check(v->state.load() == vx::tr::FAILED && v->error == 7 && g_script_calls.size() == calls0 + 6 && g_unpins.size() == unpins1 + 6,
                  "... and given up after 6 (error 7, every task let go)");
            v->state.store(vx::tr::FREE, std::memory_order_release);
            g_turn_down = 0;

            // Single-weapon give: larp's give wrapper, never the native.
            calls0 = g_script_calls.size();
            vx::tr::slot *w = post(weapon, {0x1111, 0x2222, 0, 0, 0x9B877501u, 1, 0xE4DF46D500000000ull, 1, 0, 31726});
            check(w->state.load() == vx::tr::DONE && g_script_calls.size() == calls0 + 1 &&
                      g_script_calls.back().offset == 0xFFFFFF08u && !g_hashes.count(weapon),
                  "_GIVE_WEAPON goes to larp's give wrapper, never the native");
            w->state.store(vx::tr::FREE, std::memory_order_release);
            calls0 = g_script_calls.size();

            // An older larp (no script_call): the table is still taken, creations refused.
            check(set_larp(&g_larp_v1) == 1, "a version 1 larp table is still taken");
            v = post(vehicle, req);
            check(v->state.load() == vx::tr::FAILED && v->error == 5 && g_script_calls.size() == calls0 && !g_hashes.count(vehicle),
                  "... and with it a vehicle creation is refused, not called");
            v->state.store(vx::tr::FREE, std::memory_order_release);
            check(set_larp(&g_larp) == 1, "the version 2 table again");
            UnmapViewOfFile(b);
        }
        if (m) CloseHandle(m);
    }
    // Undress Me: create, capture the body, then finalize and apply through larp's look wrappers.
    {
        while (title(g_menu) != main_title && g_menu_shown) press(0x8);
        auto go = [](const char *label) {
            for (int i = 0; i < 40; ++i) {
                if (selected(g_menu).rfind(label, 0) == 0) return true;
                press(0x80);
            }
            return false;
        };
        bool there = go("Player Related Options");
        if (there) { press(0x4); there = go("Player Appearance"); }
        if (there) { press(0x4); there = go("Undress Me"); }
        check(there, "Player Related Options > Player Appearance > Undress Me is there");
        if (there) {
            const size_t calls0 = g_script_calls.size();
            press(0x4);
            for (int i = 0; i < 40 && g_script_calls.size() == calls0; ++i) { wait_real(100); ticks(2); }
            check(g_script_calls.size() == calls0 + 1 && g_script_calls.back().offset == 0xFFFFFF05u &&
                      g_script_calls.back().cells[0] == 0x60043 && g_script_calls.back().cells[2] == 0xF80,
                  "A on Undress Me finalizes the body look through the look wrapper (0xFFFFFF05)");
            if (g_script_calls.size() == calls0 + 1) {
                finish_task(g_script_calls.back().task);
                for (int i = 0; i < 40 && g_script_calls.size() == calls0 + 1; ++i) { wait_real(100); ticks(2); }
                check(g_script_calls.size() == calls0 + 2, "... then applies it (a second script call)");
                if (g_script_calls.size() == calls0 + 2) {
                    const auto &c = g_script_calls.back();
                    check(c.offset == 0xFFFFFF06u && c.argc == 13 && c.cells[0] == 0x1111 && c.cells[1] == 0x2222 && c.cells[2] == 0x60043 &&
                              c.cells[3] == 0 && c.cells[4] == 0xF80,
                          "... to you (0xFFFFFF06: your ped, the request, token 0, Task<Look> 0xF80)");
                    finish_task(c.task);
                    bool done = false;
                    for (int i = 0; i < 40 && !done; ++i) {
                        wait_real(100);
                        ticks(2);
                        for (const auto &l : g_logs) done |= l.find("vimenu: status: strip me: done") != std::string::npos;
                    }
                    check(done, "... and the status says done");
                }
            }
            check(!g_hashes.count(0x7CB2C44217AD78A0ull) && !g_hashes.count(0xCB938A84ADA7AA53ull), "the async appearance natives never reach the game directly");
        }
        while (title(g_menu) != main_title && g_menu_shown) press(0x8);
    }
    // Clothing picker (vi_clothes.hpp): opening Clothing reads, a few a tick, which listed pieces fit your model
    // (_0x8822848B713C385E) and then the slot of each that fits (_0xDD880D8F2B9452E2), keeps it in VIMenu-Clothing.ini,
    // lists the slots, and a piece pressed is put on: full look captured, _0x702229C7017811F7(request, item | variant << 32),
    // then finalize and apply through larp's look wrappers, with one "vimenu: clothing:" line.
    {
        while (title(g_menu) != main_title && g_menu_shown) press(0x8);
        auto go = [](const char *label) {
            for (int i = 0; i < 60; ++i) {
                if (selected(g_menu).rfind(label, 0) == 0) return true;
                press(0x80);
            }
            return false;
        };
        auto logged = [](const char *t) { for (const auto &l : g_logs) if (l.find(t) != std::string::npos) return true; return false; };
        check(g_fit_calls == 0 && g_slot_calls == 0, "no clothing reads before the Clothing page is opened");
        bool there = go("Player Related Options");
        if (there) { press(0x4); there = go("Player Appearance"); }
        if (there) { press(0x4); there = go("Clothing"); }
        if (there) press(0x4);
        check(there && (title(g_menu) == "CLOTHING" || title(g_menu) == "Clothing"), "Player Related Options > Player Appearance > Clothing opens");
        if (there && g_menu.find("No Clothing List In This Build") != std::string::npos) {
            std::printf("SKIP the Clothing picker: built without vi_clothing_data.hpp (game-derived, not in the public source)\n");
        } else if (there) {
            int most = 0;
            for (int i = 0; i < 6000 && g_menu.find("Hats (") == std::string::npos; ++i) {
                const int before = g_fit_calls + g_slot_calls;
                ticks(1);
                most = std::max(most, g_fit_calls + g_slot_calls - before);
            }
            show("Clothing, read");
            check(g_fit_calls > 0 && g_slot_calls == g_fit_calls, ("every listed piece asked once, then its slot (scan 2 lists them all) (" +
                  std::to_string(g_fit_calls) + " fit reads, " + std::to_string(g_fit_yes) + " fit, " + std::to_string(g_slot_calls) + " slot reads)").c_str());
            check(most <= 16, ("at most 16 reads a tick (" + std::to_string(most) + ")").c_str());
            const int fits = g_fit_yes;
            (void)fits;
            int hats = 0, shirts = 0, beards = 0;
            {
                const size_t h = g_menu.find("Hats ("), s = g_menu.find("Shirts ("), b = g_menu.find("Beards (");
                if (h != std::string::npos) hats = std::atoi(g_menu.c_str() + h + 6);
                if (s != std::string::npos) shirts = std::atoi(g_menu.c_str() + s + 8);
                if (b != std::string::npos) beards = std::atoi(g_menu.c_str() + b + 8);
            }
            check(hats > 0 && shirts > 0 && hats + shirts == g_fit_calls, ("the slots listed with their counts: Hats " + std::to_string(hats) + ", Shirts " +
                  std::to_string(shirts)).c_str());
            check(beards == 84, ("... and the 84 beards the catalog leaves out (" + std::to_string(beards) + ")").c_str());
            check(logged(("vimenu: clothing: read model FBF1DAE41545B75D: " + std::to_string(g_fit_calls) + " of " + std::to_string(g_fit_calls) +
                          " pieces listed, 84 beards added").c_str()),
                  "... and the read summed up in one log line");
            {
                std::string ini = argv[2];
                ini = ini.substr(0, ini.find_last_of("\\/") + 1) + "VIMenu-Clothing.ini";
                FILE *f = nullptr;
                std::string text;
                if (fopen_s(&f, ini.c_str(), "rb") == 0 && f) {
                    char b[4096];
                    size_t n;
                    while ((n = fread(b, 1, sizeof(b), f)) > 0) text.append(b, n);
                    fclose(f);
                }
                check(text.find("[Model FBF1DAE41545B75D]") != std::string::npos && text.find("Items=") != std::string::npos,
                      "... and kept in VIMenu-Clothing.ini next to the menu");
                check(logged("vimenu: clothing: slots 1-3 of 3: Hats ") && logged(", Beards 84, Shirts "), "... the slots logged with their counts");
            }
            const int reads0 = g_fit_calls;
            press(0x8);
            press(0x4); // Clothing again: same model, nothing read again
            wait_real(600);
            check(g_fit_calls == reads0, "opened again as the same character: nothing read again");
            there = go("Hats (");
            if (there) { press(0x4); there = go("Wear 1."); }
            check(there, "Clothing > Hats > Wear 1. ... is there");
            if (there) {
                const size_t adds0 = g_adds.size(), calls0 = g_script_calls.size();
                press(0x4);
                for (int i = 0; i < 40 && g_script_calls.size() == calls0; ++i) { wait_real(100); ticks(2); }
                bool key_ok = false;
                if (g_adds.size() == adds0 + 1) {
                    const auto &a = g_adds.back();
                    const uint64_t key = a.args.size() == 2 ? a.args[1] : 0;
                    const uint32_t item = static_cast<uint32_t>(key), variant = static_cast<uint32_t>(key >> 32);
                    // A piece the model has: its own variant; one it does not: the base variant (scan 2).
                    const uint32_t want = item % 3 == 0 ? (0x7A000000u | (item & 0xFFFF)) : 0x44E21C90u;
                    key_ok = a.args.size() == 2 && a.args[0] == 0x60043 && (item & 1) && variant == want && a.script_calls_before == calls0;
                }
                check(key_ok, "A on a hat: _0x702229C7017811F7(request, hat | its variant for your model (else base) << 32), before the finalize");
                check(g_script_calls.size() == calls0 + 1 && g_script_calls.back().offset == 0xFFFFFF05u && g_script_calls.back().cells[0] == 0x60043,
                      "... then the look finalized through the look wrapper (0xFFFFFF05)");
                if (g_script_calls.size() == calls0 + 1) {
                    finish_task(g_script_calls.back().task);
                    for (int i = 0; i < 40 && g_script_calls.size() == calls0 + 1; ++i) { wait_real(100); ticks(2); }
                    check(g_script_calls.size() == calls0 + 2 && g_script_calls.back().offset == 0xFFFFFF06u && g_script_calls.back().cells[0] == 0x1111,
                          "... and applied to you (0xFFFFFF06)");
                    if (g_script_calls.size() == calls0 + 2) finish_task(g_script_calls.back().task);
                    bool done = false;
                    for (int i = 0; i < 40 && !done; ++i) {
                        wait_real(100);
                        ticks(2);
                        for (const auto &l : g_logs)
                            done |= l.find("vimenu: clothing: wear Hats 1 (item ") != std::string::npos && l.find("_0x702229C7017811F7(60043, ") != std::string::npos &&
                                    l.find(") -> 1, finalize loaded -> done") != std::string::npos;
                    }
                    check(done, "... one 'vimenu: clothing: wear Hats 1 ...' line with the calls and answers, ending done");
                }
            }
        }
        while (title(g_menu) != main_title && g_menu_shown) press(0x8);
    }
    // Money & Cheats > Cheat Codes > Add Money ($250,000): the game's own money cheat (LB+RB, then U R D L U L D R) pressed
    // through larp's pad_press.
    {
        while (title(g_menu) != main_title && g_menu_shown) press(0x8);
        auto go = [](const char *label) {
            for (int i = 0; i < 40; ++i) {
                if (selected(g_menu).rfind(label, 0) == 0) return true;
                press(0x80);
            }
            return false;
        };
        bool there = go("Cheat Codes");
        if (there) { press(0x4); there = go("Add Money ($250,000)"); }
        check(there, "Cheat Codes > Add Money ($250,000) is there and on");
        if (there) {
            g_presses.clear();
            press(0x4);
            for (int i = 0; i < 60 && !(g_presses.size() > 2 && g_presses.back() == 0); ++i) wait_real(100);
            const uint32_t sh = 0x400 | 0x800;
            const std::vector<uint32_t> want = {0, sh, sh | 0x40, sh, sh | 0x200, sh, sh | 0x80, sh, sh | 0x100, sh,
                                                sh | 0x40, sh, sh | 0x100, sh, sh | 0x80, sh, sh | 0x200, sh, 0};
            std::vector<uint32_t> got = g_presses;
            if (!got.empty() && got.front() != 0) got.insert(got.begin(), 0);
            check(got == want, "... presses LB+RB, then U R D L U L D R, then lets go (larp pad_press)");
            if (got != want) {
                std::printf("  presses:");
                for (uint32_t b : g_presses) std::printf(" %x", b);
                std::printf("\n");
            }
            check(!g_menu_shown, "... with the menu closed");
            press(0x800 | 0x200); // open it again for the pages after
        }
        while (title(g_menu) != main_title && g_menu_shown) press(0x8);
    }
    // Money & Cheats (vi_money.hpp): Add Money gives currency_cash through larp's give wrapper and reads the balance
    // before and after; when it does not change it says a larp update is needed. World items are never called.
    {
        while (title(g_menu) != main_title && g_menu_shown) press(0x8);
        auto go = [](const char *label) {
            for (int i = 0; i < 60; ++i) {
                if (selected(g_menu).rfind(label, 0) == 0) return true;
                press(0x80);
            }
            return false;
        };
        auto logged = [](const char *t) { for (const auto &l : g_logs) if (l.find(t) != std::string::npos) return true; return false; };
        auto wait_log = [&](const char *t) { for (int i = 0; i < 60 && !logged(t); ++i) wait_real(100); return logged(t); };
        bool there = go("Money");
        if (there) { press(0x4); there = title(g_menu) == "MONEY" && go("Add Money"); }
        check(there, "Money > Add Money is there");
        if (!there) show("Money & Cheats > Add Money not reached");
        if (there) {
            // Experimental on (as here): Add Money sets the carried cash to the limit through the game's inventory code
            // (vi_wallet.hpp, the same path as Set Cash To, checked with the game image further down), never the cheat.
            const size_t calls0 = g_script_calls.size();
            const size_t logs0 = g_logs.size();
            press(0x4);
            check(wait_log("vimenu: money: Add Money: setting cash to $20000..."), "Add Money (Experimental) sets the carried cash to $20,000");
            bool ended = false;
            for (int i = 0; i < 60 && !ended; ++i) {
                for (size_t k = logs0; k < g_logs.size(); ++k)
                    ended |= g_logs[k].find("vimenu: money: Add Money: not done: ") != std::string::npos ||
                             g_logs[k].find("vimenu: money: Add Money: cash ") != std::string::npos;
                if (!ended) wait_real(100);
            }
            check(ended, "... and logs how it ended (without the game image: not available)");
            check(g_script_calls.size() == calls0, "... without running the game's $250,000 cash cheat");
            wait_real(300);
            // The pickups (cash piles, a money bag), dropping and selling: one greyed line on the Money page (the game adds
            // cash only in $250,000 runs, and world items need a larp update), and pressing it calls nothing.
            there = go("Pickups, Drop & Sell: Need A Larp Update");
            check(there, "Money: one line says the pickups, dropping and selling need a larp update");
            check(g_menu.find("Spawn Pickups") == std::string::npos, "... and no Spawn Pickups page of greyed rows");
            if (there) {
                const size_t piles0 = g_script_calls.size();
                press(0x4);
                wait_real(500);
                check(g_script_calls.size() == piles0, "... pressing it calls nothing (cash comes only in $250,000 runs: Add Money)");
            }
        }
        check(!g_hashes.count(0x369B62E9F091CA37ull), "VI_CREATE_WORLD_ITEM_ASYNC is never called");
        while (title(g_menu) != main_title && g_menu_shown) press(0x8);
    }
    // No Clip on the main menu: the player frozen without collision, then flown with the pad (larp's sticks, version 4)
    // while the menu is closed, the left stick, triggers and A kept from the game meanwhile.
    {
        while (title(g_menu) != main_title && g_menu_shown) press(0x8);
        auto go = [](const char *label) {
            for (int i = 0; i < 40; ++i) {
                if (selected(g_menu).rfind(label, 0) == 0) return true;
                press(0x80);
            }
            return false;
        };
        bool there = go("No Clip");
        check(there, "No Clip is on the main menu");
        if (!there) show("the main menu without No Clip");
        if (there) {
            const int freezes = g_calls["FREEZE_ENTITY_POSITION"], colls = g_calls["SET_ENTITY_COLLISION"];
            g_tid = 7; // the freeze runs under script thread 7
            press(0x4);
            ticks(4);
            check(g_calls["FREEZE_ENTITY_POSITION"] > freezes && g_last_args["FREEZE_ENTITY_POSITION"] == std::vector<uint64_t>{0x1111, 0x2222, 1},
                  "A on No Clip freezes the player (FREEZE_ENTITY_POSITION(player, 1))");
            check(g_calls["SET_ENTITY_COLLISION"] > colls && g_last_args["SET_ENTITY_COLLISION"] == std::vector<uint64_t>{0x1111, 0x2222, 0, 1, 0},
                  "... and takes away their collision (SET_ENTITY_COLLISION(player, 0, 1, 0))");
            check(right_of_selected(g_menu) == "[x]", "... and the row shows it on");
            for (int i = 0; i < 6 && g_menu_shown; ++i) press(0x8);
            check(!g_menu_shown, "B closes the menu to fly");
            ticks(4);
            g_holds.clear();
            const int moves = g_calls["SET_ENTITY_COORDS"];
            g_axes[3] = 1.0f; // left stick up: forward (the camera looks north here: rotation 0)
            g_axes[1] = 0.5f; // right trigger half way: up
            wait_real(500);
            g_axes[3] = 0.0f;
            g_axes[1] = 0.0f;
            ticks(4);
            check(g_calls["SET_ENTITY_COORDS"] > moves, "the left stick moves the player (SET_ENTITY_COORDS each tick)");
            if (g_calls["SET_ENTITY_COORDS"] > moves) {
                const auto &a = g_last_args["SET_ENTITY_COORDS"];
                const float y = as_f32(a[2] >> 32), z = as_f32(a[3]);
                check(a.size() == 9 && a[0] == 0x1111 && a[1] == 0x2222, "... the player, 9 arguments as the scripts pass");
                check(y > -7297.6f + 1.0f && z > 6.7f + 0.5f, ("... north and up from where they stood (y " + std::to_string(y) + ", z " + std::to_string(z) + ")").c_str());
            }
            check(!g_holds.empty() && g_holds.front() == std::make_pair(0x4u, 1u | 2u | 4u),
                  "while flying, A, both triggers and the left stick are kept from the game (larp pad_hold)");
            const int still = g_calls["SET_ENTITY_COORDS"];
            ticks(6);
            check(g_calls["SET_ENTITY_COORDS"] == still, "with the stick let go nothing moves");
            press(0x800 | 0x200); // open the menu again
            check(!g_holds.empty() && g_holds.back() == std::make_pair(0u, 0u), "opening the menu lets go of the hold (pad_hold(0, 0))");
            there = go("No Clip");
            if (there) {
                g_tid = 9; // ... and its off under script thread 9: the game keeps thread 7's entry
                press(0x4);
                ticks(4);
                check(g_last_args["FREEZE_ENTITY_POSITION"] == std::vector<uint64_t>{0x1111, 0x2222, 0} &&
                          g_last_args["SET_ENTITY_COLLISION"] == std::vector<uint64_t>{0x1111, 0x2222, 1, 1, 0},
                      "A again lets the player go (unfrozen, collision back)");
                check(right_of_selected(g_menu) == "[ ]", "... and the row shows it off");
                auto logged = [](const char *text) {
                    for (const auto &l : g_logs)
                        if (l.find(text) != std::string::npos) return true;
                    return false;
                };
                check(logged("FREEZE_ENTITY_POSITION(1111, 2222, 1) ran under script thread 7"), "the log says which script thread the freeze ran under");
                check(logged("FREEZE_ENTITY_POSITION(1111, 2222, 0) ran under script thread 9, but it was set under 7"),
                      "an off under another script thread is noticed");
                const int offs = g_calls["FREEZE_ENTITY_POSITION"];
                ticks(3);
                check(g_calls["FREEZE_ENTITY_POSITION"] == offs, "... and not repeated while thread 7 does not run the plugin");
                g_tid = 7;
                ticks(3);
                check(g_calls["FREEZE_ENTITY_POSITION"] == offs + 1 && g_last_args["FREEZE_ENTITY_POSITION"] == std::vector<uint64_t>{0x1111, 0x2222, 0},
                      "on thread 7's tick the off runs again, once (FREEZE_ENTITY_POSITION(player, 0))");
                check(logged("FREEZE_ENTITY_POSITION(1111, 2222, 0) run again under script thread 7, which set it: cleared everywhere it was set"),
                      "... and the log says it is cleared everywhere it was set");
                check(logged("SET_ENTITY_COLLISION(1111, 2222, 1, 1, 0) run again under script thread 7, which set it: cleared everywhere it was set"),
                      "the collision (kept per script too, set by 0) is given back the same way, with its own arguments");
                g_tid = 0;
            }
        }
        while (title(g_menu) != main_title && g_menu_shown) press(0x8);
    }
    // Player Related Options > Player Options: God Mode holds the damage flag and logs a read-back after on and off;
    // Freeze Player reads the frozen flag back; Fast Run asks for 1.15 (the game drops a rate above it); Commit Suicide
    // kills as the scripts do, reads IS_ENTITY_DEAD (the stub answers 0) and then forces it, each step in the log.
    {
        while (title(g_menu) != main_title && g_menu_shown) press(0x8);
        auto go = [](const char *label) {
            for (int i = 0; i < 60; ++i) {
                if (selected(g_menu).rfind(label, 0) == 0) return true;
                press(0x80);
            }
            return false;
        };
        auto logged = [](const char *text) {
            for (const auto &l : g_logs)
                if (l.find(text) != std::string::npos) return true;
            return false;
        };
        bool there = go("Player Related Options");
        if (there) { press(0x4); there = go("Player Options"); }
        if (there) press(0x4);
        check(there, "Player Related Options > Player Options opens");
        if (there && go("God Mode")) {
            press(0x4);
            wait_real(900);
            check(g_last_args["SET_ENTITY_CAN_BE_DAMAGED"] == std::vector<uint64_t>{0x1111, 0x2222, 0}, "God Mode: SET_ENTITY_CAN_BE_DAMAGED(player, 0)");
            check(logged("vimenu: check God Mode on: can be damaged 0, health 0, max health 0, script thread 0"), "... and a read-back after it in the log");
            press(0x4);
            wait_real(900);
            check(g_last_args["SET_ENTITY_CAN_BE_DAMAGED"] == std::vector<uint64_t>{0x1111, 0x2222, 1}, "God Mode off: SET_ENTITY_CAN_BE_DAMAGED(player, 1)");
            check(logged("vimenu: check God Mode off: can be damaged"), "... and its read-back");
        } else check(false, "God Mode is on Player Options");
        if (there && go("Freeze Player")) {
            press(0x4);
            press(0x4);
            wait_real(1500);
            check(g_last_args["FREEZE_ENTITY_POSITION"] == std::vector<uint64_t>{0x1111, 0x2222, 0}, "Freeze Player on and off: FREEZE_ENTITY_POSITION(player, 0) last");
            check(logged("vimenu: check Freeze Player off: entity frozen flag 0, script thread 0"), "... and a read-back after the off");
        } else check(false, "Freeze Player is on Player Options");
        if (there && go("Fast Run")) {
            press(0x4);
            ticks(4);
            const auto &a = g_last_args["SET_PED_MOVE_RATE_OVERRIDE"];
            check(a.size() == 3 && as_f32(a[2]) == 1.15f, "Fast Run asks for move rate 1.15, the most the game takes");
            wait_real(400);
            press(0x4);
            ticks(4);
            check(as_f32(g_last_args["SET_PED_MOVE_RATE_OVERRIDE"][2]) == 1.0f, "... and 1.0 again when off");
            check(logged("vimenu: check move rate 1.15 held: top speed on foot"), "... and the top speed with it in the log");
        } else check(false, "Fast Run is on Player Options");
        if (there && go("Commit Suicide")) {
            press(0x4);
            ticks(2);
            const auto &h = g_last_args["SET_ENTITY_HEALTH"];
            check(h == std::vector<uint64_t>{0x1111, 0x2222, 0, 0, 0, 1, 1}, "Commit Suicide: SET_ENTITY_HEALTH(player, 0, no killer, 1, 1), as the scripts kill");
            wait_real(3200);
            check(logged("vimenu: check suicide: IS_ENTITY_DEAD read 0 after the scripts' kill"), "... still alive (the stub): said in the log");
            check(g_last_args["SET_ENTITY_HEALTH"] == std::vector<uint64_t>{0x1111, 0x2222, 0, 0, 0, 0, 0}, "... then the health set without the protection check");
            check(logged("vimenu: check suicide (the forced kill): dead 0, health 0, can be damaged 0"), "... and the final read-back logged");
        } else check(false, "Commit Suicide is on Player Options");
        while (title(g_menu) != main_title && g_menu_shown) press(0x8);
    }
    // Super Jump (no Experimental needed since its natives are script-confirmed): pad X (the game's jump; A sprints)
    // with the menu closed reads where the player is, then lifts them by coordinates 8 m up over 500 ms, ahead along the
    // heading (90: -x) at their speed (7.5) + 2 m/s, with damage off; presses meanwhile are ignored; one log line per
    // jump once it lands; damage on again 3 s after the landing.
    {
        while (title(g_menu) != main_title && g_menu_shown) press(0x8);
        auto go = [](const char *label) {
            for (int i = 0; i < 60; ++i) {
                if (selected(g_menu).rfind(label, 0) == 0) return true;
                press(0x80);
            }
            return false;
        };
        auto logged = [](const char *text) {
            for (const auto &l : g_logs)
                if (l.find(text) != std::string::npos) return true;
            return false;
        };
        bool there = go("Misc Settings");
        if (there) { press(0x4); there = go("Experimental Features"); }
        const bool was_on = there && right_of_selected(g_menu) == "[x]";
        if (there && was_on) press(0x4);
        check(there && right_of_selected(g_menu) == "[ ]", "Experimental Features off for the Super Jump, Fast Run and vehicle look tests");
        while (title(g_menu) != main_title && g_menu_shown) press(0x8);
        there = there && go("Player Related Options");
        if (there) { press(0x4); there = go("Player Options"); }
        if (there) { press(0x4); there = go("Super Jump"); }
        if (there) press(0x4);
        check(there && right_of_selected(g_menu) == "[x]", "Super Jump on with Experimental off");
        check(logged("vimenu: Super Jump on"), "... said in the log");
        if (there) {
            for (int i = 0; i < 8 && g_menu_shown; ++i) press(0x8);
            g_echo = true;
            g_pos[0] = -5457.2f; g_pos[1] = -7297.6f; g_pos[2] = 6.7f;
            g_run_x = 0.0f;
            const int moves = g_calls["SET_ENTITY_COORDS"], kicks = g_calls["SET_ENTITY_VELOCITY"];
            press(0x4); // A sprints in the game: no jump
            wait_real(300);
            check(g_calls["SET_ENTITY_COORDS"] == moves && !logged("vimenu: super jump pressed"), "A (the game's sprint) does not jump");
            press(0x10); // X: jump
            press(0x10); // ... pressed again while going up: ignored, never restarted
            press(0x10);
            wait_real(900);
            const int m = g_calls["SET_ENTITY_COORDS"] - moves;
            check(m >= 3, ("X lifts the player tick after tick (" + std::to_string(m) + " SET_ENTITY_COORDS)").c_str());
            const auto &a = g_last_args["SET_ENTITY_COORDS"];
            const float x_ = a.size() == 9 ? as_f32(a[2]) : 0.0f, y_ = a.size() == 9 ? as_f32(a[2] >> 32) : 0.0f, z_ = a.size() == 9 ? as_f32(a[3]) : 0.0f;
            check(a.size() == 9 && a[0] == 0x1111 && a[1] == 0x2222 && z_ > 14.6f && z_ < 14.8f && x_ < -5461.8f && x_ > -5462.1f && y_ > -7297.7f && y_ < -7297.5f,
                  ("... to 8 m up and 4.75 m ahead along the heading (" + std::to_string(x_) + ", " + std::to_string(y_) + ", " + std::to_string(z_) + ")").c_str());
            const auto &v = g_last_args["SET_ENTITY_VELOCITY"];
            check(g_calls["SET_ENTITY_VELOCITY"] > kicks && v.size() == 4 && as_f32(v[3]) == 0.0f && as_f32(v[2]) < -9.4f && as_f32(v[2]) > -9.6f,
                  "... and at the top only the forward speed is left to carry the fall (SET_ENTITY_VELOCITY -9.5, 0 up)");
            check(g_last_args["SET_ENTITY_CAN_BE_DAMAGED"] == std::vector<uint64_t>{0x1111, 0x2222, 0}, "... with damage off for the landing");
            wait_real(1200);
            check(logged("vimenu: check super jump: from (-5457.2, -7297.6, 6.7) put 8 m up over 500 ms in "), "one log line per jump, once it lands: the start and the lift");
            check(logged("moves; read +8.0 m right after the lift, highest read +8.0 m; landed at (-5462.0, -7297.6, 14.7)"),
                  "... the height read right after the lift and the landing");
            check(logged("; 2 more presses ignored meanwhile"), "... and the presses while it went on, ignored");
            int presses = 0;
            for (const auto &l : g_logs) presses += l.find("vimenu: super jump pressed") != std::string::npos;
            check(presses == 1, "... one jump for the three presses");
            wait_real(3200);
            check(g_last_args["SET_ENTITY_CAN_BE_DAMAGED"] == std::vector<uint64_t>{0x1111, 0x2222, 1}, "damage on again 3 s after the landing");
            g_echo = false;
            press(0x800 | 0x200); // the menu again
            while (title(g_menu) != main_title && g_menu_shown) press(0x8);
            there = go("Player Related Options");
            if (there) { press(0x4); there = go("Player Options"); }
            if (there) { press(0x4); there = go("Super Jump"); }
            if (there) press(0x4);
            check(there && right_of_selected(g_menu) == "[ ]", "Super Jump off");
        }
        while (title(g_menu) != main_title && g_menu_shown) press(0x8);
    // Fast Run: while the player runs on foot (speed 7.5, moving 0.75 m along -x a tick), every second tick they are put
    // ahead by coordinates (at most 0.75 m more than their own running), none while a pad menu holds the input, none
    // once they stall against something or stop, and one log line per run.
    {
        while (title(g_menu) != main_title && g_menu_shown) press(0x8);
        auto go = [](const char *label) {
            for (int i = 0; i < 60; ++i) {
                if (selected(g_menu).rfind(label, 0) == 0) return true;
                press(0x80);
            }
            return false;
        };
        auto logged = [](const char *text) {
            for (const auto &l : g_logs)
                if (l.find(text) != std::string::npos) return true;
            return false;
        };
        bool there = go("Player Related Options");
        if (there) { press(0x4); there = go("Player Options"); }
        if (there) { press(0x4); there = go("Fast Run"); }
        if (there) press(0x4);
        check(there && right_of_selected(g_menu) == "[x]", "Fast Run on");
        if (there) {
            g_echo = true;
            g_pos[0] = -5457.2f; g_pos[1] = -7297.6f; g_pos[2] = 6.7f;
            g_run_x = -0.75f;
            g_speed = 7.5f;
            const int open_moves = g_calls["SET_ENTITY_COORDS"];
            wait_real(400);
            check(g_calls["SET_ENTITY_COORDS"] == open_moves, "no push while a pad menu is open (it keeps the input from the game)");
            for (int i = 0; i < 8 && g_menu_shown; ++i) press(0x8);
            const int moves = g_calls["SET_ENTITY_COORDS"];
            const long f0 = g_frames;
            const float x0 = g_pos[0];
            wait_real(1500);
            const int pushes = g_calls["SET_ENTITY_COORDS"] - moves;
            const float own = (g_frames - f0) * 0.75f, went = x0 - g_pos[0];
            check(pushes >= 4, ("running with the menu closed: put ahead every second tick (" + std::to_string(pushes) + " SET_ENTITY_COORDS)").c_str());
            const auto &a = g_last_args["SET_ENTITY_COORDS"];
            const float y_ = a.size() == 9 ? as_f32(a[2] >> 32) : 0.0f, z_ = a.size() == 9 ? as_f32(a[3]) : 0.0f;
            check(a.size() == 9 && a[0] == 0x1111 && a[1] == 0x2222 && y_ > -7297.7f && y_ < -7297.5f && z_ == 6.7f,
                  ("... the player, along their own step (-x), z kept on flat ground (" + std::to_string(y_) + ", " + std::to_string(z_) + ")").c_str());
            check(went > own + 2.0f, ("... ahead of their own running (" + std::to_string(went) + " m against " + std::to_string(own) + " m of their own)").c_str());
            g_run_x = 0.0f; // into a wall: the speed still reads 7.5, they no longer move
            wait_real(300);
            const int stuck = g_calls["SET_ENTITY_COORDS"];
            wait_real(600);
            check(g_calls["SET_ENTITY_COORDS"] == stuck, "no push once their own step stalls (a wall)");
            g_speed = 0.5f; // stopped
            wait_real(1000);
            check(logged("vimenu: check fast run: ") && logged("of it pushed; own speed read up to 7.5 m/s"),
                  "one log line per run: start, end, metres pushed and their own top speed");
            g_speed = 7.5f;
            g_echo = false;
            press(0x800 | 0x200);
            while (title(g_menu) != main_title && g_menu_shown) press(0x8);
            there = go("Player Related Options");
            if (there) { press(0x4); there = go("Player Options"); }
            if (there) { press(0x4); there = go("Fast Run"); }
            if (there) press(0x4);
            check(there && right_of_selected(g_menu) == "[ ]", "Fast Run off");
        }
        g_echo = false;
        g_run_x = 0.0f;
        g_speed = 7.5f;
        while (title(g_menu) != main_title && g_menu_shown) press(0x8);
    // Vehicle looks (Experimental off): paint and neon are the game's recipes, added straight with
    // 0xF8D9720AB9633C40(vehicle, hash) as the scripts do, never gated on 0x2A3EF9B7C56C783A; a second colour takes the
    // first off; the neon switch is SUPPRESS_NEONS_ON_VEHICLE 0 for on, 1 for off; each action logged with a read-back:
    // the recipe's category (0xAC7E989CA0303B7A) and, from 0.5 s on, what the vehicle has in it (0x5F92584040AFFA8B).
    {
        while (title(g_menu) != main_title && g_menu_shown) press(0x8);
        auto go = [](const char *label) {
            for (int i = 0; i < 60; ++i) {
                if (selected(g_menu).rfind(label, 0) == 0) return true;
                press(0x80);
            }
            return false;
        };
        auto logged = [](const char *text) {
            for (const auto &l : g_logs)
                if (l.find(text) != std::string::npos) return true;
            return false;
        };
        auto joaat = [](const char *s) {
            uint32_t h = 0;
            for (; *s; ++s) { const char c = *s >= 'A' && *s <= 'Z' ? *s + 32 : *s; h += static_cast<uint8_t>(c); h += h << 10; h ^= h >> 6; }
            h += h << 3; h ^= h >> 11; h += h << 15;
            return h;
        };
        g_in_car = true;
        wait_real(800);
        bool there = go("Vehicle Related Options");
        if (there) { press(0x4); there = go("Vehicle Options"); }
        if (there) { press(0x4); there = go("Colours"); }
        if (there) { press(0x4); there = go("Primary Colour"); }
        check(there, "Vehicle Related Options > Vehicle Options > Colours > Primary Colour is there");
        if (there) {
            const int avail0 = g_calls["_IS_RECIPE_AVAILABLE_FOR_VEHICLE"];
            press(0x200); // right: the first paint
            wait_real(400);
            const uint64_t black = joaat("EXTERIOR_PAINT1_COLOUR_BLACK"), blue = joaat("EXTERIOR_PAINT1_COLOUR_BLUE_SILVER");
            check(g_last_args["_ADD_VEHICLE_RECIPE"] == std::vector<uint64_t>{0x3333, 0x4444, black},
                  "a paint is added straight: _ADD_VEHICLE_RECIPE(vehicle, joaat(EXTERIOR_PAINT1_COLOUR_BLACK)), Experimental off");
            check(g_calls["_IS_RECIPE_AVAILABLE_FOR_VEHICLE"] <= avail0 + 1 && g_calls["_ADD_VEHICLE_RECIPE"] >= 1,
                  "... not gated on 0x2A3EF9B7C56C783A (asked once after, for the log only)");
            wait_real(1600);
            check(logged("vimenu: vehicle look: _ADD_VEHICLE_RECIPE(vehicle, EXTERIOR_PAINT1_COLOUR_BLACK (") &&
                      logged("; read back: category 00000077, fits this model (0x2A3EF9B7C56C783A) 0; in category after ") &&
                      logged(" ms: EXTERIOR_PAINT1_COLOUR_BLACK (") &&
                      logged("): TOOK: the vehicle has it"),
                  "... and the log names it with its category and what the vehicle has in it once the game's queue ran");
            check(g_last_args["_GET_VEHICLE_RECIPE_IN_CATEGORY"] == std::vector<uint64_t>{0x3333, 0x4444, 0x77},
                  "... read as the scripts do: 0x5F92584040AFFA8B(vehicle, category)");
            press(0x200); // the next paint
            wait_real(800);
            check(g_last_args["_REMOVE_VEHICLE_RECIPE"] == std::vector<uint64_t>{0x3333, 0x4444, black} &&
                      g_last_args["_ADD_VEHICLE_RECIPE"] == std::vector<uint64_t>{0x3333, 0x4444, blue} && blue > 0x7FFFFFFFull,
                  "a second paint takes the first off and adds its own, the high-bit hash zero-extended in one slot");
            press(0x8);
        }
        while (title(g_menu) != "VEHICLE OPTIONS" && title(g_menu).find("VEHICLE OPTIONS") == std::string::npos && g_menu_shown && title(g_menu) != main_title) press(0x8);
        there = go("Neon Lights");
        if (there) { press(0x4); there = go("Neon Lights"); }
        check(there && title(g_menu).find("NEON") != std::string::npos, "Neon Lights page > Neon Lights row is there");
        if (there) {
            press(0x4);
            wait_real(800);
            check(g_last_args["SUPPRESS_NEONS_ON_VEHICLE"] == std::vector<uint64_t>{0x3333, 0x4444, 0}, "Neon Lights on: SUPPRESS_NEONS_ON_VEHICLE(vehicle, 0), not suppressed");
            check(g_last_args["_ADD_VEHICLE_RECIPE"] == std::vector<uint64_t>{0x3333, 0x4444, joaat("EXTERIOR_NEON_COLORMATCH_SINGLE_BLUE")},
                  "... and a neon colour recipe added");
            check(logged("vimenu: vehicle look: Neon Lights on: SUPPRESS_NEONS_ON_VEHICLE(vehicle, 0)"), "... logged");
            const int sup = g_calls["SUPPRESS_NEONS_ON_VEHICLE"];
            wait_real(3500);
            check(g_calls["SUPPRESS_NEONS_ON_VEHICLE"] == sup, "... fired once, not held");
            press(0x4);
            wait_real(800);
            check(g_last_args["SUPPRESS_NEONS_ON_VEHICLE"] == std::vector<uint64_t>{0x3333, 0x4444, 1} &&
                      g_last_args["_REMOVE_VEHICLE_RECIPE"] == std::vector<uint64_t>{0x3333, 0x4444, joaat("EXTERIOR_NEON_COLORMATCH_SINGLE_BLUE")},
                  "Neon Lights off: SUPPRESS_NEONS_ON_VEHICLE(vehicle, 1) and the neon recipe taken off");
        }
        while (title(g_menu) != main_title && g_menu_shown) press(0x8);
        g_in_car = false;
        wait_real(800);
        // Back as it was (the later tests count on it).
        there = was_on && go("Misc Settings");
        if (there) { press(0x4); there = go("Experimental Features"); }
        if (there && right_of_selected(g_menu) == "[ ]") press(0x4);
        while (title(g_menu) != main_title && g_menu_shown) press(0x8);
    }
    }
    }
    // Emotes (vimenu_anims.txt = asi/test/anims_fixture.txt, vimenu_emote_names.txt = asi/test/emote_names_fixture.txt):
    // Every Animation by the '@' parts of the names, a dictionary's clips by their plain names, and one played
    // (Experimental on): the dictionary requested, then PLAY_ENTITY_SCRIPTED_ANIM with the dictionary and clip hashes in
    // its parameter block. Categories by plain name, and the game's files by keyword under By Animation File.
    {
        while (title(g_menu) != main_title && g_menu_shown) press(0x8);
        auto go = [](const char *label) {
            for (int i = 0; i < 60; ++i) {
                if (selected(g_menu).rfind(label, 0) == 0) return true;
                press(0x80);
            }
            return false;
        };
        auto joaat = [](const char *s) {
            uint32_t h = 0;
            for (; *s; ++s) { h += static_cast<uint8_t>(*s); h += h << 10; h ^= h >> 6; }
            h += h << 3; h ^= h >> 11; h += h << 15;
            return h;
        };
        bool there = go("Misc Settings");
        if (there) { press(0x4); there = go("Experimental Features"); }
        const bool was_on = there && right_of_selected(g_menu) == "[x]";
        if (there && !was_on) press(0x4);
        check(there && right_of_selected(g_menu) == "[x]", "Misc Settings > Experimental Features on for the Emotes test");
        while (title(g_menu) != main_title && g_menu_shown) press(0x8);
        there = go("Emotes");
        check(there, "Emotes is on the main menu");
        if (there) {
            press(0x4);
            check(g_menu.find("Cancel Emote") != std::string::npos && g_menu.find("Every Animation") != std::string::npos &&
                      g_menu.find("Categories") != std::string::npos && g_menu.find("Search") != std::string::npos,
                  "it shows Cancel Emote, Search, Categories and Every Animation");
            there = go("Every Animation");
            if (there) press(0x4);
            check(there && title(g_menu).find("EVERY ANIMATION") != std::string::npos, "Every Animation opens");
            check(g_menu.find("ambient@scenari") != std::string::npos && g_menu.find("dance@rock@med") != std::string::npos &&
                      g_menu.find("gameplay@gestures@amb@jason@standing") != std::string::npos &&
                      g_menu.find("(name not known)") != std::string::npos,
                  "... with the name parts joined where there is one way on, and the hash-only dictionaries apart");
            show("Every Animation");
            there = go("gameplay@gestures@amb@jason@standing");
            if (there) press(0x4);
            check(there && g_menu.find("Middle Finger (Aggressive, Jason)") != std::string::npos &&
                      g_menu.find("Dismiss (Angry, Jason)") != std::string::npos,
                  "a dictionary with nothing under it opens its clips, by their plain names");
            there = go("Middle Finger");
            check(there && g_menu.find("aggro_agg_midfinger_fronthigh_r_001") != std::string::npos &&
                      g_menu.find("gestures@amb@jason@standing", g_menu.find("aggro_agg_midfinger")) != std::string::npos,
                  "... the game's names in the description");
            if (there) {
                const int req = g_calls["REQUEST_ANIM_DICT"], plays = g_calls["PLAY_ENTITY_SCRIPTED_ANIM"];
                press(0x4);
                wait_real(500);
                const uint32_t d = joaat("gameplay@gestures@amb@jason@standing"), c = joaat("aggro_agg_midfinger_fronthigh_r_001");
                check(g_calls["REQUEST_ANIM_DICT"] > req && g_last_args["REQUEST_ANIM_DICT"] == std::vector<uint64_t>{d},
                      "A on a clip requests its dictionary (REQUEST_ANIM_DICT(joaat of the name))");
                const auto &a = g_last_args["PLAY_ENTITY_SCRIPTED_ANIM"];
                bool block = false;
                if (g_calls["PLAY_ENTITY_SCRIPTED_ANIM"] > plays && a.size() == 3 && a[0] == 0x1111 && a[1] == 0x2222 && a[2]) {
                    const auto *p = reinterpret_cast<const uint32_t *>(a[2]);
                    block = p[2] == d && p[3] == c;
                }
                check(block, "... then plays it on the player (PLAY_ENTITY_SCRIPTED_ANIM(player, block with the two hashes))");
            }
            while (title(g_menu) != main_title && g_menu_shown) press(0x8);
            there = go("Emotes");
            if (there) { press(0x4); there = go("Recently Played"); }
            if (there) press(0x4);
            check(there && g_menu.find("Middle Finger (Aggressive, Jason)") != std::string::npos, "Recently Played lists it by name");
            while (title(g_menu) != main_title && g_menu_shown) press(0x8);
            there = go("Emotes");
            if (there) { press(0x4); there = go("Categories"); }
            if (there) { press(0x4); there = go("Dancing"); }
            if (there) press(0x4);
            check(there && g_menu.find("Lean On Bar, Dance Rock (Female)") != std::string::npos &&
                      g_menu.find("Lean On Bar, Dance Rock (Male)") != std::string::npos,
                  "Categories > Dancing lists the dances by name");
            show("Categories > Dancing");
            if (there) press(0x8);
            there = there && go("By Animation File");
            if (there) { press(0x4); there = go("Dances"); }
            if (there) press(0x4);
            check(there && g_menu.find("female_a@average@base") != std::string::npos,
                  "Categories > By Animation File > Dances lists the dance dictionaries");
        }
        while (title(g_menu) != main_title && g_menu_shown) press(0x8);
        // Back as it was (the later tests count on it).
        there = !was_on && go("Misc Settings");
        if (there) { press(0x4); there = go("Experimental Features"); }
        if (there && right_of_selected(g_menu) == "[x]") press(0x4);
        while (title(g_menu) != main_title && g_menu_shown) press(0x8);
    }
    // Ped Models > All People & Animals: the groups with their counts, then a group's people by name.
    {
        while (title(g_menu) != main_title && g_menu_shown) press(0x8);
        auto go = [](const char *label) {
            for (int i = 0; i < 60; ++i) {
                if (selected(g_menu).rfind(label, 0) == 0) return true;
                press(0x80);
            }
            return false;
        };
        bool there = go("Player Related Options");
        if (there) { press(0x4); there = go("Ped Models"); }
        if (there) { press(0x4); there = go("All People & Animals (847)"); }
        check(there, "Ped Models > All People & Animals (847) is there");
        if (there) {
            press(0x4);
            check(title(g_menu).find("ALL PEOPLE & ANIMALS") != std::string::npos, "it opens the groups page");
            check(g_menu.find("Story: Jason & Lucia (2)") != std::string::npos && g_menu.find("Cutscene Characters: Men (73)") != std::string::npos &&
                      g_menu.find("Cutscene Characters: Women (41)") != std::string::npos &&
                      g_menu.find("Mission & Encounter People: Women (115)") != std::string::npos && g_menu.find("Becomes Them") != std::string::npos,
                  "the groups show with their counts (2 story, 73 cutscene men, 41 cutscene women, 115 mission women), Become mode first");
            there = go("Cutscene Characters (Not Sorted) (91)");
            if (there) {
                press(0x4);
                check(g_menu.find("Abel") != std::string::npos && g_menu.find("Alex") != std::string::npos,
                      "Cutscene Characters (Not Sorted) lists people by name (Abel, Alex ...)");
                go("Abel"); // past the status row a finished job leaves on top
                check(g_menu.find("cs_abel") != std::string::npos, "the selected one's description names its model (cs_abel)");
                std::string bad;
                check(fits(g_menu, g_menu_columns, &bad), ("the list's rows fit " + bad).c_str());
                // A on Abel: model loaded, then the game's ped wrapper through larp; once the task holds the person,
                // the player switch on them (2026-12-06 in game: the creation was never posted, find() missed it).
                bool on_abel = go("Abel");
                check(on_abel, "Abel is a row");
                const size_t calls0 = g_script_calls.size();
                press(0x4);
                for (int i = 0; i < 12 && g_script_calls.size() == calls0; ++i) { wait_real(250); ticks(2); }
                check(g_script_calls.size() == calls0 + 1, "A on a person asks larp's script_call once (the game's ped wrapper)");
                if (g_script_calls.size() == calls0 + 1) {
                    const auto c = g_script_calls.back();
                    check(c.program == 0x48391B87u && c.offset == 0x18247u && c.argc == 13 && c.cells[0] == 0xF9B2513AFA3DB54Cull,
                          "... native.func_018247, 13 cells, Abel's model key first (0xF9B2513AFA3DB54C)");
                    finish_task(c.task);
                    const size_t sw0 = g_switches.size();
                    for (int i = 0; i < 12 && g_switches.size() == sw0; ++i) { wait_real(100); ticks(2); }
                    const std::vector<uint64_t> want_sw = {0, 0xAAAA, 0xBBBB, 0, 1, 0};
                    check(g_switches.size() == sw0 + 1 && g_switches.back() == want_sw && g_script_calls.size() == calls0 + 1,
                          "... and once the game made them, the game's own switch: CHANGE_PLAYER_PED(player, that person, 0, 1, 0)");
                    for (int i = 0; i < 6; ++i) { wait_real(100); ticks(2); }
                    bool told = false;
                    for (const auto &l : g_logs) told |= l.find("vimenu: status: you are Abel now") != std::string::npos;
                    check(told, "... and the Status row says you are Abel now");
                }
            } else {
                check(false, "Cutscene Characters (Not Sorted) (91) is on the groups page");
            }
        }
        // Become Nearest Person: around you the game answers you, so it is asked again beside you; the switch goes to
        // the other person (2026-12-06 in game: nothing happened, the answer was you).
        while (title(g_menu) != main_title && g_menu_shown) press(0x8);
        there = go("Player Related Options");
        if (there) { press(0x4); there = go("Ped Models"); }
        if (there) { press(0x4); there = go("Become Nearest Person"); }
        check(there, "Ped Models > Become Nearest Person is there");
        if (there) {
            const int asked0 = g_calls["GET_CLOSEST_PED"];
            const size_t sw0 = g_switches.size();
            press(0x4);
            for (int i = 0; i < 12 && g_switches.size() == sw0; ++i) ticks(2);
            check(g_calls["GET_CLOSEST_PED"] == asked0 + 2, "it asks GET_CLOSEST_PED again when the answer is you (2 asks)");
            const std::vector<uint64_t> want_sw = {0, 0xCCCC, 0xDDDD, 0, 1, 0};
            check(g_switches.size() == sw0 + 1 && g_switches.back() == want_sw,
                  "... and switches to the other person, not you (CHANGE_PLAYER_PED)");
            ticks(4);
            bool logged_status = false;
            for (const auto &l : g_logs) logged_status |= l.find("vimenu: status:") != std::string::npos;
            check(logged_status, "the Status row's results go to the log too");
        }
        while (title(g_menu) != main_title && g_menu_shown) press(0x8);
    }

    // ViceHook's ideas (MIT), on our own natives and chains: Player Options > Bring The Other Character Here / Go To The
    // Other Character (VI_GET_SECONDARY_PLAYER_PED, then SET_ENTITY_COORDS; Go To not while they are parked off the map),
    // Weapon Options > Explosive Bullets (IS_PED_SHOOTING, GET_ENTITY_PLAYER_IS_FREE_AIMING_AT, GET_ENTITY_COORDS,
    // ADD_EXPLOSION) and World Related Options > Follow PC Clock (SET_CLOCK_TIME held at the PC's hour and minute).
    {
        while (title(g_menu) != main_title && g_menu_shown) press(0x8);
        auto go = [](const char *label) {
            for (int i = 0; i < 60; ++i) {
                if (selected(g_menu).rfind(label, 0) == 0) return true;
                press(0x80);
            }
            return false;
        };
        auto logged = [](const char *text) {
            for (const auto &l : g_logs)
                if (l.find(text) != std::string::npos) return true;
            return false;
        };
        auto wait_log = [&](const char *t) { for (int i = 0; i < 40 && !logged(t); ++i) wait_real(100); return logged(t); };
        g_in_car = false;
        wait_real(800);
        // Experimental on (earlier blocks switch it).
        bool there = go("Misc Settings");
        if (there) { press(0x4); there = go("Experimental Features"); }
        if (there && right_of_selected(g_menu) == "[ ]") press(0x4);
        check(there && right_of_selected(g_menu) == "[x]", "Experimental Features on for the ViceHook rows");
        while (title(g_menu) != main_title && g_menu_shown) press(0x8);

        // Bring The Other Character Here.
        there = go("Player Related Options");
        if (there) { press(0x4); there = go("Player Options"); }
        if (there) { press(0x4); there = go("Bring The Other Character Here"); }
        check(there, "Player Options > Bring The Other Character Here is there");
        if (there) {
            const int asks = g_calls["VI_GET_SECONDARY_PLAYER_PED"];
            press(0x4);
            const bool told = wait_log("vimenu: status: other character: brought 7777:8888 to (");
            check(g_calls["VI_GET_SECONDARY_PLAYER_PED"] == asks + 1 && g_last_args["VI_GET_SECONDARY_PLAYER_PED"].empty(),
                  "A on it asks VI_GET_SECONDARY_PLAYER_PED (0xDA47D31E9BE29968) once, no arguments");
            const auto &a = g_last_args["SET_ENTITY_COORDS"];
            const float x_ = a.size() == 9 ? as_f32(a[2]) : 0.0f, y_ = a.size() == 9 ? as_f32(a[2] >> 32) : 0.0f;
            check(a.size() == 9 && a[0] == 0x7777 && a[1] == 0x8888 && x_ < -5459.6f && x_ > -5459.8f && y_ > -7297.7f && y_ < -7297.5f,
                  ("... then SET_ENTITY_COORDS(the other character, 2.5 m in front of you (heading 90: -x), 9 slots) (" + std::to_string(x_) + ", " +
                   std::to_string(y_) + ")").c_str());
            check(told, "... and the log says it brought them");
        }
        if (there && go("Go To The Other Character")) {
            g_other_z = 30.0f;
            press(0x4);
            const bool told = wait_log("vimenu: status: other character: went to 7777:8888 at (100.0, 200.0, 30.0)");
            const auto &a = g_last_args["SET_ENTITY_COORDS"];
            check(told && a.size() == 9 && a[0] == 0x1111 && a[1] == 0x2222 && as_f32(a[2]) == 101.5f && as_f32(a[2] >> 32) == 200.0f &&
                      as_f32(a[3]) == 30.0f,
                  "Go To reads where they are and moves you beside them: SET_ENTITY_COORDS(player, their x + 1.5, y, z), logged");
            g_other_z = 2600.0f;
            wait_real(300);
            const int moves = g_calls["SET_ENTITY_COORDS"];
            if (go("Go To The Other Character")) press(0x4);
            check(wait_log("vimenu: status: other character: 7777:8888 is parked off the map (z 2600)") && g_calls["SET_ENTITY_COORDS"] == moves,
                  "parked off the map (z 2600): Go To moves nobody and says so in the log");
            g_other_z = 30.0f;
        } else if (there) check(false, "Go To The Other Character is on Player Options");
        while (title(g_menu) != main_title && g_menu_shown) press(0x8);

        // Explosive Bullets.
        there = go("Player Related Options");
        if (there) { press(0x4); there = go("Weapon Options"); }
        if (there) { press(0x4); there = go("Explosive Bullets"); }
        check(there, "Player Related Options > Weapon Options > Explosive Bullets is there");
        if (there) {
            press(0x4);
            check(right_of_selected(g_menu) == "[x]" && logged("vimenu: explosive bullets: on"), "Explosive Bullets on, said in the log");
            const int booms = g_calls["ADD_EXPLOSION"];
            g_aiming = false;
            g_shooting = true;
            wait_real(600);
            check(g_calls["ADD_EXPLOSION"] == booms && g_calls["IS_PED_SHOOTING"] > 0, "shooting at nothing: no explosion");
            check(logged("vimenu: explosive bullets: a shot, but not aimed at anything"), "... said in the log");
            g_aiming = true;
            wait_real(600);
            g_shooting = false;
            wait_real(300);
            check(g_calls["ADD_EXPLOSION"] > booms, ("shooting while aiming at someone: ADD_EXPLOSION (" + std::to_string(g_calls["ADD_EXPLOSION"] - booms) + ")").c_str());
            const auto &e = g_last_args["ADD_EXPLOSION"];
            check(e.size() == 7 && as_f32(e[0]) == -5457.2f && as_f32(e[0] >> 32) == -7297.6f && as_f32(e[1]) == 6.7f && e[2] == 2 &&
                      as_f32(e[3]) == 1.0f && e[4] == 1 && e[5] == 0 && as_f32(e[6]) == 0.5f,
                  "... at the aimed target's position (GET_ENTITY_COORDS), type 2, scale 1, audible, shake 0.5 (7 slots)");
            check(g_last_args["GET_ENTITY_PLAYER_IS_FREE_AIMING_AT"].size() == 2, "... the target from GET_ENTITY_PLAYER_IS_FREE_AIMING_AT(player, &out)");
            check(logged("vimenu: explosive bullets: explosion 1 (type 2) on 5555:6666 at (-5457.2, -7297.6, 6.7)"), "... and the log names it");
            const int after = g_calls["ADD_EXPLOSION"];
            wait_real(500);
            check(g_calls["ADD_EXPLOSION"] == after, "no shot, no explosion");
            if (go("Explosive Bullets")) press(0x4);
            check(right_of_selected(g_menu) == "[ ]" && logged("vimenu: explosive bullets: off"), "Explosive Bullets off");
            g_aiming = false;
        }
        while (title(g_menu) != main_title && g_menu_shown) press(0x8);

        // Follow PC Clock.
        there = go("World Related Options");
        if (there) { press(0x4); there = go("Follow PC Clock"); }
        check(there, "World Related Options > Follow PC Clock is there");
        if (there) {
            const int sets = g_calls["SET_CLOCK_TIME"];
            press(0x4);
            wait_real(1300);
            SYSTEMTIME t;
            GetLocalTime(&t);
            const auto &a = g_last_args["SET_CLOCK_TIME"];
            const int pc = t.wHour * 60 + t.wMinute, got = a.size() == 4 ? static_cast<int>(a[0] * 60 + a[1]) : -100;
            const bool now_ok = a.size() == 4 && a[2] == 0 && a[3] == 0 && ((pc - got + 1440) % 1440) <= 1;
            check(right_of_selected(g_menu) == "[x]" && g_calls["SET_CLOCK_TIME"] >= sets + 2 && now_ok,
                  "Follow PC Clock holds SET_CLOCK_TIME(PC hour, PC minute, 0, 0), asked again every 500 ms");
            char want[80];
            std::snprintf(want, sizeof(want), "vimenu: follow PC clock: game clock set to %02d:%02d",
                          a.size() == 4 ? static_cast<int>(a[0]) : -1, a.size() == 4 ? static_cast<int>(a[1]) : -1);
            check(logged("vimenu: follow PC clock on") && logged(want), "... and the log says it is on and the time it set");
            press(0x4);
            wait_real(300);
            const int held = g_calls["SET_CLOCK_TIME"];
            wait_real(1200);
            check(right_of_selected(g_menu) == "[ ]" && g_calls["SET_CLOCK_TIME"] == held && logged("vimenu: follow PC clock off"),
                  "Follow PC Clock off: no more SET_CLOCK_TIME, the clock runs on (logged)");
            wait_real(2200); // the settings autosave (every 2 s) with it off
        }
        while (title(g_menu) != main_title && g_menu_shown) press(0x8);
    }

    // Ported from Kerosene (MIT): World Related Options > Snow On The Ground (the game's snow level override at
    // image+0xAB46408, written only after the bytes of its reader at image+0x1F6D020 are checked, the value found put back
    // when off) and Money > Set Cash To / Set Bank To (vi_wallet.hpp, run by vimenu.asi for the made-up hash
    // 0x56494D4E57414C54, never passed to the game as a native). Without the game image they say why and change nothing;
    // with it the real bytes are checked, the snow value written and read back, and the cash path stops at "no player"
    // (the mapped image never ran, so it has no player) before calling any game code.
    {
        while (title(g_menu) != main_title && g_menu_shown) press(0x8);
        auto go = [](const char *label) {
            for (int i = 0; i < 80; ++i) {
                if (selected(g_menu).rfind(label, 0) == 0) return true;
                press(0x80);
            }
            return false;
        };
        auto logged_from = [](size_t from, const char *t) {
            for (size_t i = from; i < g_logs.size(); ++i)
                if (g_logs[i].find(t) != std::string::npos) return true;
            return false;
        };
        auto wait_from = [&](size_t from, const char *t) { for (int i = 0; i < 40 && !logged_from(from, t); ++i) wait_real(100); return logged_from(from, t); };
        bool there = go("Misc Settings");
        if (there) { press(0x4); there = go("Experimental Features"); }
        if (there && right_of_selected(g_menu) == "[ ]") press(0x4);
        check(there && right_of_selected(g_menu) == "[x]", "Experimental Features on for Snow and Set Cash To");
        while (title(g_menu) != main_title && g_menu_shown) press(0x8);

        there = go("World Related Options");
        if (there) { press(0x4); there = go("Snow On The Ground"); }
        check(there && right_of_selected(g_menu) == "[ ]", "World Related Options > Snow On The Ground is there, off");
        if (there && !g_image) {
            const size_t from = g_logs.size();
            press(0x4);
            check(wait_from(from, "vimenu: snow: not written (on): the game image (larp-image-b99f876b74d4a77f.dll) is not loaded"),
                  "without the game image Snow On The Ground says why and writes nothing");
            check(right_of_selected(g_menu) == "[ ]", "... and stays off");
        } else if (there) {
            float *snow = reinterpret_cast<float *>(g_image + 0xAB46408);
            *snow = -0.01f; // what the game's start-up (FUN_1415ddcb0) leaves there
            const int levels = g_calls["GET_SNOW_LEVEL"];
            size_t from = g_logs.size();
            press(0x4);
            check(wait_from(from, "vimenu: snow: on: override at image+0xAB46408 -0.01 -> 0.80, read back 0.80"),
                  "Snow on: the reader's bytes checked, 0.80 written to image+0xAB46408 and read back (logged)");
            check(*snow == 0.8f && right_of_selected(g_menu) == "[x]", "... the image holds 0.80, the row is on");
            wait_real(1500);
            check(g_calls["GET_SNOW_LEVEL"] == levels + 1 && logged_from(from, "vimenu: snow: the game's snow level (GET_SNOW_LEVEL) is now"),
                  "... and GET_SNOW_LEVEL is read once a second later, logged");
            from = g_logs.size();
            *snow = -0.01f; // the game's start-up again (a new session)
            wait_real(2600);
            check(*snow == 0.8f && logged_from(from, "vimenu: snow: put back (the game reset it): override at image+0xAB46408 -0.01 -> 0.80"),
                  "... put back when the game resets it (logged)");
            from = g_logs.size();
            press(0x4);
            check(wait_from(from, "vimenu: snow: off, the game's value back: override at image+0xAB46408 0.80 -> -0.01, read back -0.01") &&
                      *snow == -0.01f && right_of_selected(g_menu) == "[ ]",
                  "Snow off: the value found before (-0.01) is put back and read back (logged)");
            // Another build's code: one byte of the reader changed, nothing is written.
            auto *code = reinterpret_cast<uint8_t *>(g_image + 0x1F6D020 + 11);
            DWORD old = 0;
            if (VirtualProtect(code, 1, PAGE_EXECUTE_READWRITE, &old)) {
                const uint8_t keep = *code;
                *code ^= 0xFF;
                from = g_logs.size();
                press(0x4);
                check(wait_from(from, "vimenu: snow: not written (on): the game's snow code (image+0x1F6D020) is not the bytes 1.0.2.1 has there") &&
                          *snow == -0.01f && right_of_selected(g_menu) == "[ ]",
                      "with the reader's bytes changed Snow writes nothing, stays off and says why");
                *code = keep;
                VirtualProtect(code, 1, old, &old);
            } else {
                check(false, "the image's code page can be made writable for the changed-bytes check");
            }
        }
        while (title(g_menu) != main_title && g_menu_shown) press(0x8);

        there = go("Money");
        if (there) { press(0x4); there = title(g_menu) == "MONEY" && go("Exact Amount"); }
        check(there && right_of_selected(g_menu).find("$20000") != std::string::npos, "Money > Exact Amount is there ($20000 at first)");
        if (there) { press(0x80); there = selected(g_menu) == "Set Cash To $20000"; }
        check(there, "... then Set Cash To $20000, next to Add Money");
        if (there) {
            const char *why = g_image ? "no player character right now" : "not available on this game image";
            const size_t from = g_logs.size();
            const size_t scripts = g_script_calls.size();
            const int counts = g_calls["_INVENTORY_GET_INVENTORY_ITEM_COUNT_WITH_ITEMID"];
            press(0x4);
            check(wait_from(from, (std::string("vimenu: money: Set Cash To: not done: ") + why).c_str()),
                  (std::string("Set Cash To says why it did nothing: ") + why).c_str());
            check(logged_from(from, g_image ? "vimenu: wallet: no player character right now"
                                            : "vimenu: wallet: not available: the game image (larp-image-b99f876b74d4a77f.dll) is not loaded"),
                  g_image ? "... vimenu.asi checked the 12 functions' bytes in the image and found no player (logged)"
                          : "... vimenu.asi logged that the game image is not loaded");
            check(logged_from(from, "vimenu: calls 56494d4e57414c54(0, 4e20, 4e20)"), "... the request went to vimenu.asi as (cash, 20000, carry limit 20000), logged");
            check(g_calls["_INVENTORY_GET_INVENTORY_ITEM_COUNT_WITH_ITEMID"] == counts + 1, "... after the cash count was read once, as Add Money reads it");
            check(g_script_calls.size() == scripts && !g_hashes.count(0x56494D4E57414C54ull),
                  "... no script_call, and the made-up hash never reaches the game as a native");
            press(0x80);
            check(selected(g_menu) == "Set Bank To $20000", "Set Bank To $20000 is next");
            const size_t from2 = g_logs.size();
            const int counts2 = g_calls["_INVENTORY_GET_INVENTORY_ITEM_COUNT_WITH_ITEMID"];
            press(0x4);
            check(wait_from(from2, (std::string("vimenu: money: Set Bank To: not done: ") + why).c_str()) &&
                      logged_from(from2, "vimenu: calls 56494d4e57414c54(1, 4e20, 4e20)") &&
                      g_calls["_INVENTORY_GET_INVENTORY_ITEM_COUNT_WITH_ITEMID"] == counts2,
                  "Set Bank To: (bank, 20000) to vimenu.asi, says why, no cash count read");
            press(0x80);
            check(selected(g_menu) == "Set Stash To $20000", "Set Stash To $20000 is next");
            // Phone savings, the fourth account: bucket 3 through the same path.
            press(0x80);
            check(selected(g_menu) == "Set Savings To $20000", "Set Savings To $20000 is next");
            const size_t from3 = g_logs.size();
            press(0x4);
            check(wait_from(from3, (std::string("vimenu: money: Set Savings To: not done: ") + why).c_str()) &&
                      logged_from(from3, "vimenu: calls 56494d4e57414c54(3, 4e20, 4e20)"),
                  "Set Savings To: (savings, 20000) to vimenu.asi, says why");
            // Read All Accounts: the four accounts read one after another (amount 0), one line.
            there = go("Read All Accounts");
            check(there, "Read All Accounts is on the Money page");
            if (there) {
                const size_t from4 = g_logs.size();
                press(0x4);
                check(wait_from(from4, "vimenu: money: Accounts: cash not read (") && logged_from(from4, ", savings not read (") &&
                          logged_from(from4, "vimenu: calls 56494d4e57414c54(0, 0, 4e20)") && logged_from(from4, "vimenu: calls 56494d4e57414c54(3, 0, 4e20)"),
                      "... reads cash, bank, stash and savings (amount 0) and says each in one line");
            }
            // The carry limit: a row in $1,000s, shown in Add Money's label and saved in vimenu.ini; Read Cash Slot Limit asks
            // the game and offers what it says.
            while (title(g_menu) == "MONEY" && selected(g_menu).rfind("Add Money", 0) != 0) press(0x40);
            check(selected(g_menu) == "Add Money (Limit $20000)", "Add Money's label says the carry limit ($20000 at first)");
            press(0x80);
            check(selected(g_menu) == "Carry Limit ($1,000s)" && right_of_selected(g_menu).find("20") != std::string::npos, "... the Carry Limit row is next, at 20");
            press(0x200);
            press(0x40);
            check(selected(g_menu) == "Add Money (Limit $25000)", "right on Carry Limit: $25,000, and Add Money says so");
            {
                char v[32] = {};
                GetPrivateProfileStringA("VIMenu", "CarryLimit", "", v, sizeof(v), (g_run_dir + "vimenu.ini").c_str());
                check(std::strcmp(v, "25000") == 0, ("... saved in vimenu.ini CarryLimit (got '" + std::string(v) + "')").c_str());
            }
            press(0x80);
            press(0x100);
            press(0x40);
            check(selected(g_menu) == "Add Money (Limit $20000)", "left again: back to $20,000");
            there = go("Read Cash Slot Limit");
            check(there, "Read Cash Slot Limit is on the Money page");
            if (there) {
                const size_t from5 = g_logs.size();
                press(0x4);
                check(wait_from(from5, "vimenu: money: Cash slot limit: the game says $95000") &&
                          g_last_args["_GET_DEFAULT_ITEM_SLOT_INFO"] == std::vector<uint64_t>{0x7C407083, 0xD74179C5, 0} &&
                          g_last_args["_GET_ITEM_SLOT_MAX_COUNT"] == std::vector<uint64_t>{0x7C407083, 0x5EC1A55E, 0},
                      "... asks for cash's default slot, then its limit, and shows what the game says");
                ticks(6);
                press(0x80);
                check(selected(g_menu) == "Use $95000 As Carry Limit", "... then offers it as the carry limit");
                press(0x4);
                ticks(6);
                while (title(g_menu) == "MONEY" && selected(g_menu).rfind("Add Money", 0) != 0) press(0x40);
                check(selected(g_menu) == "Add Money (Limit $95000)", "Use It: the carry limit is $95,000 now");
                there = go("Exact Amount");
                if (there) { press(0x80); check(selected(g_menu) == "Set Cash To $20000", "Set Cash To $20000 is under the new limit"); }
                const size_t from6 = g_logs.size();
                press(0x4);
                check(wait_from(from6, "vimenu: calls 56494d4e57414c54(0, 4e20, 17318)"), "... and Set Cash To sends the new limit (95000) with it");
                wait_from(from6, "vimenu: money: Set Cash To: not done");
                // Back to $20,000 for what follows.
                while (title(g_menu) == "MONEY" && selected(g_menu).rfind("Carry Limit", 0) != 0) press(0x40);
                for (int i = 0; i < 15; ++i) press(0x100);
                check(right_of_selected(g_menu) == "< 20 >", "the Carry Limit back at 20");
            }
        }
        while (title(g_menu) != main_title && g_menu_shown) press(0x8);
    }

    features_checks(main_title);
    more2_checks(main_title);
    more2_more_checks(main_title);

    // Paging, Search and Favourites on the pad: RB / LB a page of rows down / up (the title bar numbers the pages), X
    // opens Search (on a result: goes to its page), Y pins the selected row to Favourites (vimenu.ini) and unpins it.
    {
        while (title(g_menu) != main_title && g_menu_shown) press(0x8);
        auto go = [](const char *label) {
            for (int i = 0; i < 80; ++i) {
                if (selected(g_menu).rfind(label, 0) == 0) return true;
                press(0x80);
            }
            return false;
        };
        auto counter = [] {
            for (const auto &r : rows_of(g_menu))
                if (r.band == 'T' && r.spans.size() >= 2) return r.spans[1].second;
            return std::string();
        };
        auto fav = [](int i) {
            char v[256] = {};
            GetPrivateProfileStringA("VIMenuFavourites", ("Fav" + std::to_string(i)).c_str(), "", v, sizeof(v), (g_run_dir + "vimenu.ini").c_str());
            return std::string(v);
        };
        auto made_calls = [](const std::map<std::string, int> &before) {
            std::string made;
            for (const auto &c : g_calls) {
                const auto b = before.find(c.first);
                if (c.second - (b == before.end() ? 0 : b->second) > 0 && !g_idle.count(c.first)) made += " " + c.first;
            }
            return made;
        };
        // Paging on the main menu (more rows than fit).
        for (int i = 0; i < 40 && selected(g_menu) != first; ++i) press(0x40);
        const int n = count_of(g_menu);
        check(n > 10 && counter() == "1 / " + std::to_string(n) + " (1/" + std::to_string((n + 9) / 10) + ")",
              ("the title bar numbers the pages of rows: '" + counter() + "'").c_str());
        press(0x800);
        check(counter().rfind("11 / ", 0) == 0 && counter().find("(2/") != std::string::npos, ("RB: a page of rows down: '" + counter() + "'").c_str());
        check(fits(g_menu, g_menu_columns, &bad), ("every span fits its row " + bad).c_str());
        press(0x400);
        check(counter().rfind("1 / ", 0) == 0 && selected(g_menu) == first, ("LB: a page up again: '" + counter() + "'").c_str());

        // X opens Search from any page; typing with the controller (Letter, Type It).
        const auto before = g_calls;
        press(0x10);
        check(title(g_menu) == "SEARCH" || title(g_menu) == "Search", ("X opens Search: '" + title(g_menu) + "'").c_str());
        bool there = go("Letter");
        auto type = [&](char c) {
            const std::string want = std::string("< ") + c + " >";
            for (int i = 0; i < 40 && right_of_selected(g_menu) != want; ++i) press(0x200);
            press(0x80);
            press(0x4);
            ticks(5);
            press(0x40);
        };
        if (there) { type('g'); type('o'); type('d'); }
        ticks(5);
        check(there && g_menu.find("Search: god") != std::string::npos, "Letter + Type It types 'god'");
        check(fits(g_menu, g_menu_columns, &bad), ("every span fits its row " + bad).c_str());
        show("search for god");
        check(made_calls(before).empty(), ("opening Search and typing calls nothing in the game:" + made_calls(before)).c_str());
        there = there && go("God Mode");
        check(there, "the results have God Mode (Player Options)");
        if (there) {
            press(0x4);
            wait_real(900);
            check(g_last_args["SET_ENTITY_CAN_BE_DAMAGED"] == std::vector<uint64_t>{0x1111, 0x2222, 0}, "A on the result works as on its page: God Mode on");
            press(0x4);
            wait_real(900);
            check(g_last_args["SET_ENTITY_CAN_BE_DAMAGED"] == std::vector<uint64_t>{0x1111, 0x2222, 1}, "... and off");
            // Y pins it; Favourites lists it; it is saved in vimenu.ini.
            press(0x20);
            ticks(5);
            const std::string f1 = fav(1);
            check(f1.size() > 9 && f1.substr(f1.find('|') + 1) == "God Mode", ("Y pins it: vimenu.ini [VIMenuFavourites] Fav1=" + f1).c_str());
            check(g_menu.find("Pinned to Favourites: God Mode") != std::string::npos, "... and says so");
            // X on the result goes to its page.
            press(0x10);
            ticks(5);
            check(title(g_menu) == "PLAYER OPTIONS" && selected(g_menu) == "God Mode", ("X goes to its page: '" + title(g_menu) + "' on '" + selected(g_menu) + "'").c_str());
            press(0x8);
            check(title(g_menu) == "PLAYER RELATED OPTIONS", ("B from there goes up its way: '" + title(g_menu) + "'").c_str());
        }
        while (title(g_menu) != main_title && g_menu_shown) press(0x8);
        there = go("Favourites");
        if (there) press(0x4);
        ticks(5);
        check(there && title(g_menu) == "FAVOURITES" && selected(g_menu) == "God Mode", ("Favourites lists the pinned row: '" + selected(g_menu) + "'").c_str());
        check(fits(g_menu, g_menu_columns, &bad), ("every span fits its row " + bad).c_str());
        if (there && selected(g_menu) == "God Mode") {
            press(0x4);
            wait_real(900);
            check(g_last_args["SET_ENTITY_CAN_BE_DAMAGED"] == std::vector<uint64_t>{0x1111, 0x2222, 0}, "A on a favourite works as on its page");
            press(0x4);
            wait_real(900);
            press(0x20);
            ticks(5);
            check(fav(1).empty(), ("Y on a favourite unpins it (Fav1='" + fav(1) + "')").c_str());
            check(g_menu.find("God Mode") == std::string::npos || g_menu.find("Unpinned: God Mode") != std::string::npos, "... and it leaves the page");
        }
        // Clear the search for what follows.
        while (title(g_menu) != main_title && g_menu_shown) press(0x8);
        press(0x10);
        if (go("Clear")) press(0x4);
        ticks(5);
        check(g_menu.find("Search: _") != std::string::npos, "Clear empties the search");
        while (title(g_menu) != main_title && g_menu_shown) press(0x8);
    }

    // Licence Plate, neon tubes, Height, Body Scale and Sea Level (Experimental). The plate and Body Scale go to vimenu.asi as
    // the made-up hash 0x56494D4E41444452 (vi_addr.hpp: the game's own functions, each checked by its bytes first), never to
    // the game as a native. Without the game image they say why; with it every function's bytes (and the whole Random
    // Plate function) are checked and they stop at "no player" (the mapped image never ran) before any game code runs; one
    // changed byte and they refuse, naming the RVA. Neon tubes, Height and Sea Level are natives: their cells are checked.
    {
        while (title(g_menu) != main_title && g_menu_shown) press(0x8);
        auto go = [](const char *label) {
            for (int i = 0; i < 80; ++i) {
                if (selected(g_menu).rfind(label, 0) == 0) return true;
                press(0x80);
            }
            return false;
        };
        auto logged_from = [](size_t from, const char *t) {
            for (size_t i = from; i < g_logs.size(); ++i)
                if (g_logs[i].find(t) != std::string::npos) return true;
            return false;
        };
        auto wait_from = [&](size_t from, const char *t) { for (int i = 0; i < 40 && !logged_from(from, t); ++i) wait_real(100); return logged_from(from, t); };
        const char *no_image = "vimenu: addr: not available: the game image (larp-image-b99f876b74d4a77f.dll) is not loaded";
        const char *stopped = g_image ? "vimenu: addr: no player character right now" : no_image;
        const char *stop_note = g_image ? "no player character right now" : "not available on this game image";
        const uint64_t addr = 0x56494D4E41444452ull;
        bool was_on = false;
        bool there = go("Misc Settings");
        if (there) { press(0x4); there = go("Experimental Features"); }
        if (there) { was_on = right_of_selected(g_menu) == "[x]"; if (!was_on) press(0x4); }
        check(there && right_of_selected(g_menu) == "[x]", "Experimental Features on for the plate, body and sea rows");
        while (title(g_menu) != main_title && g_menu_shown) press(0x8);

        // Sea Level: _SET_SEA_LEVEL_OFFSET(metres).
        there = go("Misc Settings");
        if (there) { press(0x4); there = go("Population & Environment"); }
        if (there) { press(0x4); there = go("Sea Level"); }
        check(there, "Misc Settings > Population & Environment > Sea Level is there");
        if (there) {
            const size_t from = g_logs.size();
            press(0x200);
            wait_real(600);
            check(g_last_args["_SET_SEA_LEVEL_OFFSET"] == std::vector<uint64_t>{f32(1.0f)} && logged_from(from, "vimenu: world: Sea Level 1 m"),
                  "right on Sea Level: _SET_SEA_LEVEL_OFFSET(1.0), logged");
            press(0x100);
            wait_real(600);
            check(g_last_args["_SET_SEA_LEVEL_OFFSET"] == std::vector<uint64_t>{f32(0.0f)}, "... and left: back to 0 (the game's sea)");
        }
        while (title(g_menu) != main_title && g_menu_shown) press(0x8);

        // Licence Plate and neon tubes, in a car.
        g_in_car = true;
        wait_real(800);
        there = go("Vehicle Related Options");
        if (there) { press(0x4); there = go("Vehicle Options"); }
        if (there) { press(0x4); there = go("Licence Plate"); }
        if (there) { press(0x4); there = go("Set Plate From Clipboard"); }
        check(there, "Vehicle Options > Licence Plate > Set Plate From Clipboard is there");
        if (there) {
            // The clipboard is put back as it was afterwards.
            std::string kept;
            if (OpenClipboard(nullptr)) {
                if (HANDLE h = GetClipboardData(CF_TEXT))
                    if (const char *t = static_cast<const char *>(GlobalLock(h))) { kept = t; GlobalUnlock(h); }
                CloseClipboard();
            }
            auto set_clip = [](const std::string &t) {
                if (!OpenClipboard(nullptr)) return false;
                EmptyClipboard();
                HGLOBAL m = GlobalAlloc(GMEM_MOVEABLE, t.size() + 1);
                if (m) {
                    std::memcpy(GlobalLock(m), t.c_str(), t.size() + 1);
                    GlobalUnlock(m);
                    if (!SetClipboardData(CF_TEXT, m)) GlobalFree(m);
                }
                CloseClipboard();
                return m != nullptr;
            };
            check(set_clip("vi 2026!"), "the clipboard holds \"vi 2026!\"");
            size_t from = g_logs.size();
            press(0x4);
            check(wait_from(from, "vimenu: addr: plate text asked: \"VI 2026 \"") && logged_from(from, "vimenu: calls 56494d4e41444452(1, 3333, 4444, 0)"),
                  "Set Plate From Clipboard: (set, the car) to vimenu.asi with the text made plate-ready (\"VI 2026 \"), logged");
            check(wait_from(from, stopped), (std::string("... vimenu.asi says why it stopped: ") + stopped).c_str());
            wait_real(300);
            check(wait_from(from, (std::string("vimenu: vehicle look: Set Plate: ") + stop_note).c_str()), "... and Status says so (logged)");
            check(!g_hashes.count(addr), "... the made-up hash never reaches the game as a native");
            press(0x80);
            check(selected(g_menu).rfind("Random Plate", 0) == 0, "Random Plate is next");
            from = g_logs.size();
            press(0x4);
            check(wait_from(from, "vimenu: calls 56494d4e41444452(2, 3333, 4444, 0)") && wait_from(from, stopped), "Random Plate: (random, the car) to vimenu.asi, says why it stopped");
            if (g_image) {
                // Another build: one byte of the game's Random Plate function changed, and the request refuses, naming it.
                auto *code = reinterpret_cast<uint8_t *>(g_image + 0x3D45840 + 0x40);
                DWORD old = 0;
                if (VirtualProtect(code, 1, PAGE_EXECUTE_READWRITE, &old)) {
                    const uint8_t keep = *code;
                    *code ^= 0xFF;
                    wait_real(300);
                    from = g_logs.size();
                    press(0x4);
                    check(wait_from(from, "vimenu: addr: not available: the game's Random Plate function is not the one 1.0.2.1 has (image+0x03D45840)"),
                          "with one byte of Random Plate changed the request refuses and names it");
                    *code = keep;
                    // And a function the text path calls (its first bytes).
                    auto *call = reinterpret_cast<uint8_t *>(g_image + 0x14F3860 + 5);
                    DWORD old2 = 0;
                    if (VirtualProtect(call, 1, PAGE_EXECUTE_READWRITE, &old2)) {
                        const uint8_t keep2 = *call;
                        *call ^= 0xFF;
                        wait_real(300);
                        from = g_logs.size();
                        press(0x40);
                        press(0x4);
                        check(wait_from(from, "vimenu: addr: not available: the game's code at an RVA this path uses is not the bytes 1.0.2.1 has there (image+0x014F3860)"),
                              "with the plate rebuild's first bytes changed Set Plate refuses and names it");
                        *call = keep2;
                        VirtualProtect(call, 1, old2, &old2);
                        press(0x80);
                    } else {
                        check(false, "the image's code page can be made writable for the changed-bytes check");
                    }
                    VirtualProtect(code, 1, old, &old);
                } else {
                    check(false, "the image's code page can be made writable for the changed-bytes check");
                }
                wait_real(300);
                from = g_logs.size();
                press(0x4);
                check(wait_from(from, "vimenu: addr: no player character right now"), "... and with the bytes back it checks out again (stops at no player)");
            }
            if (!kept.empty()) set_clip(kept);
        }
        while (title(g_menu) != main_title && g_menu_shown) press(0x8);
        there = go("Vehicle Related Options");
        if (there) { press(0x4); there = go("Vehicle Options"); }
        if (there) { press(0x4); there = go("Neon Lights"); }
        if (there) { press(0x4); there = go("Neon Tube 2"); }
        check(there && right_of_selected(g_menu) == "[x]", "Neon Lights > Neon Tube 2 is there, on");
        if (there) {
            press(0x4);
            wait_real(600);
            check(g_last_args["NEON_TUBES"] == std::vector<uint64_t>{0x3333, 0x4444, 1, 0, 1, 1}, "Neon Tube 2 off: 0x10BB3CFC3250A9D5(vehicle, 1, 0, 1, 1)");
            press(0x4);
            wait_real(600);
            check(g_last_args["NEON_TUBES"] == std::vector<uint64_t>{0x3333, 0x4444, 1, 1, 1, 1}, "... and on again: all four on");
        }
        while (title(g_menu) != main_title && g_menu_shown) press(0x8);
        g_in_car = false;
        wait_real(800);

        // Height and Body Scale.
        there = go("Player Related Options");
        if (there) { press(0x4); there = go("Player Appearance"); }
        if (there) { press(0x4); there = go("Height"); }
        check(there && right_of_selected(g_menu).find("175 cm") != std::string::npos, "Player Appearance > Height is there (175 cm)");
        if (there) {
            press(0x200);
            wait_real(600);
            check(g_last_args["HEIGHT_CM"] == std::vector<uint64_t>{0x1111, 0x2222, 176} &&
                      logged_from(0, "vimenu: status: Height 176 cm: the game's height table has no such height"),
                  "right on Height: the height native (player, 176), and Status says the game has no such height");
            press(0x200);
            wait_real(600);
            check(g_last_args["HEIGHT_CM"] == std::vector<uint64_t>{0x1111, 0x2222, 177} &&
                      logged_from(0, "vimenu: status: Height 177 cm: set"),
                  "... 177: the game took it, Status says so");
            press(0x80);
            check(selected(g_menu).rfind("Body Scale", 0) == 0, "Body Scale is next");
            size_t from = g_logs.size();
            press(0x200);
            check(wait_from(from, "vimenu: calls 56494d4e41444452(4, 0, 0, 3f866666)") && wait_from(from, stopped),
                  "right on Body Scale: (set, 1.05) to vimenu.asi, which says why it stopped");
            wait_real(300);
            check(wait_from(from, (std::string("vimenu: status: Body Scale: ") + stop_note).c_str()), "... and Status says so (logged)");
            press(0x80);
            check(selected(g_menu).rfind("Normal Size", 0) == 0, "Normal Size is next");
            from = g_logs.size();
            press(0x4);
            check(wait_from(from, "vimenu: calls 56494d4e41444452(5, 0, 0, 3f800000)") && wait_from(from, stopped), "Normal Size: (back to normal) to vimenu.asi");
            press(0x80);
            check(selected(g_menu).rfind("Keep Height & Scale", 0) == 0 && right_of_selected(g_menu) == "[ ]", "Keep Height & Scale is next, off");
            const int heights = g_calls["HEIGHT_CM"];
            press(0x4);
            wait_real(2600);
            check(g_calls["HEIGHT_CM"] > heights && g_last_args["HEIGHT_CM"] == std::vector<uint64_t>{0x1111, 0x2222, 177},
                  "Keep Height & Scale on: the height (177) is sent again");
            check(logged_from(from, "vimenu: calls 56494d4e41444452(7, 0, 0, 0)"),
                  "... and (apply again, no override) goes to vimenu.asi, so the game applies the scale in use again");
            press(0x4);
            check(right_of_selected(g_menu) == "[ ]", "... and off again");
            check(!g_hashes.count(addr), "the made-up hash never reaches the game as a native");
        }
        while (title(g_menu) != main_title && g_menu_shown) press(0x8);
        if (!was_on) {
            there = go("Misc Settings");
            if (there) { press(0x4); there = go("Experimental Features"); }
            if (there && right_of_selected(g_menu) == "[x]") press(0x4);
            while (title(g_menu) != main_title && g_menu_shown) press(0x8);
        }
    }

    // Every page, opened and left: what each calls by itself.
    while (title(g_menu) != main_title && g_menu_shown) press(0x8);
    std::printf("---- every page, natives called by opening it (beyond the idle reads):\n");
    sweep("main", 0);
    std::printf("     (%d pages opened)\n", g_swept_pages);
    check(g_menu_shown && title(g_menu) == main_title, "the page walk ends back on the main menu");

    // Close: B until closed; input held until the button is let go, then released.
    for (int i = 0; i < 6 && g_menu_shown; ++i) press(0x8);
    check(!g_menu_shown, "B on the main menu closes it");
    g_pad = 0x8;
    ticks(2);
    g_pad = 0;
    ticks(2);
    check(g_hold == 0, "input is given back once the buttons are let go");

    // The menu's HUD: Show Coordinates (Misc Settings, classic) - checked through the setting itself is not reachable
    // here without the page walk; the HUD path is covered when any page draws text.
    std::printf("natives called: %zu kinds, %d calls in all\n", g_calls.size(), [] { int n = 0; for (auto &c : g_calls) n += c.second; return n; }());
    for (const auto &l : g_logs)
        if ((l.find("refused") != std::string::npos && l.find("an async native") == std::string::npos) || l.find("error") != std::string::npos) { check(false, ("no refusals or errors in the log: " + l).c_str()); break; }
    std::printf("%s: %d failure(s)\n", g_failures ? "FAILED" : "ALL PASSED", g_failures);
    return g_failures ? 1 : 0;
}
