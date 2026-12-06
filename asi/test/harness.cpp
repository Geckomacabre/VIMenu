// Offline check of vimenu.asi, with no game: loads the real ScriptHookVI.dll with a stand-in host table (natives
// answered from a small table), loads vimenu.asi with a stand-in larp table, runs its script on a fiber tick by tick,
// presses pad buttons, and checks what it asks larp to draw and which natives it calls.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// harness.exe <ScriptHookVI.dll> <vimenu.asi>   (exit 0: every check passed)
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>
#include "../../natives.hpp"
#include "../../trainer.h"
#include "../larp_api.h"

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
int g_failures = 0;

const char *name_of(uint64_t h) {
    for (const auto &n : vx::nat::all)
        if (n.hash == h) return n.name;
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
uint64_t *native_call() {
    std::memset(g_ret, 0, sizeof(g_ret));
    g_hashes.insert(g_hash);
    if (g_hash == 0x0AB768C90340657Cull) { g_switches.push_back(g_args); g_ret[0] = 1; return g_ret; }
    // Appearance requests: a new request is 0x60043; the captures say they read the ped.
    if (g_hash == 0xF3C87E2F9F2FF6B1ull) { g_ret[0] = 0x60043; return g_ret; }
    if (g_hash == 0xC4A66B60B1AB2291ull || g_hash == 0x01905CE10F8F2159ull || g_hash == 0xB50C7619AE6B8700ull) { g_ret[0] = 1; return g_ret; }
    const char *n = name_of(g_hash);
    std::string name = n ? n : "?" + std::to_string(g_hash);
    ++g_calls[name];
    g_last_args[name] = g_args;
    if (name == "PLAYER_PED_ID") { g_ret[0] = 0x1111; g_ret[1] = 0x2222; }
    else if (name == "GET_ENTITY_COORDS") { g_ret[0] = f32(-5457.2f) | (f32(-7297.6f) << 32); g_ret[1] = f32(6.7f); }
    else if (name == "GET_ENTITY_HEADING") { g_ret[0] = f32(90.0f); }
    else if (name == "GET_PED_MAX_HEALTH") { g_ret[0] = 200; }
    else if (name == "HAS_MODEL_LOADED") { g_ret[0] = 1; }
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
    if (retc) ret[0] = offset == 0xFFFFFF04u ? 1 : reinterpret_cast<uint64_t>(t); // the player switch answers 1 (switched)
    if (pin) *pin = ++g_pins;
    g_script_calls.push_back({program, offset, argc, std::vector<uint64_t>(args, args + argc), reinterpret_cast<uint64_t>(t), pin ? g_pins : 0});
    return 0;
}
int32_t script_unpin(uint64_t pin) { g_unpins.push_back(pin); return 0; }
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
    for (int i = 0; i < n; ++i)
        SwitchToFiber(g_script_fiber);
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

} // namespace

int main(int argc, char **argv) {
    if (argc < 3) { std::printf("harness.exe <ScriptHookVI.dll> <vimenu.asi>\n"); return 2; }
    HMODULE shvi = LoadLibraryA(argv[1]);
    if (!shvi) { std::printf("FAIL ScriptHookVI.dll not loaded (%lu)\n", GetLastError()); return 1; }
    auto set_host = reinterpret_cast<int (*)(const api *)>(reinterpret_cast<void *>(GetProcAddress(shvi, "shvi_set_host")));
    check(set_host && set_host(&g_api) == 1, "ScriptHookVI.dll takes the host table (version 1)");
    HMODULE asi = LoadLibraryA(argv[2]);
    check(asi != nullptr, "vimenu.asi loads");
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

    // Open with RB + d-pad right.
    press(0x800 | 0x200);
    check(g_menu_shown, "RB + right opens the menu");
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

    // Into the first entry (Player Related Options in vMenu order), and back.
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

    // A toggle on the classic Player page: God Mode posts SET_ENTITY_INVINCIBLE (a held call) on the player.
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
        const int before = g_calls["SET_ENTITY_INVINCIBLE"];
        press(0x4);
        ticks(5);
        check(g_calls["SET_ENTITY_INVINCIBLE"] > before, "A on God Mode runs SET_ENTITY_INVINCIBLE");
        const auto &a = g_last_args["SET_ENTITY_INVINCIBLE"];
        check(a.size() == 3 && a[0] == 0x1111 && a[1] == 0x2222 && a[2] == 1, "... on the player (both handle slots), on");
        check(g_menu.find("[x]") != std::string::npos, "its box is ticked");
        press(0x4); // off again
        ticks(5);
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
        check(logged("vimenu: calls SET_ENTITY_INVINCIBLE(1111, 2222, 1) every 500 ms"), "the log names the held call with its arguments");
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

            // Single-weapon give has no wrapper: still refused, never called.
            calls0 = g_script_calls.size();
            vx::tr::slot *w = post(weapon, {0x1111, 0x2222, 0, 0, 0x9B877501u, 1, 0xE4DF46D500000000ull, 1, 0, 31726});
            check(w->state.load() == vx::tr::FAILED && w->error == 5 && g_script_calls.size() == calls0 && !g_hashes.count(weapon),
                  "_GIVE_WEAPON stays refused (no wrapper), never called");
            w->state.store(vx::tr::FREE, std::memory_order_release);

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
    // Money & Cheats > Add Money: the game's own money cheat (LB+RB, then U R D L U L D R) pressed through larp's pad_press.
    {
        while (title(g_menu) != main_title && g_menu_shown) press(0x8);
        auto go = [](const char *label) {
            for (int i = 0; i < 40; ++i) {
                if (selected(g_menu).rfind(label, 0) == 0) return true;
                press(0x80);
            }
            return false;
        };
        bool there = go("Money & Cheats");
        if (there) { press(0x4); there = go("Add Money ($250,000)"); }
        check(there, "Money & Cheats > Add Money ($250,000) is there and on");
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
                press(0x4);
                ticks(4);
                check(g_last_args["FREEZE_ENTITY_POSITION"] == std::vector<uint64_t>{0x1111, 0x2222, 0} &&
                          g_last_args["SET_ENTITY_COLLISION"] == std::vector<uint64_t>{0x1111, 0x2222, 1, 1, 0},
                      "A again lets the player go (unfrozen, collision back)");
                check(right_of_selected(g_menu) == "[ ]", "... and the row shows it off");
            }
        }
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
            check(g_menu.find("Story characters (2)") != std::string::npos && g_menu.find("Characters (205)") != std::string::npos &&
                      g_menu.find("Women (115)") != std::string::npos && g_menu.find("Becomes Them") != std::string::npos,
                  "the groups show with their counts (2 story, 205 characters, 115 women), Become mode first");
            there = go("Characters (205)");
            if (there) {
                press(0x4);
                check(g_menu.find("Abel") != std::string::npos && g_menu.find("Alex") != std::string::npos,
                      "Characters lists people by name (Abel, Alex ...)");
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
                check(false, "Characters (205) is on the groups page");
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
