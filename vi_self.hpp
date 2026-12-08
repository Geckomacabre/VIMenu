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
#include <iterator>
#include <string>
#include <vector>
#include "vmenu.hpp"
#include "natives_any.hpp"
#include "ped_models.inc"
#include "vi_temper.hpp"
#include "vi_addr.hpp"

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
    P_PLAYER = 110, P_INTOX = 111, P_SCENARIOS = 112, P_POWERS = 113, P_GUARDS = 114, P_TEMPER = 115,
    P_PEDS = 120, P_PED_CAT = 121, P_STORY = 122, P_PED_GROUPS = 123, P_PED_LIST = 124, P_PED_RECORDS = 125,
    P_LOOK = 130, P_OUTFITS = 131, P_CLOTHES = 132, P_CLOTHES_CAT = 133,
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
inline uint64_t g_animal_model = 0; // the animal you became from this menu, 0 while a person
// Spawns a person with `model` in front of you, then switches you into them (ped_maker below).
inline void spawn_and_become(uint64_t model, const std::string &name);
// The persistent character of a definition (native.ysc.cs:35587 with Player_Jason / Player_Lucia).
inline constexpr nat::native get_perschar = {"_GET_PERSISTENT_CHARACTER (0xCFF4391AEED220A9)", 0xCFF4391AEED220A9ull, 0x04BD3B00u, 1, 2, "scripts: (definition) -> perschar"};
// The other story character's ped (idea from ViceHook, MIT): natives_more.hpp has this hash and handler as
// "_GET_LOCAL_PLAYER" (derived, 0 in, 2 out); ViceHook and modpapi/scripthook-vi's trainer (docs/TRAINER.md, runs 23-24, a plugin) call it
// VI_GET_SECONDARY_PLAYER_PED: the story character you are not playing, a ped that always exists, parked off the map
// when not in the scene. Same counts here; not run by us yet, so Experimental. An answer equal to your own ped (our
// name's reading, "local player") is taken as no other character.
inline constexpr nat::native secondary_player_ped = {"VI_GET_SECONDARY_PLAYER_PED (_GET_LOCAL_PLAYER)", 0xDA47D31E9BE29968ull, 0x04500980u, 0, 2,
                                                     "natives_more + modpapi trainer runs 23-24: () -> ped (2)"};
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

// ---------------------------------------------------------------- read-backs for the log

// After a toggle, what the game holds, read once and logged in one line ("vimenu: check <what>: ..."): the proof for
// the next test. _GET_ENTITY_CAN_BE_DAMAGED (b99f876b handler 0x3C09B60) answers 1 while bit 0x10 of the entity's
// damage flags is clear: the bit SET_ENTITY_CAN_BE_DAMAGED sets (no script calls the read).
inline void (*g_diag_log)(const char *) = nullptr;
struct diag_read { const char *label; const nat::native *n; std::vector<uint64_t> args; char fmt; }; // fmt b bool, i int, v vector
struct diag_job { std::string what; DWORD at; std::vector<diag_read> reads; size_t i; std::string out; DWORD posted; };
inline std::vector<diag_job> g_diag;
inline call_once g_diag_call;
inline void diag_after(const std::string &what, DWORD ms, std::vector<diag_read> reads) {
    if (g_diag.size() < 16) g_diag.push_back({what, GetTickCount() + ms, std::move(reads), 0, {}, 0});
}
inline diag_read rd_damageable(const uint64_t e[2]) { return {"can be damaged", find("_GET_ENTITY_CAN_BE_DAMAGED"), {e[0], e[1]}, 'b'}; }
inline diag_read rd_health(const uint64_t e[2]) { return {"health", find("GET_ENTITY_HEALTH"), {e[0], e[1]}, 'i'}; }
inline diag_read rd_max_health(const uint64_t e[2]) { return {"max health", find("GET_ENTITY_MAX_HEALTH"), {e[0], e[1], 0}, 'i'}; }
inline diag_read rd_dead(const uint64_t e[2]) { return {"dead", find("IS_ENTITY_DEAD"), {e[0], e[1]}, 'b'}; }
// _IS_ENTITY_FROZEN reads the entity's byte +0x36 bit 1 (0x20842F0); whether a ped's freeze set drives it is unproven.
inline diag_read rd_frozen(const uint64_t e[2]) { return {"entity frozen flag", find("_IS_ENTITY_FROZEN"), {e[0], e[1]}, 'b'}; }
inline diag_read rd_in_air(const uint64_t e[2]) { return {"in air", find("IS_ENTITY_IN_AIR"), {e[0], e[1]}, 'b'}; }
// GET_ENTITY_VELOCITY's third cell -1 is the whole entity: its helper (b99f876b 0xA9D5A0) tests `cmp edi, -1` for it.
inline diag_read rd_velocity(const uint64_t e[2]) { return {"velocity", find("GET_ENTITY_VELOCITY"), {e[0], e[1], static_cast<uint64_t>(-1)}, 'v'}; }
inline diag_read rd_thread() { return {"script thread", find("GET_ID_OF_THIS_THREAD"), {}, 'i'}; }
inline void diag_tick() {
    if (g_diag.empty()) return;
    diag_job &j = g_diag.front();
    const DWORD now = GetTickCount();
    if (now < j.at) return;
    auto add = [&j](const std::string &s) { j.out += (j.out.empty() ? "" : ", ") + s; };
    if (g_diag_call.busy()) {
        uint64_t r[4];
        const int s = g_diag_call.poll(r);
        if (s == 0 && now < j.posted + 3000) return;
        if (s == 0) g_diag_call.cancel();
        const diag_read &d = j.reads[j.i];
        char b[96];
        if (s <= 0) std::snprintf(b, sizeof(b), "%s ?", d.label);
        else if (d.fmt == 'b') std::snprintf(b, sizeof(b), "%s %d", d.label, static_cast<int>(r[0] & 0xFF));
        else if (d.fmt == 'i') std::snprintf(b, sizeof(b), "%s %d", d.label, static_cast<int32_t>(r[0]));
        else { const vec v = unpack(r); std::snprintf(b, sizeof(b), "%s (%.1f, %.1f, %.1f)", d.label, v.x, v.y, v.z); }
        add(b);
        ++j.i;
    }
    while (j.i < j.reads.size() && !j.reads[j.i].n) { add(std::string(j.reads[j.i].label) + " n/a"); ++j.i; }
    if (j.i < j.reads.size()) {
        if (g_diag_call.post(j.reads[j.i].n, j.reads[j.i].args)) j.posted = now;
        return;
    }
    if (g_diag_log) g_diag_log(("vimenu: check " + j.what + ": " + j.out).c_str());
    g_diag.erase(g_diag.begin());
}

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
// One piece off, as the game takes a slot off (0x947D998BD81F7AC1.ysc.cs:1348606-1348699): the full look captured,
// then _0xE046A2B252AF148F(req, slot) empties the slot and _0x445E49C55E96BD9E(req, {0, 0}, ped, 0) as the game follows
// it, then finalize and apply as any look. The slot is joaat of the garment noun ("hats", "jackets", ...).
inline constexpr nat::native look_remove_slot = {"_REMOVE_LOOK_SLOT (0xE046A2B252AF148F)", 0xE046A2B252AF148Full, 0x03E8F170u, 2, 1, "scripts: (request, slot) -> bool"};
inline constexpr nat::native look_settle = {"_0x445E49C55E96BD9E", 0x445E49C55E96BD9Eull, 0x03E84630u, 5, 1, "scripts: (request, key, ped (2), 0)"};
// One piece on (Clothing picker, vi_clothes.hpp): the full look captured, then _0x702229C7017811F7(req, key) adds the
// item or replaces what is in its slot (key = item | variant << 32, the 8-byte record of a request's item list: native
// func_02151F, 0x5A0F5200818021F8.ysc.cs:11641-11660), then finalize and apply as any look. Scripts' wrapper: 2 in, 1 out.
inline constexpr nat::native look_add_item = {"_0x702229C7017811F7 (add/replace item)", 0x702229C7017811F7ull, 0x03E82810u, 2, 1, "scripts: (request, key {item, variant}) -> bool"};
struct look_job {
    uint64_t add_key = 0;     // with mode 2: this item put on before the look is applied back (logged "vimenu: clothing:")
    uint32_t remove_slot = 0; // with mode 2: this slot emptied before the look is applied back
    std::vector<uint32_t> remove_slots; // with mode 2: these slots emptied, one call each, before the look is applied back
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
    std::string trace;       // a wear's calls and answers, logged in one line when it ends
    size_t rs_i = 0;         // remove_slots: the next one, and how many the game said it emptied
    int rs_taken = 0;

    void add(const look_job &job) { todo.push_back(job); }
    bool busy() const { return step != 0 || !todo.empty(); }
    void finish(const std::string &msg, bool release) {
        if (j.add_key && g_diag_log) {
            const std::string end = msg.rfind(j.what + ": ", 0) == 0 ? msg.substr(j.what.size() + 2) : msg;
            g_diag_log(("vimenu: clothing: " + j.what + ": " + trace + " -> " + end).c_str());
        }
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
            trace.clear();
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
            {
                char t[48];
                sprintf_s(t, "request %X", req);
                trace = t;
            }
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
            if (j.remove_slot) {
                g_ch.fire(&look_remove_slot, {req, j.remove_slot});
                g_ch.fire(&look_settle, {req, 0, j.dst[0], j.dst[1], 0});
            }
            if (!j.remove_slots.empty()) { // the slots emptied one by one (step 8), then finalize
                rs_i = 0;
                rs_taken = 0;
                step = 8;
                return;
            }
            if (j.add_key) {             // the piece put on: its answer is read (step 7) before the finalize
                trace += ", full look captured";
                if (!c.post(&look_add_item, {req, j.add_key})) { finish(j.what + ": the add call could not be posted", true); return; }
                step = 7;
                return;
            }
            c.post(&app_finalize, {req, 0, call_site});
            step = 3;
            since = now;
        } else if (step == 7) {
            const int s = c.poll(r);
            if (s == 0) return;
            char t[96];
            sprintf_s(t, ", _0x702229C7017811F7(%X, %016llX) -> %s", req, static_cast<unsigned long long>(j.add_key),
                      s < 0 ? "failed" : (r[0] & 0xFF) ? "1" : "0");
            trace += t;
            if (s < 0) { finish(j.what + ": the game did not take the piece", true); return; }
            // An answer of 0 is logged but the look is applied anyway (what 0 means is not known yet).
            c.post(&app_finalize, {req, 0, call_site});
            step = 3;
            since = now;
        } else if (step == 8) {
            if (!c.busy()) {
                if (rs_i < j.remove_slots.size()) { c.post(&look_remove_slot, {req, j.remove_slots[rs_i]}); return; } // full: next frame
                g_ch.fire(&look_settle, {req, 0, j.dst[0], j.dst[1], 0});
                if (g_diag_log) {
                    char t[160];
                    sprintf_s(t, "vimenu: undress: %s: %d of %zu clothing slots emptied (request %X)", j.what.c_str(), rs_taken,
                              j.remove_slots.size(), req);
                    g_diag_log(t);
                }
                c.post(&app_finalize, {req, 0, call_site});
                step = 3;
                since = now;
                return;
            }
            const int s = c.poll(r);
            if (s == 0) return;
            if (s > 0 && (r[0] & 0xFF)) ++rs_taken;
            ++rs_i;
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
            trace += task_done(task) ? ", finalize loaded" : ", finalize: no result in 4 s";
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
// Undress, keeping hair and beard: the full look captured, then each clothing slot emptied with _REMOVE_LOOK_SLOT (as Take
// Off does one slot), so what is not clothing stays: hair and its colour, beard, stubble and its colour, tattoos, piercings,
// skin and body detail. The slots are joaat of the garment nouns (vi_clothes.hpp's names).
inline constexpr uint32_t clothing_slots[] = {
    0x9925C067u, 0x119F1244u, 0xC2670CD3u, 0xB8F8D0AEu, 0x7505EF42u, 0xFAF8F32Fu, 0xBCC9A791u, 0x05CB9F45u, 0xD49A5421u, // hats .. sunglasses
    0x7A4CDFC3u, 0x1B3E549Cu, 0xB7174333u, 0x3F50F104u, 0xB82D0DBAu, 0xE06D30CEu, 0x70D4BE6Au, 0x690FFEE0u, 0x485EE834u, // goggles .. vests
    0xAC641C9Au, 0x1D4C528Au, 0x917311A8u, 0xA0E3AB7Fu, 0xD7C6BADDu, 0x777EC6EFu, 0x7B420F92u, 0x284F1925u, 0xE42FA6F7u, // gilets .. bracelets
    0x7FE84E9Eu, 0xEABE0032u, 0x7939AA29u,                                                                                // watches, gloves, rings
};
inline constexpr uint32_t underwear_slots[] = {0xA997270Cu, 0x768BC00Au}; // bras, underwear
inline bool g_undress_keep_underwear = false;
inline void strip_keep_hair(const uint64_t ped[2], const char *what) {
    if (!has(ped)) { note("no ped"); return; }
    look_job s;
    s.mode = 2;
    s.src[0] = s.dst[0] = ped[0];
    s.src[1] = s.dst[1] = ped[1];
    s.keep = true;
    s.what = "saving the look";
    g_look.add(s);
    look_job j;
    j.mode = 2;
    j.src[0] = j.dst[0] = ped[0];
    j.src[1] = j.dst[1] = ped[1];
    j.remove_slots.assign(std::begin(clothing_slots), std::end(clothing_slots));
    if (!g_undress_keep_underwear) j.remove_slots.insert(j.remove_slots.end(), std::begin(underwear_slots), std::end(underwear_slots));
    j.what = what;
    g_look.add(j);
}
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
            if (c.post(&change_player_ped, switch_to(p))) { want = 10; g_animal_model = 0; note("switching to the nearest person..."); }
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
    g_animal_model = 0;
    note("back to your character");
}

// Bring The Other Character Here / Go To The Other Character (idea from ViceHook, MIT; our own chain): the other story
// character's ped from VI_GET_SECONDARY_PLAYER_PED (declared above), then for Bring SET_ENTITY_COORDS on them 2.5 m in
// front of you (put_coords, the scripts' 9 slots), for Go To GET_ENTITY_COORDS on them and our teleport() beside them
// (you, or the vehicle you are in). Parked off the map (z below -100 or above 2000: modpapi's trainer saw the parked ped high up)
// Go To does nothing and says to bring them instead. Each result on the Status row and in the log ("vimenu: status:
// other character: ...").
struct other_char_job {
    int want = 0; // 1 bring, 2 go to
    int step = 0; // 0 idle, 1 their ped asked, 2 their position asked
    call_once c;
    uint64_t ped[2] = {0, 0};
    static std::string who(const uint64_t p[2]) {
        char b[48];
        std::snprintf(b, sizeof(b), "%llx:%llx", static_cast<unsigned long long>(p[0]), static_cast<unsigned long long>(p[1]));
        return b;
    }
    void start(int w) {
        if (step) return;
        want = w;
        if (!c.post(&secondary_player_ped, {})) { note("other character: could not ask the game"); return; }
        step = 1;
    }
    void tick() {
        if (!step) return;
        uint64_t r[4];
        const int s = c.poll(r);
        if (s == 0) return;
        if (step == 1) {
            step = 0;
            if (s < 0) { note("other character: the game did not answer VI_GET_SECONDARY_PLAYER_PED"); return; }
            ped[0] = r[0];
            ped[1] = r[1];
            if (!has(ped)) { note("other character: none available right now (no ped)"); return; }
            if (same_ped(ped, g_me.ped)) { note("other character: the game answered your own ped (" + who(ped) + "), nobody to move"); return; }
            if (want == 1) {
                const vec f = fwd_of(g_me.heading);
                const vec at = {g_me.pos.x + f.x * 2.5f, g_me.pos.y + f.y * 2.5f, g_me.pos.z};
                put_coords(ped, at);
                char b[160];
                std::snprintf(b, sizeof(b), "other character: brought %s to (%.1f, %.1f, %.1f), 2.5 m in front of you", who(ped).c_str(), at.x, at.y, at.z);
                note(b);
                return;
            }
            if (!c.post(find("GET_ENTITY_COORDS"), {ped[0], ped[1], 0})) { note("other character: could not ask where they are"); return; }
            step = 2;
            return;
        }
        step = 0;
        if (s < 0) { note("other character: their position could not be read"); return; }
        const vec at = unpack(r);
        char b[180];
        if (at.z < -100.0f || at.z > 2000.0f) {
            std::snprintf(b, sizeof(b), "other character: %s is parked off the map (z %.0f): use Bring The Other Character Here instead", who(ped).c_str(), at.z);
            note(b);
            return;
        }
        const vec to = {at.x + 1.5f, at.y, at.z};
        teleport(to);
        std::snprintf(b, sizeof(b), "other character: went to %s at (%.1f, %.1f, %.1f)%s", who(ped).c_str(), at.x, at.y, at.z,
                      g_me.in_vehicle ? " (with your vehicle)" : "");
        note(b);
    }
};
inline other_char_job g_other;

// ---------------------------------------------------------------- player options state

struct options {
    bool god = false, no_ragdoll = false, invisible = false, frozen = false, ignore = false;
    bool super_jump = false, beast = false, fast_run = false, fast_swim = false, oxygen = false;
    bool custom_move = false, custom_swim = false;
    float move_speed = 1.0f, swim_speed = 1.0f;
    float run_boost = 1.6f; // Fast Run's push: times the ped's own running speed
    bool never_wanted = false;
    int wanted = 0;
    bool intox = false;
    float intox_level = 0.6f;
    bool moon = false, force_gun = false;
    bool explosive = false; // Explosive Bullets (idea from ViceHook, MIT)
    int boom_type = 2;      // its explosion type (ViceHook's 2)
    int slam_type = 0;
    held h_god, h_ragdoll, h_never, h_never_clear, h_rate, h_oxygen, h_ignore, h_ammo, h_clip;
    poller p_swim, p_shoot, p_aim;
    bool swimming = false, was_shooting = false;
    uint64_t aim_out[2] = {0, 0};
    // Weapons
    bool unlimited_ammo = false, no_reload = false;
    int ammo = 9999;
};
inline options o;

inline void apply_ragdoll() { g_ch.fire(find("SET_PED_CAN_RAGDOLL"), {g_me.ped[0], g_me.ped[1], o.no_ragdoll ? 0ull : 1ull}); }

// Damage protection held through SET_ENTITY_CAN_BE_DAMAGED(ped, 0): God Mode, and a few seconds around a super jump's
// landing and a ground slam. It is a plain flag (b99f876b 0x3C13310 -> 0x5DAAB20 -> 0x157B6C0(entity, 4, !on): bit 0x10
// of the entity's damage flags, the bit SET_ENTITY_INVINCIBLE sets on a vehicle or object, the bit SET_ENTITY_HEALTH's
// kill refuses on (0x3C274A9) and GET_ENTITY_CAN_BE_DAMAGED reads), so its off always undoes its on. SET_ENTITY_INVINCIBLE
// on a ped is kept per calling script instead (see asi/vimenu_asi.cpp owner_ledger) and stayed on after its off.
inline DWORD g_protect_until = 0; // protection for a jump or slam, until then (GetTickCount)
inline bool protected_now() { return o.god || (g_protect_until && GetTickCount() < g_protect_until); }

// Super jump / beast mode: a lift by coordinates. A ped on the ground drops SET_ENTITY_VELOCITY: in the 2026-12-07
// test six kicks of (6 ahead, 16 up) m/s were written (GET_ENTITY_SPEED read 17.1 = |(6, 16)| just after), yet the ped
// rose 0.2 m and IS_ENTITY_IN_AIR read 0; IS_PED_JUMPING never reads true on larp. SET_ENTITY_COORDS moves a ped
// whatever it is doing (No Clip, Go To), and for a ped (entity type 3, IS_ENTITY_A_PED's test at 0x20843D9) b99f876b
// 0x5C30320 hands z straight to the teleport 0x59BF440 with no ground offset (only types 2 and 4 get one), so a position
// read and written back does not climb. So: on the jump button (pad X, the game's jump in Rockstar's layout, or Space)
// the ped's position is read fresh (g_me.pos is up to 250 ms old), then each tick it is put on an arc: up `rise` metres
// over `lift_ms`, fast first and slowing to the top as a thrown body does, ahead at the speed it ran plus a little.
// Each tick also gives the arc's speed with SET_ENTITY_VELOCITY (off the ground the game may keep it, so the frames
// between follow the arc; harmless if not), and at the top only the forward speed, to carry the fall. Damage is off
// from the press until 3 s after the landing (a fall of 8 or 20 m hurts otherwise). Presses while a jump goes on are
// counted, never restart it. One line per jump in the log: "vimenu: check super jump: ..." (start, the height read
// right after the lift, the highest read, the landing).
// Pad A no longer jumps: the 2026-12-07 presses were A, six of them 75-220 ms apart with the ped never in the air,
// which looks like tapping to sprint (A sprints, X jumps in GTA V and RDR2's pad layout).
struct jump_state {
    int step = 0;         // 0 none; 1 reading where the ped is; 2 lifting; 3 falling, waiting for the landing
    DWORD at = 0, lift_at = 0, top_at = 0, lift_ms = 0;
    vec from, top, ahead; // where it started, where the lift left it, the forward speed carried (m/s)
    float rise = 0, first_z = 0, apex = 0, last_z = 0;
    bool read_top = false;
    int moves = 0, still = 0, ignored = 0;
    call_once c;
    poller p_z;
    void reset() {
        c.cancel();
        if (p_z.slot >= 0) { g_ch.free(p_z.slot); p_z.slot = -1; }
        *this = {};
    }
};
inline jump_state g_jump;
// Set by the host each frame: the menu is open but the controller still plays (a keyboard menu with larp's hold_keys).
inline bool g_game_input_under_menu = false;
inline void jump_pressed() {
    if (!(o.super_jump || o.beast)) return;
    if (!g_me.have || g_me.in_vehicle) {
        if (g_diag_log)
            g_diag_log(g_me.in_vehicle ? "vimenu: super jump press ignored: in a vehicle" : "vimenu: super jump press ignored: no player ped yet");
        return;
    }
    if (g_jump.step) { ++g_jump.ignored; return; } // still going up or down: neither restarted nor stacked
    const DWORD now = GetTickCount();
    g_jump.reset();
    if (!g_jump.c.post(find("GET_ENTITY_COORDS"), {g_me.ped[0], g_me.ped[1], 0})) {
        if (g_diag_log) g_diag_log("vimenu: super jump press ignored: the position read could not be asked");
        return;
    }
    g_jump.step = 1;
    g_jump.at = now;
    g_protect_until = now + 15000; // cut to 3 s after the landing once it is seen
    if (g_diag_log) g_diag_log("vimenu: super jump pressed");
}
inline void jump_tick() {
    jump_state &j = g_jump;
    if (!j.step) return;
    const DWORD now = GetTickCount();
    if (!((o.super_jump || o.beast) && g_me.have && !g_me.in_vehicle)) {
        if (g_diag_log) g_diag_log("vimenu: check super jump: stopped part way (switched off, in a vehicle or no ped)");
        j.reset();
        return;
    }
    const auto me = g_me.me();
    if (j.step == 1) {
        uint64_t r[4];
        const int s = j.c.poll(r);
        if (s == 0 && now - j.at < 1000) return;
        if (s <= 0) {
            if (g_diag_log) g_diag_log("vimenu: check super jump: the start position could not be read");
            j.reset();
            return;
        }
        j.from = j.top = unpack(r);
        j.apex = j.last_z = j.from.z;
        const vec f = fwd_of(g_me.heading);
        const float carry = std::min(g_me.speed, 12.0f) + (o.beast ? 4.0f : 2.0f);
        j.ahead = {f.x * carry, f.y * carry, 0};
        j.rise = o.beast ? 20.0f : 8.0f;
        j.lift_ms = o.beast ? 800 : 500;
        j.lift_at = now;
        j.step = 2; // and the first move this tick
    }
    if (j.step == 2) {
        const float T = j.lift_ms / 1000.0f, t = std::min(static_cast<float>(now - j.lift_at) / 1000.0f, T), u = t / T;
        j.top = {j.from.x + j.ahead.x * t, j.from.y + j.ahead.y * t, j.from.z + j.rise * (1.0f - (1.0f - u) * (1.0f - u))};
        put_coords(g_me.ped, j.top);
        std::vector<uint64_t> a = me;
        pack(a, {j.ahead.x, j.ahead.y, 2.0f * j.rise / T * (1.0f - u)});
        g_ch.fire(find("SET_ENTITY_VELOCITY"), a);
        ++j.moves;
        if (u >= 1.0f) { j.step = 3; j.top_at = now; }
        return;
    }
    // Falling: landed once z holds within 5 cm over two reads 100 ms apart (counted from 0.6 s after the top, so the
    // slow start of the fall is not taken for a landing), or 12 s after the top.
    if (!j.p_z.step(find("GET_ENTITY_COORDS"), {me[0], me[1], 0}, 100)) return;
    const vec p = unpack(j.p_z.r);
    if (!j.read_top) { j.first_z = p.z; j.read_top = true; }
    j.apex = std::max(j.apex, p.z);
    j.still = (now - j.top_at >= 600 && std::fabs(p.z - j.last_z) < 0.05f) ? j.still + 1 : 0;
    j.last_z = p.z;
    if (j.still < 2 && now - j.top_at < 12000) return;
    g_protect_until = now + 3000;
    if (g_diag_log) {
        const float dx = p.x - j.from.x, dy = p.y - j.from.y;
        char b[400];
        std::snprintf(b, sizeof(b),
                      "vimenu: check super jump: from (%.1f, %.1f, %.1f) put %.0f m up over %u ms in %d moves; read %+.1f m right after the lift, "
                      "highest read %+.1f m; landed at (%.1f, %.1f, %.1f), %.1f m away, %.1f s after the press%s; %d more presses ignored meanwhile",
                      j.from.x, j.from.y, j.from.z, j.rise, static_cast<unsigned>(j.lift_ms), j.moves, j.first_z - j.from.z, j.apex - j.from.z,
                      p.x, p.y, p.z, std::sqrt(dx * dx + dy * dy), (now - j.at) / 1000.0, j.still < 2 ? " (no landing seen in 12 s)" : "", j.ignored);
        g_diag_log(b);
    }
    j.reset();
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
// Explosive Bullets (idea from ViceHook, MIT; our own chain): each read of IS_PED_SHOOTING that says a shot went off
// asks GET_ENTITY_PLAYER_IS_FREE_AIMING_AT (as Force Gun does), then GET_ENTITY_COORDS of that target, then
// ADD_EXPLOSION there with ground_slam's 7-slot layout (position (2), type, scale, audible, invisible, shake). Only a
// target you aim at, never yourself; nothing aimed at, nothing happens. Each explosion is logged ("vimenu: explosive
// bullets: ...", at most one line a second, with the count). All three natives are named in natives.hpp; none is
// async or kept per script (asi/vimenu_asi.cpp async_natives / owner_ledger).
inline call_once g_boom_at;
inline uint64_t g_boom_target[2] = {0, 0};
inline int g_booms = 0, g_booms_logged = 0;
inline DWORD g_boom_log_at = 0, g_boom_miss_at = 0;
inline void boom_log(const char *s) { if (g_diag_log) g_diag_log((std::string("vimenu: explosive bullets: ") + s).c_str()); }
inline void boom_at(const uint64_t t[2]) {
    if (g_boom_at.busy()) return;
    g_boom_target[0] = t[0];
    g_boom_target[1] = t[1];
    g_boom_at.post(find("GET_ENTITY_COORDS"), {t[0], t[1], 0});
}
inline void boom_tick() {
    if (!g_boom_at.busy()) return;
    uint64_t r[4];
    const int s = g_boom_at.poll(r);
    if (s == 0) return;
    if (s < 0 || !o.explosive || !g_me.have) return;
    const vec at = unpack(r);
    std::vector<uint64_t> a;
    pack(a, at);
    for (uint64_t b : {static_cast<uint64_t>(o.boom_type), f32(1.0f), 1ull, 0ull, f32(0.5f)}) a.push_back(b);
    g_ch.fire(find("ADD_EXPLOSION"), a);
    ++g_booms;
    const DWORD now = GetTickCount();
    if (now - g_boom_log_at >= 1000 || g_booms_logged == 0) {
        char b[200];
        std::snprintf(b, sizeof(b), "explosion %d (type %d) on %llx:%llx at (%.1f, %.1f, %.1f)", g_booms, o.boom_type,
                      static_cast<unsigned long long>(g_boom_target[0]), static_cast<unsigned long long>(g_boom_target[1]), at.x, at.y, at.z);
        boom_log(b);
        g_boom_log_at = now;
        ++g_booms_logged;
    }
}

inline call_once g_aim_call;
inline int g_aim_want = 0; // bits: 1 push (Force Gun / Push What I Aim At), 2 explode (Explosive Bullets)
inline void aim_ask(int want) {
    if (g_aim_call.busy()) return;
    o.aim_out[0] = o.aim_out[1] = 0;
    if (g_aim_call.post(find("GET_ENTITY_PLAYER_IS_FREE_AIMING_AT"), {g_me.player, reinterpret_cast<uint64_t>(o.aim_out)})) g_aim_want = want;
}
inline void aim_push() { aim_ask(1); }
inline void aim_tick() {
    uint64_t r[4];
    const int s = g_aim_call.poll(r);
    if (s == 0 || !g_aim_want) return;
    const int want = g_aim_want;
    g_aim_want = 0;
    const bool hit = s > 0 && (r[0] & 0xFF) && has(o.aim_out) && !same_ped(o.aim_out, g_me.ped);
    if (want & 1) {
        if (hit) { push_entity(o.aim_out, 60.0f); note("pushed"); }
        else note("not aiming at anything");
    }
    if (want & 2) {
        if (hit) boom_at(o.aim_out);
        else if (GetTickCount() - g_boom_miss_at >= 2000) { g_boom_miss_at = GetTickCount(); boom_log("a shot, but not aimed at anything (no explosion)"); }
    }
}
// Force Gun and Explosive Bullets share one shooting read and one aim read. Read every tick (a shot's flag may hold
// for a frame only; the 80 ms read Force Gun had could miss single shots): Force Gun pushes once a burst starts,
// Explosive Bullets acts on every read that says shooting (one target at a time: the aim and coords reads are single).
inline void shoot_tick(bool x) {
    const bool on = (o.force_gun || o.explosive) && g_me.have && x;
    if (o.p_shoot.step(find("IS_PED_SHOOTING"), g_me.me(), 0, on)) {
        const bool sh = (o.p_shoot.r[0] & 0xFF) != 0;
        int want = 0;
        if (sh && o.force_gun && !o.was_shooting) want |= 1;
        if (sh && o.explosive) want |= 2;
        if (want) aim_ask(want);
        o.was_shooting = sh;
    }
}

// Damage off (the flag, see protected_now) right before the blast and for 1.5 s.
inline void ground_slam() {
    g_ch.fire(find("SET_ENTITY_CAN_BE_DAMAGED"), {g_me.ped[0], g_me.ped[1], 0});
    std::vector<uint64_t> a;
    pack(a, {g_me.pos.x, g_me.pos.y, g_me.pos.z - 0.8f});
    for (uint64_t b : {static_cast<uint64_t>(o.slam_type), f32(1.0f), 1ull, 0ull, f32(1.0f)}) a.push_back(b);
    g_ch.fire(find("ADD_EXPLOSION"), a);
    g_protect_until = std::max(g_protect_until, static_cast<DWORD>(GetTickCount() + 1500));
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
    bool once = false; // this one plays once whatever Loop says (an animal's attack)
    void play(const char *d, const char *c, const std::string &l) { play_hash(joaat(d), joaat(c), l); }
    // By hash: the Emotes pages play dictionaries whose name is not known (only their hash) this way.
    void play_hash(uint32_t d, uint32_t c, const std::string &l, bool one_shot = false) {
        once = one_shot;
        dict = d;
        clip = c;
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
            const uint64_t lp = loop && !once ? 1 : 0;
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
            if (!once) note("playing " + label);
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
// Animals. The game gives a player who became an animal no attack (its animal weapons are refused as items, and land
// animals have no melee moves), so the menu makes one: the attack button (B) while you are an animal you became here
// plays the animal's fight move, when the game has one, and hurts the nearest person within reach
// (APPLY_DAMAGE_TO_PED(ped, damage, -1, attacker, 1, 0x4C9EF866), as the scripts call it).
inline uint32_t animal_weapon(uint64_t model) { // nonzero for an animal model (kPedModels groups kPedFirstAnimalGroup..)
    for (const auto &m : kPedModels)
        if (m.key == model) return m.group >= kPedFirstAnimalGroup ? 1u : 0u;
    return 0;
}
inline const char *animal_name_of(uint64_t model) {
    for (const auto &m : kPedModels)
        if (m.key == model) return m.model;
    return "";
}
struct animal_move { const char *word, *dict, *clip; };
inline constexpr animal_move animal_moves[] = {
    {"bear", "ambient@ai_react@breakouts@creatures@land@mammal@bear@bespoke@bear_fight", "bear1_breakout_pose_a"},
    {"crm_cat", "ambient@ai_react@breakouts@creatures@land@mammal@cat@bespoke@cats_fighting", "cat_01_breakout_pose_a"},
    {"deer", "ambient@ai_react@breakouts@creatures@land@mammal@deer@bespoke@deer_bucks_fight", "deer1_breakout_pose_a"},
    {"dog", "ambient@ai_react@breakouts@creatures@land@mammal@dog@medium@bespoke@dog_growling_at_other_dog", "dog1_breakout_pose_a"},
};
inline uint64_t g_bite_out[2] = {0, 0};
struct animal_attack_state {
    call_once c;
    DWORD last = 0;
    int damage = 250;
    int attempt = -1; // -1 idle; else which search point is being asked
    // Search points ahead of you (metres) and their radius: each circle stops short of you (radius < distance), so the
    // game cannot answer you; a bear is long, so the first is well ahead of its middle.
    static constexpr float ahead[3] = {3.0f, 2.2f, 4.2f}, radius[3] = {2.5f, 2.0f, 3.0f};
    void ask() {
        g_bite_out[0] = g_bite_out[1] = 0;
        const vec f = fwd_of(g_me.heading);
        vec at = g_me.pos;
        at.x += f.x * ahead[attempt];
        at.y += f.y * ahead[attempt];
        std::vector<uint64_t> a;
        pack(a, at);
        a.push_back(f32(radius[attempt]));
        for (uint64_t b : {0ull, 1ull, reinterpret_cast<uint64_t>(g_bite_out), 0ull, 1ull, 1ull, 0ull}) a.push_back(b);
        if (!c.post(find("GET_CLOSEST_PED"), a)) attempt = -1;
    }
    void go() {
        if (!g_animal_model || !g_me.have || c.busy() || attempt >= 0) return;
        const DWORD now = GetTickCount();
        if (now - last < 800) return;
        last = now;
        const std::string n = animal_name_of(g_animal_model);
        for (const auto &m : animal_moves)
            if (n.find(m.word) != std::string::npos) { g_anim.play_hash(joaat(m.dict), joaat(m.clip), "attack", true); break; }
        attempt = 0;
        ask();
    }
    void tick() {
        if (attempt < 0 || !c.busy()) return;
        uint64_t r[4];
        const int s = c.poll(r);
        if (s == 0) return;
        const bool got = s > 0 && (r[0] & 0xFF) && has(g_bite_out) && !same_ped(g_bite_out, g_me.ped);
        if (!got) {
            if (++attempt < 3) { ask(); return; }
            attempt = -1;
            note("attack: nobody in reach");
            return;
        }
        attempt = -1;
        g_ch.fire(find("APPLY_DAMAGE_TO_PED"), {g_bite_out[0], g_bite_out[1], static_cast<uint64_t>(damage), static_cast<uint64_t>(-1),
                                                 g_me.ped[0], g_me.ped[1], 1, 0x4C9EF866u});
        note("attack: hit");
    }
};
inline animal_attack_state g_bite;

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
            const bool ok = s > 0 && (r[0] & 1);
            const bool animal = ok && animal_weapon(model);
            if (ok) g_animal_model = animal ? model : 0;
            note(ok ? "you are " + name + " now" + (animal ? " (attack: B / the Animal Attack row)" : "") + " (Back To My Character returns)"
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
    v.push_back(button("Undress, Keep Hair & Beard", std::string("Takes off your clothes, shoes and accessories one slot at a time "
                       "and keeps everything else: hair and its colour, beard and stubble, tattoos, piercings and body detail. Your "
                       "look is kept for Dress Me Again. Not yet tried in the game.") + exp_note,
                       [] { strip_keep_hair(g_me.ped, "undress keep hair"); }, p && x && !g_look.busy()));
    v.push_back(check("Keep Underwear", "Undress, Keep Hair & Beard leaves your underwear on.", &g_undress_keep_underwear));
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

// SET_PED_MOVE_RATE_OVERRIDE's limit: b99f876b 0x4BE35C0 takes a rate only in [0, 1.15] (the float at 0x616264C) and
// drops any other, so 1.49 never applied; the game's one script call passes 0x3F933333 = 1.15.
inline constexpr float max_move_rate = 1.15f;

// Commit Suicide: damage allowed again (the flag God Mode sets), then the kill the scripts use (SET_ENTITY_HEALTH(ped, 0,
// no killer, 1, 1), 1002 call sites) and _FORCE_PED_DEATH. With 1 in the 6th cell the game refuses a 0 health on a
// protected ped (0x3C274BB-C2; likely why it did not kill while God Mode stayed on, 2026-12-07); 1.2 s later
// IS_ENTITY_DEAD is read, and if alive the health is set with 0 there (no protection check) and 0 in the 7th (set, not
// dealt as damage), and _FORCE_PED_DEATH again. Each step is in the log ("vimenu: check suicide ...").
struct suicide_job {
    int step = 0; // 1 kill fired, wait; 2 reading; 3 second kill fired, wait; 4 reading
    DWORD at = 0;
    uint64_t ped[2] = {0, 0};
    call_once c;
    void go() {
        if (!g_me.have) return;
        c.cancel();
        ped[0] = g_me.ped[0];
        ped[1] = g_me.ped[1];
        o.god = false;
        g_protect_until = 0;
        g_ch.fire(find("SET_ENTITY_CAN_BE_DAMAGED"), {ped[0], ped[1], 1});
        g_ch.fire(find("SET_ENTITY_HEALTH"), {ped[0], ped[1], 0, 0, 0, 1, 1});
        g_ch.fire(find("_FORCE_PED_DEATH"), {ped[0], ped[1], 0, 0, 0});
        step = 1;
        at = GetTickCount() + 1200;
    }
    void tick() {
        if (!step) return;
        const DWORD now = GetTickCount();
        if ((step == 1 || step == 3) && now >= at) {
            if (c.post(find("IS_ENTITY_DEAD"), {ped[0], ped[1]})) { ++step; at = now + 3000; }
            return;
        }
        if (step != 2 && step != 4) return;
        uint64_t r[4];
        const int s = c.poll(r);
        if (s == 0 && now < at) return;
        if (s == 0) c.cancel();
        const bool dead = s > 0 && (r[0] & 0xFF);
        if (dead || step == 4) {
            diag_after(std::string("suicide (") + (step == 2 ? "the scripts' kill" : "the forced kill") + ")", 0,
                       {rd_dead(ped), rd_health(ped), rd_damageable(ped)});
            note(dead ? "you died" : "still alive after both kills (see the log)");
            step = 0;
            return;
        }
        if (g_diag_log) g_diag_log("vimenu: check suicide: IS_ENTITY_DEAD read 0 after the scripts' kill: health set to 0 without the protection check, forced death again");
        g_ch.fire(find("SET_ENTITY_CAN_BE_DAMAGED"), {ped[0], ped[1], 1});
        g_ch.fire(find("SET_ENTITY_HEALTH"), {ped[0], ped[1], 0, 0, 0, 0, 0});
        g_ch.fire(find("_FORCE_PED_DEATH"), {ped[0], ped[1], 0, 0, 0});
        step = 3;
        at = now + 1200;
    }
};
inline suicide_job g_suicide;
inline void suicide_tick() { g_suicide.tick(); }

// Move rate read-back: the top speed on foot (GET_ENTITY_SPEED, polled every 250 ms by the player state) over 10 s
// windows while a rate is held, and over the 10 s after it goes off, logged ("vimenu: check move rate ..."). It is the
// physics speed: a velocity just written counts (the 17.1 m/s of 2026-12-07 was a super jump kick, |(6, 16)|), Fast
// Run's moves by coordinates do not (see "vimenu: check fast run" for those).
inline void speed_check(float rate, bool p) {
    static DWORD from = 0;
    static float top = 0, held_rate = 0;
    static bool after = false;
    const DWORD now = GetTickCount();
    const bool on = rate > 0.0f && p;
    auto flush = [&] {
        char b[160];
        if (held_rate > 0)
            std::snprintf(b, sizeof(b), "vimenu: check move rate %.2f held: top speed on foot %.1f m/s over %.1f s", held_rate, top, (now - from) / 1000.0);
        else
            std::snprintf(b, sizeof(b), "vimenu: check move rate off: top speed on foot %.1f m/s over the %.1f s after", top, (now - from) / 1000.0);
        if (g_diag_log && top > 0) g_diag_log(b);
    };
    if (from && (on ? rate != held_rate : held_rate > 0)) { flush(); from = 0; after = held_rate > 0 && !on; }
    if (!from && (on || after)) { from = now; top = 0; held_rate = on ? rate : 0.0f; }
    if (!from) return;
    if (!g_me.in_vehicle) top = std::max(top, g_me.speed);
    if (now - from >= 10000) {
        flush();
        from = 0;
        after = false;
    }
}

// ---------------------------------------------------------------- per frame

// Fast Run push, by coordinates. VI has no sprint multiplier: none of its 61 story cheats is a speed one (fork-review
// natives3/cheats.json), SET_RUN_SPRINT_MULTIPLIER_FOR_PLAYER was not found (fork-review natives/menu-natives.md:124),
// and the move rate stops at 1.15. A ped on the ground drops SET_ENTITY_VELOCITY (see the super jump), so the old
// velocity push could not have worked; it never even ran in the 2026-12-07 test, since it waited for the menu to close
// while the keyboard menu stayed open and the controller ran the player.
// Now, while the ped runs on foot (GET_ENTITY_SPEED at least 3 m/s: a run or a sprint), every second tick it is put
// ahead of itself: tick A asks GET_ENTITY_COORDS and GET_ENTITY_SPEED (they run at the end of that tick), tick B moves
// it with SET_ENTITY_COORDS to that position plus one frame of its own running (the frame between the read and the
// move, or the move would undo it) plus (Fast Run Boost - 1) x its speed x the time since the last push, at most
// 0.75 m a push. The direction is the ped's own step (this read minus where it was put, or read, before), else its
// heading; z follows that step's slope. No push while it rises or falls (its own step over 4 m/s up or down), when
// its own step is under a third of what its speed says (it ran into something), in a vehicle, in No Clip or during a
// super jump. The menu may be open when the controller still plays the game (a keyboard menu); a pad menu keeps all
// input from the game, so the ped stands.
// One line per run in the log ("vimenu: check fast run: ..."): where it started and ended, the metres the pushes
// added and the ped's own top speed.
inline constexpr float run_min_speed = 3.0f;
struct run_boost_state {
    call_once c_pos, c_speed;
    bool asked = false, running = false;
    int got_pos = 0, got_speed = 0, pushes = 0;
    int base_frames = 0; // frames from `base` (where it was put, or read) to the next read; 0 = not known
    uint64_t r_pos[4] = {}, r_speed[4] = {};
    vec base, start, end;
    DWORD asked_at = 0, from = 0, push_at = 0, tick_at = 0, slow_since = 0;
    float frame_s = 1.0f / 30.0f, top = 0, added = 0;
};
inline run_boost_state g_run;
inline void run_boost_tick(bool p) {
    run_boost_state &r = g_run;
    const DWORD now = GetTickCount();
    if (r.tick_at) r.frame_s += (std::clamp((now - r.tick_at) / 1000.0f, 0.005f, 0.1f) - r.frame_s) * 0.2f;
    r.tick_at = now;
    const bool armed = o.fast_run && o.run_boost > 1.0f && p && !g_me.in_vehicle && !g_noclip.on && !g_jump.step &&
                       (!vx::vmenu::g.open || g_game_input_under_menu);
    auto end_run = [&r, now] {
        if (r.running && g_diag_log) {
            const float dx = r.end.x - r.start.x, dy = r.end.y - r.start.y;
            char b[320];
            std::snprintf(b, sizeof(b),
                          "vimenu: check fast run: %d pushes over %.1f s of running (boost %.1f): from (%.1f, %.1f, %.1f) to (%.1f, %.1f, %.1f), "
                          "%.1f m in all, %.1f m of it pushed; own speed read up to %.1f m/s",
                          r.pushes, (now - r.from) / 1000.0, o.run_boost, r.start.x, r.start.y, r.start.z, r.end.x, r.end.y, r.end.z,
                          std::sqrt(dx * dx + dy * dy), r.added, r.top);
            g_diag_log(b);
        }
        r.running = false;
        r.slow_since = 0;
    };
    if (!armed) {
        r.c_pos.cancel();
        r.c_speed.cancel();
        r.asked = false;
        r.base_frames = 0;
        end_run();
        return;
    }
    if (!r.asked) { // tick A
        const auto me = g_me.me();
        r.got_pos = r.got_speed = 0;
        r.c_pos.post(find("GET_ENTITY_COORDS"), {me[0], me[1], 0});
        r.c_speed.post(find("GET_ENTITY_SPEED"), me);
        r.asked = true;
        r.asked_at = now;
        return;
    }
    if (!r.got_pos) r.got_pos = r.c_pos.poll(r.r_pos);
    if (!r.got_speed) r.got_speed = r.c_speed.poll(r.r_speed);
    if ((!r.got_pos || !r.got_speed) && now - r.asked_at < 1000) return;
    // Tick B: both read (or given up on).
    r.c_pos.cancel();
    r.c_speed.cancel();
    r.asked = false;
    const int frames = r.base_frames;
    r.base_frames = 0;
    if (r.got_pos <= 0 || r.got_speed <= 0) return;
    const vec at = unpack(r.r_pos), prev = r.base;
    const float speed = as_f32(r.r_speed[0]);
    // Not moved this tick: the next read (end of the next tick) is two frames of its own movement from this one.
    r.base = at;
    r.base_frames = 2;
    if (speed < run_min_speed) {
        // A run ends once it has been slow for half a second (a turn dips the speed for a moment).
        if (r.running && !r.slow_since) r.slow_since = now;
        if (r.running && now - r.slow_since >= 500) end_run();
        return;
    }
    r.slow_since = 0;
    if (!r.running) {
        r.running = true;
        r.from = r.push_at = now;
        r.start = at;
        r.top = r.added = 0;
        r.pushes = 0;
    }
    r.end = at;
    r.top = std::max(r.top, speed);
    const float dt = std::min((now - r.push_at) / 1000.0f, 0.25f);
    r.push_at = now;
    vec dir = fwd_of(g_me.heading);
    float slope = 0;
    if (frames) {
        // Its own step since the last base (where it was put, or read): `frames` frames of its own running.
        const vec s = {at.x - prev.x, at.y - prev.y, at.z - prev.z};
        const float h = std::sqrt(s.x * s.x + s.y * s.y), span = r.frame_s * frames;
        if (std::fabs(s.z) > 4.0f * span) return; // rising or falling
        if (h < speed * span / 3.0f) return;      // stalled against something
        if (s.x * dir.x + s.y * dir.y > 0.0f) dir = {s.x / h, s.y / h, 0};
        slope = std::clamp(s.z / h, -0.5f, 0.5f);
    }
    const float extra = std::min((o.run_boost - 1.0f) * speed * dt, 0.75f), d = speed * r.frame_s + extra;
    const vec to = {at.x + dir.x * d, at.y + dir.y * d, at.z + slope * d};
    put_coords(g_me.ped, to);
    // Moved: the next read is one frame of its own running from here.
    r.base = r.end = to;
    r.base_frames = 1;
    r.added += extra;
    ++r.pushes;
}

inline void temper_lock_tick(); // criminal profile (below)
inline void body_tick(bool p, bool x); // Body: height and scale (below, with Player Appearance)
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
    g_bite.tick();
    g_guards.tick();
    g_scan.tick();
    g_ped_maker.tick();
    model_tick();
    aim_tick();
    boom_tick();
    g_other.tick();
    jump_tick();
    body_tick(p, x);
    run_boost_tick(p);
    shoot_tick(x);
    suicide_tick();
    diag_tick();
    if (g_protect_until && GetTickCount() >= g_protect_until) g_protect_until = 0;
    // God Mode (and a jump's or slam's protection): the damage flag, held (re-set every 500 ms in case a script clears it).
    const bool prot = protected_now();
    o.h_god.set(find("SET_ENTITY_CAN_BE_DAMAGED"), prot && p, {me[0], me[1], 0}, 500);
    // Switching a held option off only stopped repeating it, so the game kept the last value (God Mode stayed on):
    // when one goes off, set it back once.
    {
        static bool was_god = false, was_prot = false, was_ignore = false, was_clip = false, was_ammo = false;
        if (was_prot && !prot && p) g_ch.fire(find("SET_ENTITY_CAN_BE_DAMAGED"), {me[0], me[1], 1});
        if (p && was_god != o.god)
            diag_after(o.god ? "God Mode on" : "God Mode off", 400,
                       {rd_damageable(g_me.ped), rd_health(g_me.ped), rd_max_health(g_me.ped), rd_thread()});
        if (was_ignore && !o.ignore && p) g_ch.fire(find("SET_EVERYONE_IGNORE_PLAYER"), {me[0], me[1], 0});
        if (was_clip && !o.no_reload && p) g_ch.fire(find("_SET_PED_INFINITE_AMMO_CLIP"), {me[0], me[1], 0});
        if (was_ammo && !o.unlimited_ammo && p) g_ch.fire(derived("SET_PED_INFINITE_AMMO"), {me[0], me[1], 0});
        if (p) { was_god = o.god; was_prot = prot; was_ignore = o.ignore; was_clip = o.no_reload; was_ammo = o.unlimited_ammo; }
    }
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
    if (any_swim && o.swimming) rate = o.custom_swim ? o.swim_speed : max_move_rate;
    else if (o.fast_run || o.custom_move) rate = o.custom_move ? o.move_speed : max_move_rate;
    // The game drops a rate above 1.15 instead of capping it (see max_move_rate): 1.49 did nothing (2026-12-07).
    rate = std::min(rate, max_move_rate);
    // Every frame (repeat 1 ms; 0 would mean once): the native sets a flag byte beside the rate (+0x1D20, likely a
    // per-frame request), and posting it every 100 ms did nothing in game (2026-12-07).
    o.h_rate.set(find("SET_PED_MOVE_RATE_OVERRIDE"), rate > 0.0f && p, {me[0], me[1], f32(rate)}, 1);
    static bool rate_was_on = false;
    if (rate_was_on && rate <= 0.0f && p) g_ch.fire(find("SET_PED_MOVE_RATE_OVERRIDE"), {me[0], me[1], f32(1.0f)});
    rate_was_on = rate > 0.0f;
    speed_check(rate, p);
    temper_lock_tick();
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
    // FREEZE_ENTITY_POSITION on a ped is kept per calling script: the off is run again under the script an on ran under
    // (asi/vimenu_asi.cpp owner_ledger, its steps in the log), then the flag is read back.
    v.push_back(check("Freeze Player", "You cannot move.", &o.frozen, [me] {
        g_ch.fire(find("FREEZE_ENTITY_POSITION"), {me[0], me[1], o.frozen ? 1ull : 0ull});
        diag_after(o.frozen ? "Freeze Player on" : "Freeze Player off", 400, {rd_frozen(g_me.ped), rd_thread()});
    }, p));
    v.push_back(check("Everyone Ignore Player", std::string("People and police take no notice of you.") + exp_note, &o.ignore,
                      [me] { if (!o.ignore) g_ch.fire(find("SET_EVERYONE_IGNORE_PLAYER"), {me[0], me[1], 0}); }, p && x));
    v.push_back(header("Movement"));
    v.push_back(check("Super Jump", "Jump about 8 m up and well ahead: X on the controller (the game's jump) or Space, on foot.", &o.super_jump, [] {
        if (g_diag_log) g_diag_log(o.super_jump ? "vimenu: Super Jump on: X (or Space) now lifts you" : "vimenu: Super Jump off");
    }, p));
    v.push_back(check("Beast Mode", "Leap about 20 m up and further than super jump (X or Space).", &o.beast, [] {
        if (g_diag_log) g_diag_log(o.beast ? "vimenu: Beast Mode on: X (or Space) now lifts you" : "vimenu: Beast Mode off");
    }, p));
    v.push_back(check("Fast Run", "Run faster: the highest move rate the game takes (1.15), and while you run on foot you are moved ahead at the boost below.",
                      &o.fast_run, {}, p));
    v.push_back(fslider("Fast Run Boost", "How fast Fast Run moves you, times your own running speed (1 = no push).", &o.run_boost, 1.0f, 2.5f, 0.1f));
    v.push_back(check("Fast Swim", "Swim 15% faster (1.15, the highest move rate the game takes).", &o.fast_swim, {}, p));
    v.push_back(check("Custom Move Speed", "Use the move speed below on land.", &o.custom_move, {}, p));
    v.push_back(fslider("Move Speed", "Your move rate on land (1 = normal, 1.15 the game's most).", &o.move_speed, 0.5f, max_move_rate, 0.05f));
    v.push_back(check("Custom Swim Speed", "Use the swim speed below in water.", &o.custom_swim, {}, p));
    v.push_back(fslider("Swim Speed", "Your move rate in water (1 = normal, 1.15 the game's most).", &o.swim_speed, 0.5f, max_move_rate, 0.05f));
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
    v.push_back(sub("Criminal Profile", "See and change Jason's and Lucia's criminal profile.", P_TEMPER));
    v.push_back(header("Health & Armor"));
    v.push_back(button("Heal Player", "Back to full health.", [] { heal(); }, p));
    // God Mode off, damage allowed, the scripts' kill; checked and forced if still alive (suicide_job).
    v.push_back(button("Commit Suicide", "You die.", [] { g_suicide.go(); }, p));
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
    // Idea from ViceHook, MIT (our own chain: other_char_job).
    v.push_back(header("The Other Character"));
    v.push_back(button("Bring The Other Character Here", std::string("Jason or Lucia, whoever you are not playing, 2.5 m in front of you.") + exp_note,
                       [] { g_other.start(1); }, p && x && !g_other.step));
    v.push_back(button("Go To The Other Character", std::string("You (or your vehicle) beside the other story character; not while they are "
                       "parked off the map.") + exp_note, [] { g_other.start(2); }, p && x && !g_other.step));
    v.push_back(header("Extras"));
    v.push_back(sub("Superpowers", "Force gun, ground slam, moon gravity, possess people.", P_POWERS));
    v.push_back(sub("Bodyguards", "People who follow you and fight for you.", P_GUARDS));
}

// ---------------------------------------------------------------- criminal profile (vi_temper.hpp)

inline int g_temper_who = 0;    // 0 Jason, 1 Lucia
inline int g_temper_step = 10;  // Raise / Lower
inline int g_temper_pick = 0;   // Set Profile
inline bool g_temper_logged = false;
inline uint32_t temper_who() { return g_temper_who ? temper::lucia : temper::jason; }
inline const char *temper_name() { return g_temper_who ? "Lucia" : "Jason"; }
inline void temper_report(const char *what) {
    const auto r = temper::read(temper_who());
    char buf[200];
    std::snprintf(buf, sizeof(buf), "%s: %s, %s (value %.1f, tier %d, state %d)", temper_name(), what,
                  temper::describe(r).c_str(), r.value, r.tier, r.state);
    note(buf);
}
inline bool g_lock_have[2] = {false, false};
inline float g_lock_value[2] = {0.0f, 0.0f};
inline void temper_set(float v, const char *what) {
    if (!temper::write_value(temper_who(), v)) { note("criminal profile: not available (load into the world first)"); return; }
    temper_report(what);
    for (int i = 0; i < 2; ++i) g_lock_have[i] = false; // a value set by hand: Lock holds it from the next check
}
// Lock Profile: both characters' profiles held against drift. Each second _SET_STORY_CHARACTER_TEMPERAMENT_SUPPRESSED
// (character, 1), the call the game's scripts make (they pass the character hash and 0 or 1); and where the value can
// be read, it is put back to what it was when the lock went on. Off: (character, 0) for both.
inline bool g_temper_lock = false;
inline DWORD g_temper_lock_at = 0;
inline void temper_suppress(int on) {
    for (uint32_t who : {temper::jason, temper::lucia})
        g_ch.fire(derived("_SET_STORY_CHARACTER_TEMPERAMENT_SUPPRESSED"), {who, static_cast<uint64_t>(on)});
}
inline void temper_lock_toggle() {
    for (int i = 0; i < 2; ++i) g_lock_have[i] = false;
    if (!g_temper_lock) { temper_suppress(0); note("criminal profile: lock off"); return; }
    g_temper_lock_at = 0; // the first check right away
    note("criminal profile: lock on");
}
inline void temper_lock_tick() {
    if (!g_temper_lock || !g_m.experimental || !g_me.have) return;
    const DWORD now = GetTickCount();
    if (now - g_temper_lock_at < 1000) return;
    g_temper_lock_at = now;
    temper_suppress(1);
    const uint32_t chars[2] = {temper::jason, temper::lucia};
    for (int i = 0; i < 2; ++i) {
        const auto r = temper::read(chars[i]);
        if (!r.ok || r.state == temper::state_locked) continue;
        if (!g_lock_have[i]) { g_lock_have[i] = true; g_lock_value[i] = r.value; continue; }
        if (std::fabs(r.value - g_lock_value[i]) > 0.01f && temper::write_value(chars[i], g_lock_value[i])) {
            char b[160];
            std::snprintf(b, sizeof(b), "criminal profile lock: %s drifted to %.2f, put back to %.2f", i ? "Lucia" : "Jason", r.value, g_lock_value[i]);
            if (g_diag_log) g_diag_log((std::string("vimenu: ") + b).c_str());
        }
    }
}
// Clear Bounty & Heat: the crime natives the scripts call on a ped, in their shapes: _CLEAR_CRIME_RECORD_FOR_PED(ped, 1),
// _ABSOLVE_PED_CRIMES(ped, 0, ped), _DISCARD_CRIMES_OF_PED(ped).
inline void clear_bounty_heat() {
    const uint64_t *me = g_me.ped;
    g_ch.fire(derived("_CLEAR_CRIME_RECORD_FOR_PED"), {me[0], me[1], 1});
    g_ch.fire(derived("_ABSOLVE_PED_CRIMES"), {me[0], me[1], 0, me[0], me[1]});
    g_ch.fire(derived("_DISCARD_CRIMES_OF_PED"), {me[0], me[1]});
    note("criminal profile: crime record cleared, crimes absolved and discarded");
}
inline void page_temper(std::vector<item> &v, bool, bool x) {
    using namespace temper;
    if (!g_note.empty()) v.push_back(status_row());
    const auto r = read(temper_who());
    if (r.ok && !g_temper_logged) {
        g_temper_logged = true;
        const auto j = read(jason), l = read(lucia);
        char buf[240];
        std::snprintf(buf, sizeof(buf), "criminal profile: base %llx; Jason value %.2f state %d id %08x; Lucia value %.2f state %d id %08x",
                      static_cast<unsigned long long>(base()), j.value, j.state, j.id, l.value, l.state, l.id);
        note(buf);
        note("criminal profile bands: " + bands_text());
        temper_report("now");
    }
    v.push_back(list("Character", "Whose profile this page shows and changes.", &g_temper_who, {"Jason", "Lucia"}));
    char buf[160];
    if (r.ok) std::snprintf(buf, sizeof(buf), "Profile: %s (%.1f)", describe(r).c_str(), r.value);
    else std::snprintf(buf, sizeof(buf), "Profile: %s", describe(r).c_str());
    v.push_back(button(buf, "The value the game keeps; crimes push it down, good behaviour back up.", {}, false));
    const auto &bs = bands();
    std::vector<std::string> names;
    for (size_t i = 0; i < bs.size(); ++i) names.push_back(band_name(i, bs.size()));
    if (!names.empty()) {
        if (g_temper_pick >= static_cast<int>(names.size())) g_temper_pick = 0;
        v.push_back(list("Set Profile", "Pick a tier, then press Enter: the value goes to the middle of it.", &g_temper_pick, names));
        v.push_back(button("Apply Set Profile", "Sets the tier picked above.", [] {
            const auto &b = bands();
            if (g_temper_pick < static_cast<int>(b.size()))
                temper_set(inside(b[g_temper_pick]), ("set to " + band_name(g_temper_pick, b.size())).c_str());
        }, r.ok));
    }
    v.push_back(islider("Step", "How much Raise and Lower move the value.", &g_temper_step, 1, 100, 1));
    v.push_back(button("Raise (Better)", "Moves the profile up, toward Professional.", [] {
        const auto c = read(temper_who());
        if (c.ok) temper_set(c.value + static_cast<float>(g_temper_step), "raised");
    }, r.ok));
    v.push_back(button("Lower (Worse)", "Moves the profile down, toward Psycho.", [] {
        const auto c = read(temper_who());
        if (c.ok) temper_set(c.value - static_cast<float>(g_temper_step), "lowered");
    }, r.ok));
    v.push_back(check("Lock Profile", std::string("Holds Jason's and Lucia's profiles where they are: each second the game's own "
                      "switch that keeps a character's profile from changing (the one its missions use) is set on both, and a "
                      "value that moved anyway is put back. What that switch covers has not been checked in the game yet. Off "
                      "lets the profiles move again.") + exp_note,
                      &g_temper_lock, [] { temper_lock_toggle(); }, x && g_me.have));
    v.push_back(button("Clear Bounty & Heat", std::string("Clears your crime record, absolves your crimes and drops the ones "
                       "not yet reported, with the game's own law calls. Whether a bounty already posted goes too has not "
                       "been checked in the game yet; this does not change the criminal profile.") + exp_note,
                       [] { clear_bounty_heat(); }, x && g_me.have));
    if (r.ok && r.state == state_locked) {
        v.push_back(button("Undo Irredeemable", std::string("Unlocks the profile (the state the other character has, else 0).") + exp_note, [] {
            const auto other = read(g_temper_who ? jason : lucia);
            const int s = other.ok && other.state != state_locked ? other.state : 0;
            if (!write_state(temper_who(), s)) { note("criminal profile: not available"); return; }
            temper_report("unlocked");
        }, x));
    }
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
    v.push_back(sub("Every Animation (Emotes)", "All the game's animations: categories, search, favorites.", 1000));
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
// kPedGroups (ped_models.inc, tools/gen_ped_groups.py): 0 story, then cutscene characters, mission people, animals.
constexpr int ped_story_group = 0, ped_first_animal_group = kPedFirstAnimalGroup;
constexpr int ped_all_matches = -1; // g_ped_group: every model the filter matches, from all groups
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
    v.push_back(button("Animal Attack", std::string("As an animal you became from this menu: its fight move, and the nearest "
                       "person in front of you is hurt. B (the attack button) does the same with the menu closed.") + exp_note,
                       [] {
                           if (!g_animal_model) { note("become an animal from this menu first"); return; }
                           g_bite.go();
                       }, p && x));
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
        std::string desc = kPedGroupDesc[gi];
        if (gi >= ped_first_animal_group) desc += " Becoming an animal is untested: it may not work, or you may not be able to move.";
        v.push_back(go(std::string(kPedGroups[gi]) + " (" + std::to_string(n) + ")", desc, P_PED_LIST, [gi] { g_ped_group = gi; }));
    }
    // With a filter: every match in one list too, whatever its group.
    if (!g_ped_filter.empty() && total)
        v.insert(v.begin() + (g_note.empty() ? 3 : 4),
                 go("All Matches For \"" + g_ped_filter + "\" (" + std::to_string(total) + ")",
                    "Every person and animal whose name or model has the filter word, from all groups.", P_PED_LIST,
                    [] { g_ped_group = ped_all_matches; }));
    if (!total) v.push_back(button("No model has \"" + g_ped_filter + "\"", "Press Filter with an empty clipboard to clear it.", {}, false));
}

inline void page_ped_list(std::vector<item> &v, bool p, bool x) {
    if (!g_note.empty()) v.push_back(status_row());
    const bool become = g_ped_mode == 0;
    for (const auto &m : kPedModels) {
        if ((g_ped_group != ped_all_matches && m.group != g_ped_group) || !ped_pick_shown(m)) continue;
        const uint64_t key = m.key;
        const std::string name = g_ped_group == ped_all_matches ? std::string(m.name) + " (" + kPedGroups[m.group] + ")" : std::string(m.name);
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
// ---------------------------------------------------------------- Body: height and scale (Experimental)

// Height: native 0x895DCFB4698674C9 (VISE calls it _SET_MISSION_ENTITY_DIRT_PRESET). Its handler (image+0x3E90D90)
// passes the ped's 2 cells and a number to image+0x3E95DF0, which, for a number under 300, looks the number up in the
// game's height table (per body type; each entry has a height in cm and a scale) and, when the table has it, sets that
// scale as the ped's base scale in its body record (image+0x29688F0, +0x30); it answers 1 when it did, 0 when the table
// has no such height. Body Scale is the record's override on top of that (vi_addr.hpp, run by vimenu.asi).
// A hat or glasses going on was seen to lose a scale: Keep Height & Scale sends the height again every 2 s (the game's
// function returns at once when it is unchanged) and has the game apply the scale in use to the ped again (vi_addr.hpp
// SCALE_APPLY, with the override set again first while Body Scale is in use).
inline constexpr nat::native height_cm = {"ped height in cm (0x895DCFB4698674C9)", 0x895DCFB4698674C9ull, 0x03E90D90u, 3, 1, "image+0x3E95DF0"};
inline constexpr nat::native body_req = {"vimenu: body scale (the game's own functions)", vx::vi::addr::request_hash, 0, 4, 3, "vimenu"};
constexpr int height_lo = 140, height_hi = 220;
struct body_state {
    int height = 35;           // index into height_lo..height_hi (175 cm)
    bool height_on = false;    // a height was set (Keep sends it again)
    float scale = 1.0f;
    bool scale_on = false;     // an override was set (Keep sends it again)
    bool keep = false;
    DWORD next = 0;
    call_once h, s;
    bool h_quiet = false, s_quiet = false; // a Keep resend: logged only when something is wrong
};
inline body_state g_body;
inline std::vector<std::string> height_names() {
    std::vector<std::string> v;
    for (int cm = height_lo; cm <= height_hi; ++cm) v.push_back(std::to_string(cm) + " cm");
    return v;
}
inline void height_send(bool quiet) {
    if (!has(g_me.ped) || g_body.h.busy()) return;
    g_body.h_quiet = quiet;
    g_body.h.post(&height_cm, {g_me.ped[0], g_me.ped[1], static_cast<uint64_t>(height_lo + g_body.height)});
}
inline void scale_send(uint32_t op, bool quiet) {
    if (!has(g_me.ped) || g_body.s.busy()) return;
    g_body.s_quiet = quiet;
    uint32_t bits = 0;
    std::memcpy(&bits, &g_body.scale, 4);
    g_body.s.post(&body_req, {op, 0, 0, bits});
}
inline void body_tick(bool p, bool x) {
    uint64_t r[4];
    if (g_body.h.busy()) {
        const int st = g_body.h.poll(r);
        if (st != 0) {
            const std::string cm = std::to_string(height_lo + g_body.height) + " cm";
            if (st < 0) note("Height " + cm + ": refused");
            else if (r[0] & 0xFF) { if (!g_body.h_quiet) note("Height " + cm + ": set (the game's height table has it)"); }
            else note("Height " + cm + ": the game's height table has no such height (nothing changed); try another");
        }
    }
    if (g_body.s.busy()) {
        const int st = g_body.s.poll(r);
        if (st != 0) {
            namespace ad = vx::vi::addr;
            const uint32_t res = st < 0 ? ad::BAD_REQUEST : static_cast<uint32_t>(r[0]);
            char b[160];
            sprintf_s(b, "Body Scale: %s (now %.2f%s)", st < 0 ? "refused" : ad::text(res), ad::scale_of(r[2]), (r[2] >> 32) ? "" : ", off");
            if (res != ad::OK || !g_body.s_quiet) note(b);
            if (res != ad::OK) g_body.scale_on = false;
        }
    }
    if (!g_body.keep || !p || !x || GetTickCount() < g_body.next) return;
    g_body.next = GetTickCount() + 2000;
    if (g_body.height_on) height_send(true);
    if (g_body.height_on || g_body.scale_on) {
        const float keep = g_body.scale;
        if (!g_body.scale_on) g_body.scale = 0.0f; // the scale cell 0: only apply again
        scale_send(vx::vi::addr::SCALE_APPLY, true);
        g_body.scale = keep;
    }
}
inline void body_rows(std::vector<item> &v, bool p, bool x) {
    v.push_back(header("Body (Experimental)"));
    v.push_back(list("Height", std::string("Your height: the game's own height setting, which takes the heights its height table has "
                     "(Status says if it did). Not yet tried in the game.") + exp_note, &g_body.height, height_names(), [] {
        g_body.height_on = true;
        height_send(false);
    }));
    v.back().enabled = p && x;
    v.push_back(fslider("Body Scale", std::string("Makes you bigger or smaller (1 = normal), through the game's own scale override. "
                        "Not yet tried in the game.") + exp_note, &g_body.scale, 0.3f, 3.0f, 0.05f, [] {
        g_body.scale_on = true;
        scale_send(vx::vi::addr::SCALE_SET, false);
    }));
    v.back().enabled = p && x;
    v.push_back(button("Normal Size", std::string("Takes the scale override off (your height stays).") + exp_note, [] {
        g_body.scale = 1.0f;
        g_body.scale_on = false;
        scale_send(vx::vi::addr::SCALE_CLEAR, false);
    }, p && x));
    v.push_back(check("Keep Height & Scale", std::string("Every 2 s: sends your height again and has the game apply your scale to "
                      "your body again, so a hat or glasses going on does not lose them.") + exp_note, &g_body.keep, {}, p && x));
}

inline void page_look(std::vector<item> &v, bool p, bool x) {
    if (!g_note.empty()) v.push_back(status_row());
    undress_rows(v, p, x);
    v.push_back(button("Copy Outfit Of Nearest Ped", std::string("You wear what the nearest person wears.") + look_note, [] { g_nearest_ped.start(2); },
                       p && x && !g_look.busy()));
    v.push_back(button("Copy Look Of Nearest Ped", std::string("Their whole look (hair and body too).") + look_note, [] { g_nearest_ped.start(4); },
                       p && x && !g_look.busy()));
    v.push_back(sub("Clothing", "Wear any piece the game has for you, by category (hats, glasses, jackets, tops, pants, shoes...), or take one off.", P_CLOTHES));
    v.push_back(sub("Outfits", "The model's numbered outfits (outfit_00 ...).", P_OUTFITS));
    v.push_back(header("Jason & Lucia"));
    v.push_back(button("Clear Jason's Saved Hat", std::string("Clears his remembered hat slot: the hat stays on now and is gone the next time the game dresses him.") + exp_note,
                       [] { g_ch.fire(&head_slot_clear, {perschar_jason, 0}); note("Jason's saved hat cleared (shows next time he is dressed)"); }, p && x));
    v.push_back(button("Clear Lucia's Saved Hat", std::string("Clears her remembered hat slot: the hat stays on now and is gone the next time the game dresses her.") + exp_note,
                       [] { g_ch.fire(&head_slot_clear, {perschar_lucia, 0}); note("Lucia's saved hat cleared (shows next time she is dressed)"); }, p && x));
    body_rows(v, p, x);
}

// The Clothing picker's rows at the top of the Clothing page (vi_clothes.hpp sets this; without that file, none).
inline void (*g_clothes_rows)(std::vector<item> &v, bool p, bool x) = nullptr;
// Clothing by category: the game's slots (joaat of the garment noun), each taken off on its own.
struct cloth_slot { const char *label; uint32_t hash; };
struct cloth_cat { const char *label; std::vector<cloth_slot> slots; };
inline const std::vector<cloth_cat> &cloth_cats() {
    static const std::vector<cloth_cat> c = {
        {"Hats & Head", {{"Hat", 0x9925C067u}, {"Bandana", 0xB8F8D0AEu}, {"Mask", 0x7505EF42u}, {"Headphones", 0xBCC9A791u}}},
        {"Eyewear", {{"Glasses", 0x05CB9F45u}, {"Sunglasses", 0xD49A5421u}, {"Goggles", 0x7A4CDFC3u}}},
        {"Jackets & Coats", {{"Jacket", 0xB82D0DBAu}, {"Coat", 0xE06D30CEu}, {"Hoodie", 0x70D4BE6Au}, {"Sweatshirt", 0x690FFEE0u},
                             {"Vest", 0x485EE834u}, {"Gilet", 0xAC641C9Au}}},
        {"Tops", {{"Shirt", 0x1B3E549Cu}, {"T-Shirt", 0xB7174333u}, {"Tank Top", 0x3F50F104u}}},
        {"Lower", {{"Pants", 0x1D4C528Au}, {"Shorts", 0x917311A8u}, {"Skirt", 0xA0E3AB7Fu}}},
        {"Shoes", {{"Shoes", 0xD7C6BADDu}}},
        {"Jewelry & Watches", {{"Necklace", 0x284F1925u}, {"Bracelet", 0xE42FA6F7u}, {"Watch", 0x7FE84E9Eu}}},
        {"Underwear", {{"Bra", 0xA997270Cu}, {"Underwear", 0x768BC00Au}}},
    };
    return c;
}
inline int g_cloth_cat = 0;
inline void take_off(uint32_t slot, const char *what) {
    if (!has(g_me.ped)) { note("no ped"); return; }
    look_job j;
    j.mode = 2;
    j.src[0] = j.dst[0] = g_me.ped[0];
    j.src[1] = j.dst[1] = g_me.ped[1];
    j.remove_slot = slot;
    j.what = std::string("take off ") + what;
    g_look.add(j);
}
inline void page_clothes(std::vector<item> &v, bool p, bool x) {
    if (!g_note.empty()) v.push_back(status_row());
    if (g_clothes_rows) g_clothes_rows(v, p, x);
    const auto &cs = cloth_cats();
    if (g_clothes_rows) v.push_back(header("Take Off"));
    for (int i = 0; i < static_cast<int>(cs.size()); ++i)
        v.push_back(go(cs[static_cast<size_t>(i)].label, "", P_CLOTHES_CAT, [i] { g_cloth_cat = i; }));
    v.push_back(button("Dress Again", "Back to the look you had before Undress Me.", [] { dress_again(); }, p && x && !g_look.busy()));
    (void)p;
}
inline void page_clothes_cat(std::vector<item> &v, bool p, bool x) {
    if (!g_note.empty()) v.push_back(status_row());
    const auto &cs = cloth_cats();
    if (g_cloth_cat < 0 || g_cloth_cat >= static_cast<int>(cs.size())) return;
    for (const auto &sl : cs[static_cast<size_t>(g_cloth_cat)].slots) {
        const uint32_t h = sl.hash;
        const char *l = sl.label;
        v.push_back(button(std::string("Take Off ") + l, std::string("Removes what you wear in this slot (nothing changes if it is empty).") + look_note,
                           [h, l] { take_off(h, l); }, p && x && !g_look.busy()));
    }
}

inline void page_outfits(std::vector<item> &v, bool p, bool x) {
    if (!g_note.empty()) v.push_back(status_row());
    v.push_back(islider("Outfit Number", "outfit_00 is the model's default; not every model has every number.", &g_outfit_n, 0, 60, 1));
    v.push_back(button("Wear Outfit", std::string("Loads the outfit number for the character you are and puts it on (through "
                       "larp's outfit wrapper; a model has only some numbers).") + exp_note, [] {
        char n[32];
        sprintf_s(n, "outfit_%02d", g_outfit_n);
        g_outfit.start(g_me.ped, joaat(n), n);
    }, p && x && !g_outfit.step));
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
    // Idea from ViceHook, MIT (our own chain: shoot_tick / aim_tick / boom_tick). No one-shot-kill row exists to sit
    // beside; Force Gun (Superpowers) shares its shooting and aim reads.
    v.push_back(check("Explosive Bullets", std::string("What you shoot at while aiming explodes (a person, vehicle or object; never you).") + exp_note,
                      &o.explosive, [] {
        if (o.explosive) g_booms = g_booms_logged = 0;
        boom_log(o.explosive ? "on" : "off");
    }, p && x));
    v.push_back(islider("Explosive Bullets Type", "The explosion type of Explosive Bullets.", &o.boom_type, 0, 40, 1));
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
    register_page(P_TEMPER, "Criminal Profile", page_temper);
    register_page(P_PEDS, "Ped Models", page_peds);
    register_page(P_STORY, "Story Characters", page_story);
    register_page(P_PED_CAT, "Ped Models", page_ped_cat);
    register_page(P_PED_GROUPS, "All People & Animals", page_ped_groups);
    register_page(P_PED_LIST, "People & Animals", page_ped_list);
    register_page(P_PED_RECORDS, "Story Records", page_ped_records);
    register_page(P_LOOK, "Player Appearance", page_look);
    register_page(P_OUTFITS, "Outfits", page_outfits);
    register_page(P_CLOTHES, "Clothing", page_clothes);
    register_page(P_CLOTHES_CAT, "Clothing", page_clothes_cat);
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
