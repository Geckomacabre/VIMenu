// VI Menu: "Player Related Options", laid out like vMenu's Player Related Options (Player Options, Ped Models, Player
// Appearance, Saved Peds, Weapon Options, Weapon Loadouts, Game Loadouts), on this title's natives through the host's
// channel. Page ids 100-399 (vmenu.hpp "VI Menu modules").
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The two things the user asked for first:
//   vx::vi::self::become_jason()  - the player becomes Jason (the story character's own ped, CHANGE_PLAYER_PED, as the
//                                   game's protagonist switch does; SET_PLAYER_MODEL with Jason's model as a fallback).
//   vx::vi::self::strip_me()      - the player's look captured WITHOUT clothes into an appearance request and applied,
//                                   the way the shower script captures the body look (see vi_self_NOTES.md).
//   vx::vi::self::jason_naked()   - both, one after the other.
//
// Slot counts: every native below whose slot count is not in natives.hpp is declared here with the count of the decompiled
// scripts' own wrapper (decompiled .ysc, "Vm.Native(hash, rva, rets, args...)"), NOT the derived count of
// natives_more.hpp: for the appearance natives natives_more is wrong (_CREATE_APPEARANCE_REQUEST takes 0 slots, not 1;
// _FINALIZE_APPEARANCE_REQUEST 3, not 1; _APPLY_APPEARANCE_REQUEST_TO_PED 5, not 4). Natives only known from
// natives_more (derived) are looked up with nat::find_any and offered with Experimental only.
#pragma once
#include <windows.h>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include "vmenu.hpp"
#include "natives_any.hpp"
#include "ped_models.inc"

namespace vx::vi::self {

using namespace vx::trainer;
using vx::vmenu::item;
using vx::vmenu::button;
using vx::vmenu::check;
using vx::vmenu::sub;
using vx::vmenu::fslider;
using vx::vmenu::islider;
using vx::vmenu::list;
using vx::vmenu::exp_note;
using vx::vmenu::async_off;

// ---------------------------------------------------------------- page ids (100-399)

enum page : int {
    P_ROOT = 100,
    P_PLAYER = 110, P_INTOX = 111, P_SCENARIOS = 112, P_POWERS = 113, P_GUARDS = 114,
    P_PEDS = 120, P_PED_CAT = 121, P_STORY = 122, P_PED_GROUPS = 123, P_PED_LIST = 124, P_PED_RECORDS = 125,
    P_LOOK = 130, P_OUTFITS = 131,
    P_SAVED_PEDS = 140, P_SAVED_PED = 141,
    P_WEAPONS = 150, P_WEAPON_CAT = 151, P_WEAPON = 152, P_PARACHUTE = 153,
    P_LOADOUTS = 160, P_LOADOUT = 161,
    P_GAME_LOADOUTS = 170,
};

// ---------------------------------------------------------------- natives declared here (script wrapper slot counts)

// Appearance requests (ped look = a list of pieces; capture -> finalize (stream) -> apply). Handlers disassembled in
// darner-image-b99f876b74d4a77f.dll: the three captures all jump to one engine function (0x141AD8E10) with a mode byte:
// C4A66B60 mode 0, 01905CE1 mode 1, B50C7619 mode 2. menubase (PS5) strips with its capture mode 0 and copies an outfit
// with mode 1; the shower script (0x1479ADC58CAF229C.ysc.cs:55415) captures the player with C4A66B60 (mode 0).
inline constexpr nat::native app_create = {"_CREATE_APPEARANCE_REQUEST", 0xF3C87E2F9F2FF6B1ull, 0x03E8F4A0u, 0, 1, "scripts: () -> request"};
inline constexpr nat::native app_capture_body = {"_CAPTURE_PED_LOOK_BODY (0xC4A66B60B1AB2291, mode 0)", 0xC4A66B60B1AB2291ull, 0x03E835F0u, 3, 1, "scripts: (ped, request) -> bool"};
inline constexpr nat::native app_capture_outfit = {"_CAPTURE_PED_LOOK_OUTFIT (0x01905CE10F8F2159, mode 1)", 0x01905CE10F8F2159ull, 0x03E836B0u, 3, 1, "scripts: (ped, request) -> bool"};
inline constexpr nat::native app_capture_full = {"_MERGE_PED_LOOK_INTO_APPEARANCE_REQUEST (mode 2)", 0xB50C7619AE6B8700ull, 0x03E83710u, 3, 1, "scripts: (ped, request) -> bool"};
inline constexpr nat::native app_finalize = {"_FINALIZE_APPEARANCE_REQUEST", 0x7CB2C44217AD78A0ull, 0x03E840E0u, 3, 1, "scripts: (request, token, call site) -> Task"};
inline constexpr nat::native app_apply = {"_APPLY_APPEARANCE_REQUEST_TO_PED_ASYNC (0xCB938A84ADA7AA53)", 0xCB938A84ADA7AA53ull, 0x03E829C0u, 5, 1, "scripts: (ped, request, token, call site) -> Task"};
inline constexpr nat::native app_release = {"_RELEASE_APPEARANCE_REQUEST", 0x8D7FC24751107432ull, 0x03E8EE50u, 1, 0, "scripts: (request)"};
// The loaded outfit look the ped-outfit Task leaves at task+0x28 (12 bytes = 2 slots): applied with 33E80177 and released
// with 73D9CF64, as native.ysc.cs func_00E5A3 (line 35682) does.
inline constexpr nat::native look_apply = {"_APPLY_LOOK_TO_PED (0x33E80177B03DA5B6)", 0x33E80177B03DA5B6ull, 0x03E82A30u, 5, 1, "scripts: (ped, look (2), bool)"};
inline constexpr nat::native look_release = {"_RELEASE_LOOK (0x73D9CF64D8561193)", 0x73D9CF64D8561193ull, 0x03E8EEA0u, 2, 0, "scripts: (look (2))"};
// The protagonist switch (0x15642DA03CFECE9E.ysc.cs:1942: CHANGE_PLAYER_PED(GET_PLAYER_INDEX(), ped, 0, 1, 0)).
inline constexpr nat::native change_player_ped = {"CHANGE_PLAYER_PED", 0x0AB768C90340657Cull, 0x044FCEA0u, 6, 1, "scripts: (player, ped, b, b, b) -> bool"};
// It is also the way to become anyone else. Handler 0x44FCEA0 -> 0x451BC50 -> 0x284A940 -> 0x5C72EF0 -> the game's
// full switch 0x1EBA830(old, new, b, b), which (0x5BDB450 -> 0x1DD5FA0) sets the new ped up as a player and the old
// one back. chiev-vi's shorter engine switch (player flag + player global, larp's 0xFFFFFF04) skips that: in game
// 2026-12-06 it made Mandy the player and the game crashed 45 ms later reading her missing player component
// (0x27F256B: 0x4DA6540(ped+0x9C) = null). Nothing in this path refuses a person who is not Jason or Lucia.
inline std::vector<uint64_t> switch_to(const uint64_t ped[2]) { return {g_me.player, ped[0], ped[1], 0, 1, 0}; }
inline bool is_story_player(uint32_t def);
// Your own character's ped while you are someone else ("Back To My Character" switches back to it).
inline uint64_t g_home[2] = {0, 0};
// Spawns a person with `model` in front of you, then switches you into them (ped_maker below).
inline void spawn_and_become(uint64_t model, const std::string &name);
// The persistent character of a definition (native.ysc.cs:35587 with Player_Jason / Player_Lucia).
inline constexpr nat::native get_perschar = {"_GET_PERSISTENT_CHARACTER (0xCFF4391AEED220A9)", 0xCFF4391AEED220A9ull, 0x04BD3B00u, 1, 2, "scripts: (definition) -> perschar"};
// A game weapon set (_GIVE_WEAPON_COLLECTION_TO_PED is in natives.hpp; collection hashes from its script call sites).

constexpr uint32_t call_site = 34231; // any number: the scripts pass their own call-site ids here
constexpr uint64_t jason_model = 0xFBF1DAE41545B75Dull; // model_id("player_story000_01") (verified: murmur3 reproduces it)
constexpr uint64_t lucia_model = 0x6B13B6B43F959856ull; // model_id("player_story000_00")

// ---------------------------------------------------------------- small helpers

inline std::string g_note;  // the last result, shown at the top of the pages
// The host (vimenu.asi) sets this so every result also goes to the log ("vimenu: status: ...").
inline void (*g_note_log)(const char *) = nullptr;
inline void note(const std::string &s) {
    g_note = s;
    if (g_note_log) g_note_log(s.c_str());
}
inline item status_row() { return button("Status: " + (g_note.empty() ? std::string("-") : g_note), "The last result.", {}, false); }
inline item header(const char *t) { return button(std::string("~ ") + t + " ~", "", {}, false); }

inline const nat::native *derived(const char *name) { return nat::find_any(name); }

// Text on the clipboard (the menu has no text box: copy a name, then press the button).
inline std::string clipboard_text() {
    std::string s;
    if (!OpenClipboard(nullptr)) return s;
    if (HANDLE h = GetClipboardData(CF_TEXT)) {
        if (const char *p = static_cast<const char *>(GlobalLock(h))) {
            s.assign(p, strnlen(p, 200));
            GlobalUnlock(h);
        }
    }
    CloseClipboard();
    while (!s.empty() && (s.back() == ' ' || s.back() == '\r' || s.back() == '\n' || s.back() == '\t')) s.pop_back();
    size_t i = 0;
    while (i < s.size() && (s[i] == ' ' || s[i] == '\t')) ++i;
    return s.substr(i);
}

// A posted call whose return slots we want once (one at a time).
struct call_once {
    int slot = -1;
    bool post(const nat::native *n, const std::vector<uint64_t> &a, const char *text = nullptr, int text_arg = -1) {
        if (slot >= 0 || !n) return false;
        slot = g_ch.post(n, a, text, text_arg);
        return slot >= 0;
    }
    bool busy() const { return slot >= 0; }
    // 0 = still running, 1 = done (r filled), -1 = failed / refused.
    int poll(uint64_t r[4]) {
        if (slot < 0) return -1;
        const uint32_t st = g_ch.state(slot);
        if (st != tr::DONE && st != tr::FAILED) return 0;
        for (int i = 0; i < 4; ++i) r[i] = g_ch.rets(slot)[i];
        g_ch.free(slot);
        slot = -1;
        return st == tr::DONE ? 1 : -1;
    }
    void cancel() { if (slot >= 0) g_ch.free(slot); slot = -1; }
};

inline bool same_ped(const uint64_t a[2], const uint64_t b[2]) { return a[0] == b[0] && a[1] == b[1]; }
inline bool has(const uint64_t h[2]) { return (h[0] | h[1]) != 0; }
inline void put_coords(const uint64_t ent[2], vec at) {
    std::vector<uint64_t> a = {ent[0], ent[1]};
    pack(a, at);
    for (uint64_t b : {0ull, 1ull, 1ull, 0ull}) a.push_back(b);
    a.push_back(f32(-1.0f));
    g_ch.fire(find("SET_ENTITY_COORDS"), a);
}
inline vec fwd_of(float heading) {
    const float r = heading * 3.14159265f / 180.0f;
    return {-std::sin(r), std::cos(r), 0};
}

// ---------------------------------------------------------------- appearance jobs (strip / dress again / copy look)

// One look change, the scripts' sequence (0xF706853AE7000F12.ysc.cs:11987 + 2654-2763; shared.ysc.cs:4248268-4248311):
//   req = _CREATE_APPEARANCE_REQUEST()
//   capture(source ped, req)                              (mode 0 body / 1 outfit / 2 full look)
//   task = _FINALIZE_APPEARANCE_REQUEST(req, 0, call site)   -> await
//   task = 0xCB938A84ADA7AA53(target ped, req, 0, call site) -> await
//   _RELEASE_APPEARANCE_REQUEST(req)
// We cannot await a Task from here: its result is read at task+0x28 (as the spawners do) and a timeout moves on.
struct look_job {
    int mode = 0;            // 0 body (strip), 1 outfit, 2 full look; -1: use `req` as given (dress again)
    uint64_t src[2] = {0, 0}, dst[2] = {0, 0};
    bool keep = false;       // only capture into `req` and keep it (the look to dress again in)
    std::string what;
};

struct look_runner {
    std::vector<look_job> todo;
    int step = 0;            // 0 idle, 1 create, 2 capture, 3 finalize posted, 4 finalize wait, 5 apply posted, 6 apply wait
    look_job j;
    call_once c;
    uint32_t req = 0;
    uint64_t task = 0;
    DWORD since = 0;
    uint32_t saved_req = 0;  // the look before the last strip (kept for "Dress Again")
    bool have_saved = false;

    void add(const look_job &job) { todo.push_back(job); }
    bool busy() const { return step != 0 || !todo.empty(); }
    void finish(const std::string &msg, bool release) {
        if (release && req) g_ch.fire(&app_release, {req});
        req = 0;
        step = 0;
        note(msg);
    }
    static bool task_done(uint64_t t) {
        uint64_t r[2];
        return read16(t + 0x28, r) && (r[0] & 0xFF) != 0;
    }
    void tick() {
        uint64_t r[4];
        const DWORD now = GetTickCount();
        if (step == 0) {
            if (todo.empty()) return;
            j = todo.front();
            todo.erase(todo.begin());
            if (j.mode < 0) {                     // dress again: the kept request goes straight to finalize
                if (!have_saved) { note(j.what + ": no saved look"); return; }
                if (!c.post(&app_finalize, {saved_req, 0, call_site})) { todo.insert(todo.begin(), j); return; }
                req = saved_req;
                have_saved = false;
                saved_req = 0;
                step = 3;
                since = now;
                note(j.what + ": loading the look...");
                return;
            }
            if (!c.post(&app_create, {})) return; // channel full: try again next frame
            step = 1;
            since = now;
            note(j.what + ": new appearance request...");
            return;
        }
        if (now - since > 15000) { c.cancel(); finish(j.what + ": timed out at step " + std::to_string(step), true); return; }
        if (step == 1) {
            const int s = c.poll(r);
            if (s == 0) return;
            if (s < 0) { finish(j.what + ": request refused", false); return; }
            req = static_cast<uint32_t>(r[0]);
            if ((req & 0xFFFF) == 0xFFFF) { finish(j.what + ": no free request slot", false); req = 0; return; }
            const nat::native *cap = j.mode == 0 ? &app_capture_body : j.mode == 1 ? &app_capture_outfit : &app_capture_full;
            c.post(cap, {j.src[0], j.src[1], req});
            step = 2;
        } else if (step == 2) {
            const int s = c.poll(r);
            if (s == 0) return;
            if (s < 0 || !(r[0] & 0xFF)) { finish(j.what + ": the game could not read that ped's look", true); return; }
            if (j.keep) {
                if (have_saved && saved_req) g_ch.fire(&app_release, {saved_req});
                saved_req = req;
                have_saved = true;
                req = 0;
                step = 0;
                note(j.what + ": saved");
                return;
            }
            c.post(&app_finalize, {req, 0, call_site});
            step = 3;
            since = now;
        } else if (step == 3) {
            const int s = c.poll(r);
            if (s == 0) return;
            if (s < 0) { finish(j.what + ": finalize refused", true); return; }
            task = r[0];
            step = 4;
            since = now;
            note(j.what + ": loading the look...");
        } else if (step == 4) {
            // Finished when the Task's result is in; otherwise apply after 4 s anyway (the apply streams too).
            if (!task_done(task) && now - since < 4000) return;
            c.post(&app_apply, {j.dst[0], j.dst[1], req, 0, call_site});
            step = 5;
            since = now;
        } else if (step == 5) {
            const int s = c.poll(r);
            if (s == 0) return;
            if (s < 0) { finish(j.what + ": apply refused", true); return; }
            task = r[0];
            step = 6;
            since = now;
            note(j.what + ": applying...");
        } else if (step == 6) {
            if (!task_done(task) && now - since < 8000) return;
            finish(j.what + (task_done(task) ? ": done" : ": sent (no result after 8 s)"), true);
        }
    }
};
inline look_runner g_look;

// strip_me(): saves the current look (full capture, kept) for "Dress Again", then applies the body-only look.
inline void strip_ped(const uint64_t ped[2], const char *what, bool save_first) {
    if (!has(ped)) { note("no ped"); return; }
    if (save_first) {
        look_job s;
        s.mode = 2;
        s.src[0] = s.dst[0] = ped[0];
        s.src[1] = s.dst[1] = ped[1];
        s.keep = true;
        s.what = "saving the look";
        g_look.add(s);
    }
    look_job j;
    j.mode = 0;
    j.src[0] = j.dst[0] = ped[0];
    j.src[1] = j.dst[1] = ped[1];
    j.what = what;
    g_look.add(j);
}
inline void strip_me() { strip_ped(g_me.ped, "strip me", true); }
inline void dress_again() {
    look_job j;
    j.mode = -1;
    j.dst[0] = g_me.ped[0];
    j.dst[1] = g_me.ped[1];
    j.what = "dress again";
    g_look.add(j);
}
inline void copy_look(const uint64_t from[2], int mode, const char *what) {
    if (!has(from)) { note("no ped to copy from"); return; }
    look_job j;
    j.mode = mode;
    j.src[0] = from[0];
    j.src[1] = from[1];
    j.dst[0] = g_me.ped[0];
    j.dst[1] = g_me.ped[1];
    j.what = what;
    g_look.add(j);
}

// Outfit by hash on a live ped, the library's way (native.ysc.cs func_00E5A3): task = 0x0D705C30D6E46F42(ped, outfit, 0,
// call site); the loaded look is at task+0x28 (12 bytes); 0x33E80177B03DA5B6(ped, look, 0); 0x73D9CF64D8561193(look).
// (The library refuses the Jason/Lucia peds by a script-side check; the native itself only checks for a null ped.)
struct outfit_runner {
    int step = 0;
    call_once c;
    uint64_t ped[2] = {0, 0};
    uint64_t task = 0;
    DWORD since = 0;
    std::string what;
    void start(const uint64_t p[2], uint32_t outfit, const std::string &w) {
        if (step || !has(p)) return;
        ped[0] = p[0];
        ped[1] = p[1];
        what = w;
        if (!c.post(&ped_outfit_async, {ped[0], ped[1], outfit, 0, call_site})) return;
        step = 1;
        since = GetTickCount();
        note(what + ": loading...");
    }
    void tick() {
        if (!step) return;
        uint64_t r[4];
        const DWORD now = GetTickCount();
        if (step == 1) {
            const int s = c.poll(r);
            if (s == 0) return;
            if (s < 0) { step = 0; note(what + ": refused"); return; }
            task = r[0];
            step = 2;
            since = now;
        } else if (step == 2) {
            uint64_t look[2];
            if (read16(task + 0x28, look) && (look[0] | (look[1] & 0xFFFFFFFFull))) {
                look[1] &= 0xFFFFFFFFull;
                g_ch.fire(&look_apply, {ped[0], ped[1], look[0], look[1], 0});
                g_ch.fire(&look_release, {look[0], look[1]});
                step = 0;
                note(what + ": applied");
            } else if (now - since > 8000) {
                step = 0;
                note(what + ": the model has no such outfit (nothing loaded in 8 s)");
            }
        }
    }
};
inline outfit_runner g_outfit;

// ---------------------------------------------------------------- become a character (Jason, Lucia, any perschar)

// become_perschar(def): the definition's persistent character (_GET_PERSISTENT_CHARACTER, else _CREATE_PERSISTENT_CHARACTER),
// its ped (_GET_PERSCHAR_PED_INDEX; when not spawned: _FORCE_SPAWN_PERSCHAR, then asked again and put next to you), then
// CHANGE_PLAYER_PED(player, ped, 0, 1, 0) as the protagonist switch does. If no ped comes, SET_PLAYER_MODEL with the
// model (trainer::become) when one is given.
struct become_runner {
    int step = 0;   // 1 get perschar, 2 create perschar, 3 ped index, 4 force spawn, 5 wait for ped, 6 change player ped
    call_once c;
    uint32_t def = 0;
    uint64_t model = 0;
    std::string name;
    uint64_t pc[2] = {0, 0}, ped[2] = {0, 0}, before[2] = {0, 0};
    DWORD since = 0, next = 0, done_at = 0;
    bool retried = false, switched = false;
    void start(uint32_t d, uint64_t m, const std::string &n) {
        if (step) return;
        def = d;
        model = m;
        name = n;
        before[0] = g_me.ped[0];
        before[1] = g_me.ped[1];
        retried = switched = false;
        since = GetTickCount();
        done_at = 0;
        if (def) {
            c.post(&get_perschar, {def});
            step = 1;
        } else {
            fallback("no character definition");
        }
        note("becoming " + name + "...");
    }
    void fallback(const char *why) {
        step = 0;
        done_at = GetTickCount();
        if (model) {
            // SET_PLAYER_MODEL is never applied on this build (chiev-vi, 2026-12-04): a person with the model is
            // spawned and switched into instead.
            switched = true;
            spawn_and_become(model, name);
        } else {
            note(name + ": " + why + " (the game has not made this character at this point of the story)");
        }
    }
    // The game's own switch for everyone (CHANGE_PLAYER_PED); anyone but Jason and Lucia can be left by Back To My Character.
    void post_switch() {
        step = 6;
        if (!is_story_player(def) && !has(g_home)) { g_home[0] = g_me.ped[0]; g_home[1] = g_me.ped[1]; }
        c.post(&change_player_ped, switch_to(ped));
    }
    void tick() {
        if (!step) return;
        uint64_t r[4];
        const DWORD now = GetTickCount();
        if (now - since > 20000) { c.cancel(); fallback("timed out"); return; }
        if (c.busy()) {
            const int s = c.poll(r);
            if (s == 0) return;
            if (step == 1) {
                if (s > 0 && (r[0] | r[1])) { pc[0] = r[0]; pc[1] = r[1]; step = 3; c.post(find("_GET_PERSCHAR_PED_INDEX"), {pc[0], pc[1]}); }
                else { step = 2; c.post(find("_CREATE_PERSISTENT_CHARACTER"), {def}); }
            } else if (step == 2) {
                if (s > 0 && (r[0] | r[1])) { pc[0] = r[0]; pc[1] = r[1]; step = 3; c.post(find("_GET_PERSCHAR_PED_INDEX"), {pc[0], pc[1]}); }
                else fallback("the game has no such character");
            } else if (step == 3 || step == 5) {
                if (s > 0 && (r[0] | r[1])) {
                    ped[0] = r[0];
                    ped[1] = r[1];
                    if (same_ped(ped, g_me.ped)) { step = 0; done_at = now; note("you are " + name + " already"); return; }
                    if (step == 5) {                // freshly spawned somewhere: next to you first
                        vec at = g_me.pos;
                        at.x += 1.5f;
                        put_coords(ped, at);
                    }
                    post_switch();
                } else if (step == 3) {
                    step = 4;
                    c.post(find("_FORCE_SPAWN_PERSCHAR"), {pc[0], pc[1]});
                } else {
                    next = now + 300;
                }
            } else if (step == 4) {
                if (s > 0 && (r[0] | r[1])) {       // the spawn gave the ped at once
                    ped[0] = r[0];
                    ped[1] = r[1];
                    vec at = g_me.pos;
                    at.x += 1.5f;
                    put_coords(ped, at);
                    post_switch();
                } else {
                    step = 5;
                    next = now + 300;
                }
            } else if (step == 6) {
                if (s > 0 && (r[0] & 1)) {
                    step = 0;
                    done_at = now;
                    switched = true;
                    g_ch.fire(find("CLEAR_PED_TASKS_IMMEDIATELY"), {ped[0], ped[1], 0, 1});
                    note("you are " + name + " now");
                } else {
                    step = 0;
                    done_at = now;
                    note(name + ": the game refused the switch");
                }
            }
            return;
        }
        if (step == 5 && now >= next) {
            if (!retried && now - since > 7000) {
                retried = true;
                step = 4;
                c.post(find("_FORCE_SPAWN_PERSCHAR"), {pc[0], pc[1]});
                return;
            }
            c.post(find("_GET_PERSCHAR_PED_INDEX"), {pc[0], pc[1]});
        }
    }
};
inline become_runner g_become;

inline void become_jason() { g_become.start(perschar_jason, jason_model, "Jason"); }
inline void become_lucia() { g_become.start(perschar_lucia, lucia_model, "Lucia"); }

// Jason, then (once the player's ped is the new one, or 4 s after the switch) strip.
struct chain_state {
    int step = 0;
    DWORD at = 0;
    void tick() {
        if (step == 1 && !g_become.step) {
            step = 2;
            at = GetTickCount();
        } else if (step == 2) {
            const DWORD now = GetTickCount();
            const bool new_ped = !same_ped(g_me.ped, g_become.before) && has(g_me.ped);
            if ((new_ped && now - at > 1500) || now - at > 4000) {
                step = 0;
                strip_me();
            }
        }
    }
};
inline chain_state g_chain;
inline void jason_naked() {
    become_jason();
    g_chain.step = 1;
}

// ---------------------------------------------------------------- nearest ped (possess, copy look, strip nearest)

inline uint64_t g_closest_out[2] = {0, 0};
struct nearest_ped {
    call_once c;
    int want = 0;  // 1 possess, 2 copy outfit, 3 strip nearest, 4 copy full look; 10 the switch's answer
    int attempt = 0, found_me = 0;
    // GET_CLOSEST_PED(position, radius, 0, 1, &ped, 0, 1, 1, 0): the scripts' own shape (radius 8.0 / 15.0 there).
    // Around you it can answer you (2026-12-06: Become Nearest Person did nothing), so it is asked again around
    // points 8 m ahead, behind, right and left of you: someone on that side is nearer to the point than you are.
    void ask() {
        static const float off[5][2] = {{0, 0}, {0, 8}, {0, -8}, {8, 0}, {-8, 0}}; // (right, ahead) in metres
        g_closest_out[0] = g_closest_out[1] = 0;
        const vec f = fwd_of(g_me.heading);
        vec at = g_me.pos;
        at.x += f.x * off[attempt][1] + f.y * off[attempt][0];
        at.y += f.y * off[attempt][1] - f.x * off[attempt][0];
        std::vector<uint64_t> a;
        pack(a, at);
        a.push_back(f32(30.0f));
        for (uint64_t b : {0ull, 1ull, reinterpret_cast<uint64_t>(g_closest_out), 0ull, 1ull, 1ull, 0ull}) a.push_back(b);
        if (!c.post(find("GET_CLOSEST_PED"), a)) { note("could not ask the game for the nearest person"); want = 0; }
    }
    void start(int what) {
        if (c.busy() || want || !g_me.have) return;
        want = what;
        attempt = found_me = 0;
        ask();
    }
    void tick() {
        uint64_t r[4];
        const int s = c.poll(r);
        if (s == 0 || !want) return;
        if (want == 10) {  // the switch's answer
            want = 0;
            if (s > 0 && (r[0] & 1)) note("you are the nearest person now (Back To My Character returns)");
            else note("the game refused the switch");
            return;
        }
        const bool got = s > 0 && (r[0] & 0xFF) && has(g_closest_out);
        if (!got || same_ped(g_closest_out, g_me.ped)) {
            if (got) ++found_me;
            if (++attempt < 5) { ask(); return; }
            want = 0;
            note(found_me ? "nobody within 30 m but you (the game only found you)" : "nobody within 30 m (the game found nobody)");
            return;
        }
        const int w = want;
        want = 0;
        const uint64_t p[2] = {g_closest_out[0], g_closest_out[1]};
        if (w == 1) {
            if (!has(g_home)) { g_home[0] = g_me.ped[0]; g_home[1] = g_me.ped[1]; }
            if (c.post(&change_player_ped, switch_to(p))) { want = 10; note("switching to the nearest person..."); }
        } else if (w == 2) {
            copy_look(p, 1, "copy outfit of nearest ped");
        } else if (w == 3) {
            strip_ped(p, "strip nearest ped", false);
        } else if (w == 4) {
            copy_look(p, 2, "copy look of nearest ped");
        }
    }
};
inline nearest_ped g_nearest_ped;
// Back to your own character (chiev-vi's "Go back to my character": the same switch, to your old ped, brought here).
inline void return_to_me() {
    if (!has(g_home) || same_ped(g_home, g_me.ped)) { g_home[0] = g_home[1] = 0; note("you are your own character"); return; }
    vec at = g_me.pos;
    at.x += 1.0f;
    put_coords(g_home, at);
    g_ch.fire(&change_player_ped, switch_to(g_home));
    g_home[0] = g_home[1] = 0;
    note("back to your character");
}

// ---------------------------------------------------------------- player options state

struct options {
    bool god = false, no_ragdoll = false, invisible = false, frozen = false, ignore = false;
    bool super_jump = false, beast = false, fast_run = false, fast_swim = false, oxygen = false;
    bool custom_move = false, custom_swim = false;
    float move_speed = 1.0f, swim_speed = 1.0f;
    bool never_wanted = false;
    int wanted = 0;
    bool intox = false;
    float intox_level = 0.6f;
    bool moon = false, force_gun = false;
    int slam_type = 0;
    held h_god, h_ragdoll, h_never, h_never_clear, h_rate, h_oxygen, h_ignore, h_ammo, h_clip;
    poller p_jump, p_swim, p_shoot, p_aim;
    bool was_jumping = false, swimming = false, was_shooting = false;
    uint64_t aim_out[2] = {0, 0};
    // Weapons
    bool unlimited_ammo = false, no_reload = false;
    int ammo = 9999;
};
inline options o;

inline void apply_ragdoll() { g_ch.fire(find("SET_PED_CAN_RAGDOLL"), {g_me.ped[0], g_me.ped[1], o.no_ragdoll ? 0ull : 1ull}); }

// Super jump / beast mode: on the jump's first frame (IS_PED_JUMPING going true) the ped gets an upward and forward speed
// (SET_ENTITY_VELOCITY(ped, vector)). No super-jump native exists on this build (menubase also does it by hand).
inline void jump_tick(bool x) {
    const bool on = (o.super_jump || o.beast) && g_me.have && x && !g_me.in_vehicle;
    if (o.p_jump.step(find("IS_PED_JUMPING"), g_me.me(), 60, on)) {
        const bool j = (o.p_jump.r[0] & 0xFF) != 0;
        if (j && !o.was_jumping) {
            const vec f = fwd_of(g_me.heading);
            const float up = o.beast ? 22.0f : 14.0f, ahead_v = o.beast ? 10.0f : 5.0f;
            std::vector<uint64_t> a = g_me.me();
            pack(a, {f.x * ahead_v, f.y * ahead_v, up});
            g_ch.fire(find("SET_ENTITY_VELOCITY"), a);
        }
        o.was_jumping = j;
    }
}

// Force gun: when you fire, what you aim at is pushed away from you (APPLY_FORCE_TO_ENTITY with the scripts' shape
// (entity, 1, force, offset, 0, 1, 1, 1, 0, 1), but the direction flag 0 = world direction; untested).
inline void push_entity(const uint64_t e[2], float strength) {
    const vec f = fwd_of(g_me.heading);
    std::vector<uint64_t> a = {e[0], e[1], 1};
    pack(a, {f.x * strength, f.y * strength, strength * 0.25f});
    pack(a, {0, 0, 0});
    for (uint64_t b : {0ull, 0ull, 1ull, 1ull, 0ull, 1ull}) a.push_back(b);
    g_ch.fire(find("APPLY_FORCE_TO_ENTITY"), a);
}
inline call_once g_aim_call;
inline int g_aim_want = 0; // 1 push
inline void aim_push() {
    if (g_aim_call.busy()) return;
    o.aim_out[0] = o.aim_out[1] = 0;
    if (g_aim_call.post(find("GET_ENTITY_PLAYER_IS_FREE_AIMING_AT"), {g_me.player, reinterpret_cast<uint64_t>(o.aim_out)})) g_aim_want = 1;
}
inline void aim_tick() {
    uint64_t r[4];
    const int s = g_aim_call.poll(r);
    if (s == 0 || !g_aim_want) return;
    g_aim_want = 0;
    if (s > 0 && (r[0] & 0xFF) && has(o.aim_out)) { push_entity(o.aim_out, 60.0f); note("pushed"); }
    else note("not aiming at anything");
}
inline void force_gun_tick(bool x) {
    const bool on = o.force_gun && g_me.have && x;
    if (o.p_shoot.step(find("IS_PED_SHOOTING"), g_me.me(), 80, on)) {
        const bool sh = (o.p_shoot.r[0] & 0xFF) != 0;
        if (sh && !o.was_shooting) aim_push();
        o.was_shooting = sh;
    }
}

inline DWORD slam_off_at = 0; // god mode off again after the slam
inline void ground_slam() {
    g_ch.fire(find("SET_ENTITY_INVINCIBLE"), {g_me.ped[0], g_me.ped[1], 1});
    std::vector<uint64_t> a;
    pack(a, {g_me.pos.x, g_me.pos.y, g_me.pos.z - 0.8f});
    for (uint64_t b : {static_cast<uint64_t>(o.slam_type), f32(1.0f), 1ull, 0ull, f32(1.0f)}) a.push_back(b);
    g_ch.fire(find("ADD_EXPLOSION"), a);
    if (!o.god) slam_off_at = GetTickCount() + 1500;
}

// ---------------------------------------------------------------- animations ("Player Scenarios")

// Played with PLAY_ENTITY_SCRIPTED_ANIM(ped, &params): a 0xA0-byte parameter block in our memory (the game reads it during
// the call): dictionary hash +0x08, clip hash +0x0C, rates 1.0 at +0x14/+0x18, blend in/out 8.0 at +0x20/+0x24, duration
// -1 at +0x28, loop flag +0x38, blend +0x50 (layout as the PS5 menubase uses it; our own code). Dictionary loaded first
// with REQUEST_ANIM_DICT / HAS_ANIM_DICT_LOADED (joaat of the dictionary name).
struct anim_entry { const char *label; const char *dict; const char *clip; };
inline constexpr anim_entry anims[] = {
    {"Dance (Rock, Female)", "ambient@scenarios@lean@bar@front@dance@rock@med@female_a@average@base", "base"},
    {"Dance (Rock, Male)", "ambient@scenarios@lean@bar@front@dance@rock@med@male_a@average@base", "base"},
    {"Dance (EDM, Jason)", "gameplay@locomotion@male_character@jason@special@dance@edm@solo@headbobbing@standing@idle@stance_neutral", "idle"},
    {"Dance (EDM, Jason, High)", "gameplay@locomotion@male_character@jason@special@dance@edm@solo@headbobbing@standing@idle@stance_neutral", "idle_highvibe"},
    {"Dance Move A (Jason)", "gameplay@locomotion@male_character@jason@special@dance@edm@solo@standing@var", "idle_oneshot_a"},
    {"Dance Move B (Jason)", "gameplay@locomotion@male_character@jason@special@dance@edm@solo@standing@var", "idle_oneshot_b"},
    {"Dance Move C (Jason)", "gameplay@locomotion@male_character@jason@special@dance@edm@solo@standing@var", "idle_oneshot_c"},
    {"Conversation Idle (Jason)", "gameplay@gestures@amb@jason@conversational_idles@fullbody@var_01", "idle"},
    {"Middle Finger (Jason)", "gameplay@gestures@amb@jason@standing", "aggro_agg_midfinger_fronthigh_r_001"},
    {"Dismiss (Jason)", "gameplay@gestures@amb@jason@standing", "j_ang_dismiss_fronthigh_r_001"},
    {"Pole Dance", "ambient@scenarios@prop@stripperpole@front@dance@twerk@dancer@female_a@average@base", "base"},
};
inline char g_anim_params[0xA0] = {};
struct anim_runner {
    int step = 0;
    uint32_t dict = 0, clip = 0;
    bool loop = true;
    DWORD since = 0;
    poller loaded;
    std::string label;
    void play(const char *d, const char *c, const std::string &l) {
        dict = joaat(d);
        clip = joaat(c);
        label = l;
        g_ch.fire(find("REQUEST_ANIM_DICT"), {dict});
        step = 1;
        since = GetTickCount();
        note("loading " + label + "...");
    }
    void tick() {
        if (step != 1) return;
        if (GetTickCount() - since > 8000) { step = 0; note(label + ": did not load (not in this game?)"); return; }
        if (loaded.step(find("HAS_ANIM_DICT_LOADED"), {dict}, 100) && (loaded.r[0] & 0xFF)) {
            std::memset(g_anim_params, 0, sizeof(g_anim_params));
            auto put = [](int off, const void *v, size_t n) { std::memcpy(g_anim_params + off, v, n); };
            const float one = 1.0f, blend = 8.0f;
            const int32_t dur = -1;
            const uint64_t lp = loop ? 1 : 0;
            put(0x08, &dict, 4);
            put(0x0C, &clip, 4);
            put(0x14, &one, 4);
            put(0x18, &one, 4);
            put(0x20, &blend, 4);
            put(0x24, &blend, 4);
            put(0x28, &dur, 4);
            put(0x38, &lp, 8);
            put(0x50, &blend, 4);
            g_ch.fire(find("PLAY_ENTITY_SCRIPTED_ANIM"), {g_me.ped[0], g_me.ped[1], reinterpret_cast<uint64_t>(g_anim_params)});
            step = 0;
            note("playing " + label);
        }
    }
};
inline anim_runner g_anim;
inline void stop_scenario() {
    g_ch.fire(find("CLEAR_PED_TASKS_IMMEDIATELY"), {g_me.ped[0], g_me.ped[1], 0, 1});
    note("stopped");
}

// ---------------------------------------------------------------- bodyguards

// A persistent character spawned with the trainer's ped spawner, then put in your group (GET_PED_GROUP_INDEX ->
// SET_PED_AS_GROUP_MEMBER), made a good fighter (SET_PED_COMBAT_ABILITY 2, SET_PED_ACCURACY 60) and armed.
struct guard_state {
    std::vector<std::pair<uint64_t, uint64_t>> peds;
    int pick = 0;
    bool waiting = false;
    uint64_t last[2] = {0, 0};
    call_once grp;
    uint64_t newbie[2] = {0, 0};
    void spawn(uint32_t def, const char *name) {
        if (g_peds.step || waiting) return;
        last[0] = g_peds.ped[0];
        last[1] = g_peds.ped[1];
        g_peds.start(def, name);
        waiting = true;
        note(std::string("bodyguard: spawning ") + name + "...");
    }
    void tick() {
        uint64_t r[4];
        if (waiting && !g_peds.step) {
            waiting = false;
            if (has(g_peds.ped) && !same_ped(g_peds.ped, last)) {
                newbie[0] = g_peds.ped[0];
                newbie[1] = g_peds.ped[1];
                peds.push_back({newbie[0], newbie[1]});
                grp.post(find("GET_PED_GROUP_INDEX"), g_me.me());
            } else {
                note("bodyguard: not spawned (" + g_peds.note + ")");
            }
        }
        if (!grp.busy()) return;
        const int s = grp.poll(r);
        if (s == 0) return;
        if (s > 0 && (r[0] | r[1])) {
            g_ch.fire(find("SET_PED_AS_GROUP_MEMBER"), {newbie[0], newbie[1], r[0], r[1]});
            g_ch.fire(find("SET_PED_COMBAT_ABILITY"), {newbie[0], newbie[1], 2});
            g_ch.fire(find("SET_PED_ACCURACY"), {newbie[0], newbie[1], 60});
            g_queue.push_back({&give_weapon_async, give_weapon_args(newbie, 0x9B877501u, 9999, true)}); // Compact SMG
            note("bodyguard joined you");
        } else {
            note("bodyguard: your group was not found");
        }
    }
    void remove_all() {
        static uint64_t handle[2];
        for (const auto &p : peds) {
            handle[0] = p.first;
            handle[1] = p.second;
            g_queue.push_back({find("DELETE_ENTITY"), {reinterpret_cast<uint64_t>(handle)}});
        }
        peds.clear();
        note("bodyguards deleted");
    }
};
inline guard_state g_guards;
inline constexpr const char *guard_defs[] = {"Cal", "drequan", "Freddie"};

// ---------------------------------------------------------------- saved peds and weapon loadouts (ReShade.ini)

constexpr const char *ini = "VIMenu.Self";
struct saved_ped { std::string name; uint64_t model = 0; };
inline std::vector<saved_ped> g_saved_peds;
inline int g_saved_pick = 0;
struct loadout { std::string name; std::vector<uint32_t> weapons; };
inline std::vector<loadout> g_loadouts;
inline int g_loadout_pick = 0;
inline bool g_store_loaded = false;

inline void store_load() {
    if (g_store_loaded) return;
    g_store_loaded = true;
    char buf[4096];
    size_t n = sizeof(buf) - 1;
    std::memset(buf, 0, sizeof(buf));
    if (reshade::get_config_value(nullptr, ini, "SavedPeds", buf, &n)) {
        char *ctx = nullptr;
        for (char *t = strtok_s(buf, ";", &ctx); t; t = strtok_s(nullptr, ";", &ctx)) {
            char *eq = std::strchr(t, '=');
            if (!eq) continue;
            *eq = 0;
            g_saved_peds.push_back({t, std::strtoull(eq + 1, nullptr, 16)});
        }
    }
    n = sizeof(buf) - 1;
    std::memset(buf, 0, sizeof(buf));
    if (reshade::get_config_value(nullptr, ini, "Loadouts", buf, &n)) {
        char *ctx = nullptr;
        for (char *t = strtok_s(buf, ";", &ctx); t; t = strtok_s(nullptr, ";", &ctx)) {
            char *eq = std::strchr(t, '=');
            if (!eq) continue;
            *eq = 0;
            loadout l;
            l.name = t;
            char *c2 = nullptr;
            for (char *w = strtok_s(eq + 1, ",", &c2); w; w = strtok_s(nullptr, ",", &c2))
                l.weapons.push_back(static_cast<uint32_t>(std::strtoul(w, nullptr, 16)));
            g_loadouts.push_back(l);
        }
    }
}
inline void store_save() {
    std::string s;
    char one[96];
    for (const auto &p : g_saved_peds) {
        sprintf_s(one, "%s=%llX;", p.name.c_str(), static_cast<unsigned long long>(p.model));
        s += one;
    }
    reshade::set_config_value(nullptr, ini, "SavedPeds", s.c_str());
    s.clear();
    for (const auto &l : g_loadouts) {
        s += l.name + "=";
        for (size_t i = 0; i < l.weapons.size(); ++i) {
            sprintf_s(one, i ? ",%X" : "%X", l.weapons[i]);
            s += one;
        }
        s += ";";
    }
    reshade::set_config_value(nullptr, ini, "Loadouts", s.c_str());
}

// Save Current Ped: GET_ENTITY_MODEL of your ped, kept with a name.
inline call_once g_model_call;
inline void save_current_ped() {
    if (g_model_call.busy()) return;
    g_model_call.post(find("GET_ENTITY_MODEL"), g_me.me());
}
inline void model_tick() {
    if (!g_model_call.busy()) return;
    uint64_t r[4];
    const int s = g_model_call.poll(r);
    if (s == 0) return;
    if (s < 0 || !r[0]) { note("could not read your model"); return; }
    char name[48];
    const char *who = r[0] == jason_model ? "Jason" : r[0] == lucia_model ? "Lucia" : "Ped";
    sprintf_s(name, "%s %zu", who, g_saved_peds.size() + 1);
    g_saved_peds.push_back({name, r[0]});
    store_save();
    note(std::string("saved ") + name);
}
inline void spawn_saved(const saved_ped &sp) {
    if (sp.model == jason_model) become_jason();
    else if (sp.model == lucia_model) become_lucia();
    else spawn_and_become(sp.model, sp.name);
}

// A person beside you, as chiev-vi spawns one (trainer.hpp SpawnPed, confirmed in game on this build): the model
// loaded, then VI_CREATE_PED_ASYNC with model, position and heading, which vimenu.asi hands to larp to run through
// the game's own ped wrapper (native.func_018247) with the task held. Stands 2 m in front of you, facing you.
struct ped_maker {
    call_once c;
    int step = 0; // 1 reading your model, 2 loading the model, 3 creating, 4 waiting for the person, 5 switching
    uint64_t model = 0, task = 0, made[2] = {0, 0};
    std::string name;
    DWORD deadline = 0, next = 0;
    bool then_become = false;  // switch into the person once made (the game's switch, CHANGE_PLAYER_PED)
    void copy_me() {
        if (step) return;
        name = "a copy of you";
        then_become = false;
        step = 1;
        deadline = GetTickCount() + 15000;
        c.cancel();
        c.post(find("GET_ENTITY_MODEL"), g_me.me());
        note("reading your model...");
    }
    void start(uint64_t m, const std::string &n, bool become_it = false) {
        if (step || !m) return;
        model = m;
        name = n;
        then_become = become_it;
        load();
    }
    void load() {
        step = 2;
        deadline = GetTickCount() + 15000;
        next = 0;
        c.cancel();
        g_ch.fire(find("REQUEST_MODEL"), {model, 0});
        note("loading " + name + "...");
    }
    void create() {
        vec at = g_me.pos;
        const vec f = fwd_of(g_me.heading);
        at.x += f.x * 2.0f;
        at.y += f.y * 2.0f;
        std::vector<uint64_t> a = {model};
        pack(a, at);
        a.push_back(f32(g_me.heading + 180.0f));
        step = 3;
        deadline = GetTickCount() + 15000;
        // VI_CREATE_PED_ASYNC is in natives_more (find() searches only natives.hpp: it gave nullptr, 2026-12-06).
        if (!c.post(derived("VI_CREATE_PED_ASYNC"), a)) { note(name + ": could not ask the game"); step = 0; return; }
        note("spawning " + name + "...");
    }
    void tick() {
        if (!step) return;
        const DWORD now = GetTickCount();
        if (now > deadline) {
            c.cancel();
            note(name + (step == 2 ? ": the model never loaded" : ": timed out"));
            step = 0;
            return;
        }
        uint64_t r[4];
        if (step == 1) {
            const int s = c.poll(r);
            if (!s) return;
            if (s < 0 || !r[0]) { note("could not read your model"); step = 0; return; }
            model = r[0];
            load();
            return;
        }
        if (step == 2) {
            if (c.busy()) {
                const int s = c.poll(r);
                if (!s) return;
                if (s > 0 && (r[0] & 0xFF)) { create(); return; }
            }
            if (now >= next) { next = now + 200; c.post(find("HAS_MODEL_LOADED"), {model}); }
            return;
        }
        if (step == 4) {
            // The task holds the person (+0x28, 2 cells) once the game has made them (vimenu.asi holds the task).
            if (read16(task + 0x28, made) && has(made)) {
                if (!has(g_home)) { g_home[0] = g_me.ped[0]; g_home[1] = g_me.ped[1]; }
                step = 5;
                deadline = now + 10000;
                if (!c.post(&change_player_ped, switch_to(made))) { note(name + " spawned, but the switch could not be asked"); step = 0; }
                else note("switching into " + name + "...");
            }
            return;
        }
        const int s = c.poll(r);
        if (!s) return;
        if (step == 5) {
            note(s > 0 && (r[0] & 1) ? "you are " + name + " now (Back To My Character returns)"
                                     : name + " spawned, but the game refused the switch");
            step = 0;
            return;
        }
        if (s > 0 && r[0] && then_become) {
            task = r[0];
            step = 4;
            deadline = now + 10000;
            note("waiting for " + name + "...");
            return;
        }
        note(s > 0 && r[0] ? name + " spawned in front of you" : name + ": the game would not make it (the log says why)");
        step = 0;
    }
};
inline ped_maker g_ped_maker;
inline void spawn_and_become(uint64_t model, const std::string &name) { g_ped_maker.start(model, name, true); }
inline void undress_last_spawned() {
    if (!has(g_ped_maker.made)) { note("no spawned person yet"); return; }
    const uint64_t p[2] = {g_ped_maker.made[0], g_ped_maker.made[1]};
    strip_ped(p, "undress the last spawned person", false);
}
// Undress rows (Player Appearance and Ped Models): the appearance natives run through larp's look wrappers (2026-12-06).
inline const char *look_note = " Goes through larp's look wrappers (new 2026-12-06, needs that larp).";
inline void undress_rows(std::vector<item> &v, bool p, bool x) {
    v.push_back(button("Undress Me", std::string("Takes your clothes off, whoever you are now: your look without clothing, as the shower does. Your look is kept for Dress Me Again.") + look_note,
                       [] { strip_me(); }, p && x && !g_look.busy()));
    v.push_back(button("Undress Nearest Person", std::string("Takes the clothes off the nearest person (30 m).") + look_note, [] { g_nearest_ped.start(3); },
                       p && x && !g_look.busy()));
    v.push_back(button("Undress Last Spawned Person", std::string("Takes the clothes off the person you spawned last.") + look_note, [] { undress_last_spawned(); },
                       p && x && !g_look.busy()));
    v.push_back(button("Dress Me Again", "Puts back the look you had before the last Undress Me.", [] { dress_again(); },
                       p && x && !g_look.busy()));
}

inline bool is_story_player(uint32_t def) { return def == perschar_jason || def == perschar_lucia; }

// Save Loadout: HAS_PED_GOT_WEAPON(ped, weapon, -1, 0) for every known weapon, a few per frame.
struct loadout_scan {
    int i = -1;
    call_once c;
    loadout cur;
    void start() {
        if (i >= 0) return;
        cur = {};
        char n[32];
        sprintf_s(n, "Loadout %zu", g_loadouts.size() + 1);
        cur.name = n;
        i = 0;
        note("reading your weapons...");
    }
    void tick() {
        if (i < 0) return;
        constexpr int total = static_cast<int>(sizeof(weapon_hashes) / sizeof(weapon_hashes[0]));
        uint64_t r[4];
        if (c.busy()) {
            const int s = c.poll(r);
            if (s == 0) return;
            if (s > 0 && (r[0] & 0xFF)) cur.weapons.push_back(weapon_hashes[i].hash);
            ++i;
        }
        if (i >= total) {
            g_loadouts.push_back(cur);
            store_save();
            note(cur.name + ": " + std::to_string(cur.weapons.size()) + " weapon(s) saved");
            i = -1;
            return;
        }
        c.post(find("HAS_PED_GOT_WEAPON"), {g_me.ped[0], g_me.ped[1], weapon_hashes[i].hash, static_cast<uint64_t>(-1), 0});
    }
};
inline loadout_scan g_scan;
inline void give(uint32_t w, bool equip) { g_queue.push_back({&give_weapon_async, give_weapon_args(g_me.ped, w, o.ammo, equip)}); }
inline void equip_loadout(const loadout &l) {
    for (uint32_t w : l.weapons) give(w, false);
    note("equipped " + l.name);
}

// Game loadouts: the weapon collections the scripts give with _GIVE_WEAPON_COLLECTION_TO_PED(ped, collection, 0x066532DD)
// (names not known: numbered by how often the scripts use them).
inline constexpr uint32_t game_loadouts[] = { // most used first (0xAFEF2A99: 211 script calls)
    0xAFEF2A99u, 0x8DB35C42u, 0xADBC0C67u, 0x9D5558E1u, 0x34C4B39Fu, 0x8085641Cu, 0xF2B974F6u, 0x9311DED4u, 0x836BDE17u,
    0xA44FE437u, 0x6741638Eu, 0xF522A594u, 0xAD8484F0u, 0x514C6E15u, 0x73AE481Au, 0x70485B49u, 0x1C4D8EFBu, 0xEDB7C986u,
    0xD7708FADu, 0xA0C88F2Du, 0x42602354u,
};

// ---------------------------------------------------------------- per frame

inline void tick() {
    if (!g_ch.get()) return;
    store_load();
    const bool p = g_me.have, x = g_m.experimental;
    const auto me = g_me.me();
    g_look.tick();
    g_outfit.tick();
    g_become.tick();
    g_chain.tick();
    g_nearest_ped.tick();
    g_anim.tick();
    g_guards.tick();
    g_scan.tick();
    g_ped_maker.tick();
    model_tick();
    aim_tick();
    jump_tick(x);
    force_gun_tick(x);
    if (slam_off_at && GetTickCount() > slam_off_at) {
        slam_off_at = 0;
        if (!o.god) g_ch.fire(find("SET_ENTITY_INVINCIBLE"), {me[0], me[1], 0});
    }
    o.h_god.set(find("SET_ENTITY_INVINCIBLE"), o.god && p, {me[0], me[1], 1}, 500);
    o.h_never.set(find("SET_MAX_WANTED_LEVEL"), o.never_wanted, {0}, 1000);
    o.h_never_clear.set(find("CLEAR_PLAYER_WANTED_LEVEL"), o.never_wanted && p, me, 1000);
    o.h_oxygen.set(find("SET_PED_MAX_TIME_UNDERWATER"), o.oxygen && p, {me[0], me[1], f32(100000.0f)}, 2000);
    o.h_ignore.set(find("SET_EVERYONE_IGNORE_PLAYER"), o.ignore && p && x, {me[0], me[1], 1}, 1000);
    o.h_clip.set(find("_SET_PED_INFINITE_AMMO_CLIP"), o.no_reload && p, {me[0], me[1], 1}, 1000);
    o.h_ammo.set(derived("SET_PED_INFINITE_AMMO"), o.unlimited_ammo && p && x, {me[0], me[1], 1}, 1000);
    // Move rate: on land the run setting, in water the swim setting (IS_PED_SWIMMING read while either is on).
    const bool any_swim = o.fast_swim || o.custom_swim;
    if (o.p_swim.step(find("IS_PED_SWIMMING"), me, 250, any_swim && p)) o.swimming = (o.p_swim.r[0] & 0xFF) != 0;
    float rate = 0.0f;
    if (any_swim && o.swimming) rate = o.custom_swim ? o.swim_speed : 1.49f;
    else if (o.fast_run || o.custom_move) rate = o.custom_move ? o.move_speed : 1.49f;
    o.h_rate.set(find("SET_PED_MOVE_RATE_OVERRIDE"), rate > 0.0f && p, {me[0], me[1], f32(rate)}, 100);
    static bool rate_was_on = false;
    if (rate_was_on && rate <= 0.0f && p) g_ch.fire(find("SET_PED_MOVE_RATE_OVERRIDE"), {me[0], me[1], f32(1.0f)});
    rate_was_on = rate > 0.0f;
}
inline bool reg_tick = vx::vmenu::register_tick([] { tick(); });

// ---------------------------------------------------------------- the pages

inline const char *arrow = "\xE2\x86\x92";
inline item go(const std::string &label, const std::string &desc, int pg, std::function<void()> before) {
    item it = button(label, desc, [pg, before] {
        if (before) before();
        vx::vmenu::g.sel[pg] = vx::vmenu::g.top[pg] = 0;
        vx::vmenu::g.stack.push_back(pg);
    });
    it.right = arrow;
    return it;
}

inline void page_root(std::vector<item> &v, bool, bool) {
    v.push_back(sub("Player Options", "Menu containing player options", P_PLAYER));
    v.push_back(sub("Ped Models", "Become another character: Jason, Lucia, the story cast and the game's people.", P_PEDS));
    v.push_back(sub("Player Appearance", "Outfits, copy a look, undress (strip) and dress again.", P_LOOK));
    v.push_back(sub("Saved Peds", "Save the character you are and become it again later.", P_SAVED_PEDS));
    v.push_back(sub("Weapon Options", "Weapons and ammo.", P_WEAPONS));
    v.push_back(sub("Weapon Loadouts", "Save your weapons and equip them again later.", P_LOADOUTS));
    v.push_back(sub("Game Loadouts", "The weapon sets the game's own missions give.", P_GAME_LOADOUTS));
}

inline void page_player(std::vector<item> &v, bool p, bool x) {
    const auto me = g_me.me();
    if (!g_note.empty()) v.push_back(status_row());
    v.push_back(header("Protection"));
    v.push_back(check("God Mode", "Nothing can hurt you.", &o.god, {}, p));
    v.push_back(check("No Ragdoll", "You do not fall over.", &o.no_ragdoll, [] { apply_ragdoll(); }, p));
    v.push_back(check("Invisible", "Others cannot see you.", &o.invisible,
                      [me] { g_ch.fire(find("SET_ENTITY_VISIBLE"), {me[0], me[1], o.invisible ? 0ull : 1ull}); }, p));
    v.push_back(check("Freeze Player", "You cannot move.", &o.frozen,
                      [me] { g_ch.fire(find("FREEZE_ENTITY_POSITION"), {me[0], me[1], o.frozen ? 1ull : 0ull}); }, p));
    v.push_back(check("Everyone Ignore Player", std::string("People and police take no notice of you.") + exp_note, &o.ignore,
                      [me] { if (!o.ignore) g_ch.fire(find("SET_EVERYONE_IGNORE_PLAYER"), {me[0], me[1], 0}); }, p && x));
    v.push_back(header("Movement"));
    v.push_back(check("Super Jump", std::string("Jump much higher and further than you normally could.") + exp_note, &o.super_jump, {}, p && x));
    v.push_back(check("Beast Mode", std::string("Leap even higher and further than super jump.") + exp_note, &o.beast, {}, p && x));
    v.push_back(check("Fast Run", "Run about one and a half times faster.", &o.fast_run, {}, p));
    v.push_back(check("Fast Swim", "Swim about one and a half times faster.", &o.fast_swim, {}, p));
    v.push_back(check("Custom Move Speed", "Use the move speed below on land.", &o.custom_move, {}, p));
    v.push_back(fslider("Move Speed", "Your move rate on land (1 = normal).", &o.move_speed, 0.5f, 3.0f, 0.1f));
    v.push_back(check("Custom Swim Speed", "Use the swim speed below in water.", &o.custom_swim, {}, p));
    v.push_back(fslider("Swim Speed", "Your move rate in water (1 = normal).", &o.swim_speed, 0.5f, 3.0f, 0.1f));
    v.push_back(check("Unlimited Oxygen", "Stay under water as long as you like.", &o.oxygen,
                      [me] { if (!o.oxygen) g_ch.fire(find("SET_PED_MAX_TIME_UNDERWATER"), {me[0], me[1], f32(-1.0f)}); }, p));
    v.push_back(header("Wanted Level"));
    v.push_back(check("Never Wanted", "The police never come after you.", &o.never_wanted,
                      [] { if (!o.never_wanted) g_ch.fire(find("SET_MAX_WANTED_LEVEL"), {5}); }, p));
    v.push_back(list("Set Wanted Level", std::string("Choose a level; No Wanted Level clears it.") + exp_note, &o.wanted,
                     {"No Wanted Level", "1", "2", "3", "4", "5"}, [] {
                         const auto m = g_me.me();
                         if (o.wanted == 0) g_ch.fire(find("CLEAR_PLAYER_WANTED_LEVEL"), m);
                         else if (g_m.experimental) g_ch.fire(derived("SET_PLAYER_WANTED_LEVEL"), {m[0], m[1], static_cast<uint64_t>(o.wanted)});
                     }));
    v.push_back(header("Health & Armor"));
    v.push_back(button("Heal Player", "Back to full health.", [] { heal(); }, p));
    v.push_back(button("Commit Suicide", "You die.", [me] { g_ch.fire(find("_FORCE_PED_DEATH"), {me[0], me[1], 0, 0, 0}); }, p));
    v.push_back(header("Appearance"));
    v.push_back(button("Clear Blood", "Removes the blood from you.", [me] { g_ch.fire(find("CLEAR_PED_BLOOD_DAMAGE"), me); }, p));
    v.push_back(button("Clean Player Clothes", "Removes the dirt from your clothes.", [me] { g_ch.fire(find("CLEAR_PED_ENV_DIRT"), me); }, p));
    v.push_back(button("Dry Player Clothes", "Dries you.", [me] { g_ch.fire(find("CLEAR_PED_WETNESS"), me); }, p));
    v.push_back(button("Wet Player Clothes", "Soaks you, as after the shower.", [me] {
        g_ch.fire(find("SET_PED_WETNESS_HEIGHT"), {me[0], me[1], f32(1.0f)});
        g_ch.fire(find("_SET_PED_WETNESS_AMOUNT"), {me[0], me[1], f32(1.0f)});
    }, p));
    v.push_back(sub("Intoxication Effects", "Make yourself drunk.", P_INTOX));
    v.push_back(header("Scenarios"));
    v.push_back(sub("Player Scenarios", "Animations and dances.", P_SCENARIOS));
    v.push_back(button("Force Stop Scenario", "Stops what you are playing.", [] { stop_scenario(); }, p));
    v.push_back(header("Extras"));
    v.push_back(sub("Superpowers", "Force gun, ground slam, moon gravity, possess people.", P_POWERS));
    v.push_back(sub("Bodyguards", "People who follow you and fight for you.", P_GUARDS));
}

inline void apply_intox() {
    g_ch.fire(find("_SET_PED_DRUNKNESS"), {g_me.ped[0], g_me.ped[1], o.intox ? 1ull : 0ull, f32(o.intox ? o.intox_level : 0.0f)});
}
inline void page_intox(std::vector<item> &v, bool p, bool) {
    v.push_back(check("Enabled", "Turns the effect on.", &o.intox, [] { apply_intox(); }, p));
    v.push_back(fslider("Screen Effects Strength", "How drunk you are.", &o.intox_level, 0.1f, 1.0f, 0.1f, [] { if (o.intox) apply_intox(); }));
}

inline void page_scenarios(std::vector<item> &v, bool p, bool x) {
    if (!g_note.empty()) v.push_back(status_row());
    v.push_back(check("Loop", "Play the animation again and again.", &g_anim.loop));
    v.push_back(button("Force Stop Scenario", "", [] { stop_scenario(); }, p));
    v.push_back(button("Play From Clipboard", std::string("Copy \"dictionary clip\" (space separated), then press this.") + exp_note, [] {
        const std::string s = clipboard_text();
        const size_t sp = s.find_last_of(' ');
        if (sp == std::string::npos) { note("clipboard: need \"dictionary clip\""); return; }
        g_anim.play(s.substr(0, sp).c_str(), s.substr(sp + 1).c_str(), s.substr(sp + 1));
    }, p && x));
    for (const auto &a : anims) {
        const anim_entry e = a;
        v.push_back(button(e.label, std::string(e.dict) + exp_note, [e] { g_anim.play(e.dict, e.clip, e.label); }, p && x));
    }
}

inline void page_powers(std::vector<item> &v, bool p, bool x) {
    if (!g_note.empty()) v.push_back(status_row());
    v.push_back(check("Force Gun", std::string("What you shoot at is thrown away from you.") + exp_note, &o.force_gun, {}, p && x));
    v.push_back(button("Push What I Aim At", std::string("Aim, then press this.") + exp_note, [] { aim_push(); }, p && x));
    v.push_back(islider("Ground Slam Type", "The explosion type of the slam.", &o.slam_type, 0, 40, 1));
    v.push_back(button("Ground Slam", std::string("A blast at your feet (you are protected for a moment).") + exp_note, [] { ground_slam(); }, p && x));
    v.push_back(check("Moon Gravity", std::string("Jump and fall like on the moon.") + exp_note, &o.moon,
                      [] { g_ch.fire(find("SET_PED_GRAVITY"), {g_me.ped[0], g_me.ped[1], o.moon ? 0ull : 1ull}); }, p && x));
    v.push_back(button("Sky Drop", "500 m up.", [] { teleport({g_me.pos.x, g_me.pos.y, g_me.pos.z + 500.0f}); }, p));
    v.push_back(button("Possess Nearest Ped", std::string("Take over the nearest person (30 m).") + exp_note, [] { g_nearest_ped.start(1); }, p && x));
    v.push_back(button("Return To My Character", std::string("Back into the body you left.") + exp_note, [] { return_to_me(); },
                       p && x && has(g_home)));
}

inline void page_guards(std::vector<item> &v, bool p, bool x) {
    if (!g_note.empty()) v.push_back(status_row());
    std::vector<std::string> names(std::begin(guard_defs), std::end(guard_defs));
    v.push_back(list("Bodyguard", "Who to spawn.", &g_guards.pick, names));
    v.push_back(button("Spawn Bodyguard", std::string("Joins your group, follows you and fights.") + exp_note, [] {
        const char *n = guard_defs[g_guards.pick];
        g_guards.spawn(joaat(n), n);
    }, p && x && !g_guards.waiting && !g_peds.step));
    char r[16];
    sprintf_s(r, "%zu", g_guards.peds.size());
    item cnt = button("Bodyguards", "", {}, false);
    cnt.right = r;
    v.push_back(cnt);
    v.push_back(button("Delete Bodyguards", std::string("Removes the bodyguards you spawned.") + exp_note, [] { g_guards.remove_all(); },
                       p && x && !g_guards.peds.empty()));
}

// Ped Models: the story characters (become by their persistent character), "Spawn Ped By Name" (a model name from the
// clipboard, SET_PLAYER_MODEL), and every persistent-character definition by category (spawned, then possessed).
inline int g_ped_cat = 0;
inline std::string g_ped_filter;

// Every ped model of this build (ped_models.inc: chiev-vi's list, 863 models, each key = model_id(name)).
inline const PedModelPick *ped_by_model(const std::string &s) {
    for (const auto &m : kPedModels)
        if (_stricmp(m.model, s.c_str()) == 0) return &m;
    return nullptr;
}
constexpr int ped_story_group = 0, ped_first_animal_group = 4; // kPedGroups: 0 story, 1 characters, 2 men, 3 women, 4.. animals
// A model name from the clipboard: only the game's own ped models (a wrong name would wait 15 s for a load that never comes).
inline void ped_by_name(bool become) {
    const std::string s = clipboard_text();
    if (s.empty()) { note("the clipboard is empty"); return; }
    const PedModelPick *m = ped_by_model(s);
    if (!m) { note("\"" + s + "\" is not a ped model of this game (All People & Animals lists them)"); return; }
    if (become) spawn_and_become(m->key, m->name);
    else g_ped_maker.start(m->key, m->name);
}

inline void page_peds(std::vector<item> &v, bool p, bool x) {
    if (!g_note.empty()) v.push_back(status_row());
    v.push_back(sub("All People & Animals (" + std::to_string(std::size(kPedModels)) + ")",
                    "Every person and animal model of the game, by group: press one and they appear in front of you and you become them.",
                    P_PED_GROUPS));
    v.push_back(button(g_ped_filter.empty() ? std::string("Filter") : "Filter: " + g_ped_filter,
                       "Copy a word, then press this: the lists show only names with it (press again with an empty clipboard to clear).",
                       [] { g_ped_filter = clipboard_text(); note(g_ped_filter.empty() ? "filter cleared" : "filter: " + g_ped_filter); }));
    v.push_back(button("Become Nearest Person", std::string("You take over the nearest person (30 m); your character stays there.") + exp_note,
                       [] { g_nearest_ped.start(1); }, p && x));
    v.push_back(button("Back To My Character", "Back into your own character, brought to you.", [] { return_to_me(); }, p && x && has(g_home)));
    v.push_back(button("Become Ped By Name", std::string("Copy a ped model name (e.g. cs_cal, cs_boobie_ike, player_story000_00), then press this: that person appears in front of you and you become them.") + exp_note,
                       [] { ped_by_name(true); }, p && x && !g_ped_maker.step));
    v.push_back(button("Spawn A Copy Of Me", std::string("A person with your model, 2 m in front of you.") + exp_note,
                       [] { g_ped_maker.copy_me(); }, p && x && !g_ped_maker.step));
    v.push_back(button("Spawn Ped By Name Beside Me", std::string("Copy a ped model name (e.g. cs_cal), then press this: that person appears in front of you.") + exp_note,
                       [] { ped_by_name(false); }, p && x && !g_ped_maker.step));
    undress_rows(v, p, x);
    v.push_back(sub("Story Characters (VI)", "Jason and Lucia.", P_STORY));
    v.push_back(sub("Story Records (Rarely Works)",
                    "The game's character records. Only characters the story has already made can be spawned this way; "
                    "use All People & Animals instead.",
                    P_PED_RECORDS));
}

// The persistent-character records by category (moved off Ped Models 2026-12-06: their category names, e.g. "Story
// Characters" and "Animals", were taken for the model list; most of them do nothing until the story made them).
inline void page_ped_records(std::vector<item> &v, bool, bool) {
    if (!g_note.empty()) v.push_back(status_row());
    const int ncat = static_cast<int>(sizeof(perschar_categories) / sizeof(perschar_categories[0]));
    for (int c = 0; c < ncat; ++c)
        v.push_back(go(perschar_categories[c], "Character records of this kind (only those the story has made appear).", P_PED_CAT,
                       [c] { g_ped_cat = c; }));
}

inline void page_story(std::vector<item> &v, bool p, bool x) {
    if (!g_note.empty()) v.push_back(status_row());
    v.push_back(button("Jason", std::string("Become Jason (his own character, as the game's switch does).") + exp_note, [] { become_jason(); },
                       p && x && !g_become.step));
    v.push_back(button("Jason (Undressed)", std::string("Become Jason, then strip to the body.") + exp_note, [] { jason_naked(); },
                       p && x && !g_become.step && !g_look.busy()));
    v.push_back(button("Lucia", std::string("Become Lucia.") + exp_note, [] { become_lucia(); }, p && x && !g_become.step));
    struct m { const char *label, *name; };
    // The game has no cs_/ig_ models for Jason and Lucia (not in ped_models.inc): only their player models.
    static const m models[] = {{"Jason (Model Only)", "player_story000_01"}, {"Lucia (Model Only)", "player_story000_00"}};
    for (const auto &e : models) {
        const uint64_t id = model_id(e.name);
        const std::string label = e.label;
        v.push_back(button(e.label, std::string("A person with model ") + e.name + " appears in front of you and you become them." + exp_note,
                           [id, label] { spawn_and_become(id, label); }, p && x && !g_ped_maker.step));
    }
    v.push_back(header("Spawn Beside You"));
    for (const auto &e : models) {
        const uint64_t id = model_id(e.name);
        const std::string label = e.label;
        v.push_back(button("Spawn " + label, std::string("A person with model ") + e.name + ", 2 m in front of you." + exp_note,
                           [id, label] { g_ped_maker.start(id, label); }, p && x && !g_ped_maker.step));
    }
}

inline bool contains_ci(const char *hay, const std::string &needle) {
    if (needle.empty()) return true;
    const size_t n = std::strlen(hay);
    for (size_t i = 0; i + needle.size() <= n; ++i) {
        size_t k = 0;
        for (; k < needle.size(); ++k) {
            char a = hay[i + k], b = needle[k];
            if (a >= 'A' && a <= 'Z') a = static_cast<char>(a + 32);
            if (b >= 'A' && b <= 'Z') b = static_cast<char>(b + 32);
            if (a != b) break;
        }
        if (k == needle.size()) return true;
    }
    return false;
}

inline void page_ped_cat(std::vector<item> &v, bool p, bool x) {
    if (!g_note.empty()) v.push_back(status_row());
    const char *cat = perschar_categories[g_ped_cat];
    int shown = 0;
    for (const auto &pc : perschars) {
        if (std::strcmp(pc.category, cat) != 0) continue;
        if (!contains_ci(pc.label, g_ped_filter) && !contains_ci(pc.name, g_ped_filter)) continue;
        const uint32_t def = pc.hash;
        const std::string label = pc.label;
        v.push_back(button(label, std::string("Become ") + pc.name + "." + exp_note, [def, label] { g_become.start(def, 0, label); },
                           p && x && !g_become.step));
        if (++shown >= 400) break;
    }
    if (!shown) v.push_back(button("No ped models", "", {}, false));
}

// All People & Animals: the groups (with how many models match the filter), then one group's models. Enter makes the
// person 2 m in front of you (ped_maker, the game's ped wrapper) and, in Become mode, switches you into them
// (the game's own switch, CHANGE_PLAYER_PED). Back To My Character returns.
inline int g_ped_group = 0;
inline int g_ped_mode = 0; // 0 become them, 1 only spawn them beside me
inline bool ped_pick_shown(const PedModelPick &m) { return contains_ci(m.name, g_ped_filter) || contains_ci(m.model, g_ped_filter); }

inline void page_ped_groups(std::vector<item> &v, bool p, bool x) {
    if (!g_note.empty()) v.push_back(status_row());
    v.push_back(list("Pressing One", "What pressing a person in the lists does.", &g_ped_mode, {"Becomes Them", "Spawns Them Beside Me"}));
    v.push_back(button(g_ped_filter.empty() ? std::string("Filter") : "Filter: " + g_ped_filter,
                       "Copy a word (e.g. cal, cop, deer), then press this: the groups show only names with it (press again with an empty clipboard to clear).",
                       [] { g_ped_filter = clipboard_text(); note(g_ped_filter.empty() ? "filter cleared" : "filter: " + g_ped_filter); }));
    v.push_back(button("Back To My Character", "Back into your own character, brought to you.", [] { return_to_me(); }, p && x && has(g_home)));
    const int ng = static_cast<int>(std::size(kPedGroups));
    int total = 0;
    for (int gi = 0; gi < ng; ++gi) {
        int n = 0;
        for (const auto &m : kPedModels) n += (m.group == gi && ped_pick_shown(m)) ? 1 : 0;
        if (!n) continue;
        total += n;
        std::string desc = gi == ped_story_group ? "Jason's and Lucia's player models."
                           : gi < ped_first_animal_group ? "People of the game."
                                                         : "Animals. Becoming an animal is untested: it may not work, or you may not be able to move.";
        v.push_back(go(std::string(kPedGroups[gi]) + " (" + std::to_string(n) + ")", desc, P_PED_LIST, [gi] { g_ped_group = gi; }));
    }
    if (!total) v.push_back(button("No model has \"" + g_ped_filter + "\"", "Press Filter with an empty clipboard to clear it.", {}, false));
}

inline void page_ped_list(std::vector<item> &v, bool p, bool x) {
    if (!g_note.empty()) v.push_back(status_row());
    const bool become = g_ped_mode == 0;
    for (const auto &m : kPedModels) {
        if (m.group != g_ped_group || !ped_pick_shown(m)) continue;
        const uint64_t key = m.key;
        const std::string name = m.name;
        v.push_back(button(name,
                           std::string(become ? "Appears 2 m in front of you and you become them. Model " : "Appears 2 m in front of you. Model ") +
                               m.model + "." + exp_note,
                           [key, name, become] {
                               if (become) spawn_and_become(key, name);
                               else g_ped_maker.start(key, name);
                           },
                           p && x && !g_ped_maker.step));
    }
}

// Player Appearance: this build has no component variations (no SET_PED_COMPONENT_VARIATION); a look is changed with
// appearance requests and outfits.
inline int g_outfit_n = 0;
inline void page_look(std::vector<item> &v, bool p, bool x) {
    if (!g_note.empty()) v.push_back(status_row());
    undress_rows(v, p, x);
    v.push_back(button("Copy Outfit Of Nearest Ped", std::string("You wear what the nearest person wears.") + look_note, [] { g_nearest_ped.start(2); },
                       p && x && !g_look.busy()));
    v.push_back(button("Copy Look Of Nearest Ped", std::string("Their whole look (hair and body too).") + look_note, [] { g_nearest_ped.start(4); },
                       p && x && !g_look.busy()));
    v.push_back(sub("Outfits", "The model's numbered outfits (outfit_00 ...).", P_OUTFITS));
    v.push_back(header("Jason & Lucia"));
    v.push_back(button("Clear Jason's Saved Hat", std::string("Clears his remembered hat slot: the hat stays on now and is gone the next time the game dresses him.") + exp_note,
                       [] { g_ch.fire(&head_slot_clear, {perschar_jason, 0}); note("Jason's saved hat cleared (shows next time he is dressed)"); }, p && x));
    v.push_back(button("Clear Lucia's Saved Hat", std::string("Clears her remembered hat slot: the hat stays on now and is gone the next time the game dresses her.") + exp_note,
                       [] { g_ch.fire(&head_slot_clear, {perschar_lucia, 0}); note("Lucia's saved hat cleared (shows next time she is dressed)"); }, p && x));
}

inline void page_outfits(std::vector<item> &v, bool p, bool x) {
    if (!g_note.empty()) v.push_back(status_row());
    v.push_back(islider("Outfit Number", "outfit_00 is the model's default; not every model has every number.", &g_outfit_n, 0, 60, 1));
    v.push_back(button("Wear Outfit", std::string("Loads the outfit for your ped and puts it on.") + async_off, [] {
        char n[32];
        sprintf_s(n, "outfit_%02d", g_outfit_n);
        g_outfit.start(g_me.ped, joaat(n), n);
    }, false));
    v.push_back(button("Set As Jason's Outfit", std::string("The story character's outfit (_SET_PERSCHAR_OUTFIT).") + exp_note, [] {
        char n[32];
        sprintf_s(n, "outfit_%02d", g_outfit_n);
        set_outfit(perschar_jason, joaat(n));
    }, p && x));
    v.push_back(button("Set As Lucia's Outfit", std::string("The story character's outfit (_SET_PERSCHAR_OUTFIT).") + exp_note, [] {
        char n[32];
        sprintf_s(n, "outfit_%02d", g_outfit_n);
        set_outfit(perschar_lucia, joaat(n));
    }, p && x));
    v.push_back(button("Random Outfit", std::string("A random outfit number.") + exp_note, [] {
        g_outfit_n = static_cast<int>(GetTickCount() % 11);
        char n[32];
        sprintf_s(n, "outfit_%02d", g_outfit_n);
        g_outfit.start(g_me.ped, joaat(n), n);
    }, p && x && !g_outfit.step));
}

inline void page_saved_peds(std::vector<item> &v, bool p, bool) {
    if (!g_note.empty()) v.push_back(status_row());
    v.push_back(button("Save Current Ped", "Saves the character you are now.", [] { save_current_ped(); }, p));
    if (g_saved_peds.empty()) v.push_back(button("Nothing Saved Yet", "", {}, false));
    for (int i = 0; i < static_cast<int>(g_saved_peds.size()); ++i) {
        char r[24];
        sprintf_s(r, "%016llX", static_cast<unsigned long long>(g_saved_peds[i].model));
        item it = go(g_saved_peds[i].name, std::string("Model ") + r, P_SAVED_PED, [i] { g_saved_pick = i; });
        v.push_back(it);
    }
}
inline void page_saved_ped(std::vector<item> &v, bool p, bool x) {
    if (g_saved_pick < 0 || g_saved_pick >= static_cast<int>(g_saved_peds.size())) { v.push_back(button("Nothing Saved Yet", "", {}, false)); return; }
    const saved_ped sp = g_saved_peds[g_saved_pick];
    v.push_back(button("Become This Ped", std::string("Become this character.") + exp_note, [sp] { spawn_saved(sp); }, p && x));
    v.push_back(button("Spawn Beside Me", std::string("A person with this model, 2 m in front of you.") + exp_note,
                       [sp] { g_ped_maker.start(sp.model, sp.name); }, p && x && !g_ped_maker.step));
    v.push_back(button("Replace With Current Ped", "Saves the character you are now in this place.", [] {
        g_saved_peds.erase(g_saved_peds.begin() + g_saved_pick);
        save_current_ped();
        vx::vmenu::g.stack.pop_back();
    }, p));
    v.push_back(button("Delete", "", [] {
        g_saved_peds.erase(g_saved_peds.begin() + g_saved_pick);
        store_save();
        vx::vmenu::g.stack.pop_back();
    }));
}

inline int g_weapon_cat = 0, g_weapon_pick = 0;
inline void page_weapons(std::vector<item> &v, bool p, bool x) {
    if (!g_note.empty()) v.push_back(status_row());
    v.push_back(button("Get All Weapons", std::string("Every weapon the game's scripts use.") + exp_note, [] {
        for (const auto &w : weapon_hashes) give(w.hash, false);
        note("giving all weapons...");
    }, p && x));
    v.push_back(button("Remove All Ammo", "Empties every weapon (this build has no remove-all-weapons native).",
                       [] { g_ch.fire(find("_REMOVE_ALL_PED_AMMO"), g_me.me()); }, p));
    v.push_back(check("Unlimited Ammo", std::string("Your ammo never runs out.") + exp_note, &o.unlimited_ammo, {}, p && x));
    v.push_back(check("No Reload", "Never reload.", &o.no_reload, [] {
        if (!o.no_reload) g_ch.fire(find("_SET_PED_INFINITE_AMMO_CLIP"), {g_me.ped[0], g_me.ped[1], 0});
    }, p));
    v.push_back(islider("Set All Ammo Count", "The ammo amount used below and when weapons are given.", &o.ammo, 0, 9999, 50));
    v.push_back(button("Refill All Ammo", "Sets every ammo type to the amount above.", [] {
        for (const auto &t : ammo_types)
            g_ch.fire(find("SET_PED_AMMO_BY_TYPE"), {g_me.ped[0], g_me.ped[1], t.hash, static_cast<uint64_t>(o.ammo), ammo_reason});
    }, p));
    v.push_back(button("Spawn Weapon By Name", std::string("Copy a weapon spec name (e.g. WEAPONSPEC_PISTOL_POLYMER), then press this.") + exp_note, [] {
        std::string s = clipboard_text();
        if (s.empty()) { note("the clipboard is empty"); return; }
        if (!contains_ci(s.c_str(), "weaponspec_")) s = "WEAPONSPEC_" + s;
        give(joaat(s.c_str()), true);
        note("giving " + s);
    }, p && x));
    v.push_back(header("Weapon Categories"));
    const int ncat = static_cast<int>(sizeof(weapon_categories) / sizeof(weapon_categories[0]));
    for (int c = 0; c < ncat; ++c) v.push_back(go(weapon_categories[c], "", P_WEAPON_CAT, [c] { g_weapon_cat = c; }));
    v.push_back(sub("Parachute Options", "", P_PARACHUTE));
}
inline void page_weapon_cat(std::vector<item> &v, bool, bool) {
    int shown = 0;
    for (int i = 0; i < static_cast<int>(sizeof(weapon_hashes) / sizeof(weapon_hashes[0])); ++i) {
        if (std::strcmp(weapon_hashes[i].category, weapon_categories[g_weapon_cat]) != 0) continue;
        v.push_back(go(weapon_hashes[i].name, "", P_WEAPON, [i] { g_weapon_pick = i; }));
        ++shown;
    }
    if (!shown) v.push_back(button("No weapons", "", {}, false));
}
inline void page_weapon(std::vector<item> &v, bool p, bool x) {
    const uint32_t w = weapon_hashes[g_weapon_pick].hash;
    v.push_back(button("Equip Weapon", std::string("Gives it to you and puts it in your hands.") + exp_note, [w] { give(w, true); }, p && x));
    v.push_back(button("Refill Ammo", std::string("Gives it again with the ammo amount of Weapon Options.") + exp_note, [w] { give(w, false); }, p && x));
    v.push_back(button("Tint: no native on this build", "", {}, false));
}
inline void page_parachute(std::vector<item> &v, bool p, bool) {
    v.push_back(button("Open Parachute", "Opens your parachute while falling (FORCE_PED_TO_OPEN_PARACHUTE).",
                       [] { g_ch.fire(find("FORCE_PED_TO_OPEN_PARACHUTE"), g_me.me()); }, p));
}

inline void page_loadouts(std::vector<item> &v, bool p, bool) {
    if (!g_note.empty()) v.push_back(status_row());
    v.push_back(button("Save Loadout", "Saves the weapons you carry now.", [] { g_scan.start(); }, p && g_scan.i < 0));
    v.push_back(header("Saved Loadouts"));
    if (g_loadouts.empty()) v.push_back(button("No saved loadouts", "", {}, false));
    for (int i = 0; i < static_cast<int>(g_loadouts.size()); ++i) {
        item it = go(g_loadouts[i].name, std::to_string(g_loadouts[i].weapons.size()) + " weapon(s)", P_LOADOUT, [i] { g_loadout_pick = i; });
        v.push_back(it);
    }
}
inline void page_loadout(std::vector<item> &v, bool p, bool x) {
    if (g_loadout_pick < 0 || g_loadout_pick >= static_cast<int>(g_loadouts.size())) { v.push_back(button("No saved loadouts", "", {}, false)); return; }
    const loadout l = g_loadouts[g_loadout_pick];
    v.push_back(button("Equip Loadout", std::string("Gives you these weapons.") + exp_note, [l] { equip_loadout(l); }, p && x));
    v.push_back(button("Replace Loadout", "Saves the weapons you carry now instead.", [] {
        g_loadouts.erase(g_loadouts.begin() + g_loadout_pick);
        g_scan.start();
        vx::vmenu::g.stack.pop_back();
    }, p && g_scan.i < 0));
    v.push_back(button("Delete Loadout", "", [] {
        g_loadouts.erase(g_loadouts.begin() + g_loadout_pick);
        store_save();
        vx::vmenu::g.stack.pop_back();
    }));
}

inline void page_game_loadouts(std::vector<item> &v, bool p, bool) {
    if (!g_note.empty()) v.push_back(status_row());
    int n = 0;
    for (const uint32_t h : game_loadouts) {
        char label[48], desc[96];
        sprintf_s(label, "Game Loadout %d", ++n);
        sprintf_s(desc, "A weapon set the game's scripts give (%08X).", h);
        v.push_back(button(label, desc, [h] {
            g_ch.fire(find("_GIVE_WEAPON_COLLECTION_TO_PED"), {g_me.ped[0], g_me.ped[1], h, 0x066532DDu});
            note("loadout given");
        }, p));
    }
}

// ---------------------------------------------------------------- registration

inline bool reg_main = vx::vmenu::register_main([](std::vector<item> &v, bool, bool) {
    v.push_back(sub("Player Related Options", "Player options, ped models, appearance, weapons and loadouts.", P_ROOT));
});
inline bool reg_pages = [] {
    using vx::vmenu::register_page;
    register_page(P_ROOT, "Player Related Options", page_root);
    register_page(P_PLAYER, "Player Options", page_player);
    register_page(P_INTOX, "Intoxication Effects", page_intox);
    register_page(P_SCENARIOS, "Player Scenarios", page_scenarios);
    register_page(P_POWERS, "Superpowers", page_powers);
    register_page(P_GUARDS, "Bodyguards", page_guards);
    register_page(P_PEDS, "Ped Models", page_peds);
    register_page(P_STORY, "Story Characters", page_story);
    register_page(P_PED_CAT, "Ped Models", page_ped_cat);
    register_page(P_PED_GROUPS, "All People & Animals", page_ped_groups);
    register_page(P_PED_LIST, "People & Animals", page_ped_list);
    register_page(P_PED_RECORDS, "Story Records", page_ped_records);
    register_page(P_LOOK, "Player Appearance", page_look);
    register_page(P_OUTFITS, "Outfits", page_outfits);
    register_page(P_SAVED_PEDS, "Saved Peds", page_saved_peds);
    register_page(P_SAVED_PED, "Saved Ped", page_saved_ped);
    register_page(P_WEAPONS, "Weapon Options", page_weapons);
    register_page(P_WEAPON_CAT, "Weapon Categories", page_weapon_cat);
    register_page(P_WEAPON, "Weapon", page_weapon);
    register_page(P_PARACHUTE, "Parachute Options", page_parachute);
    register_page(P_LOADOUTS, "Weapon Loadouts", page_loadouts);
    register_page(P_LOADOUT, "Manage Loadout", page_loadout);
    register_page(P_GAME_LOADOUTS, "Game Loadouts", page_game_loadouts);
    return true;
}();

} // namespace vx::vi::self
