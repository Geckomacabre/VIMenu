// VI Menu as a Script Hook VI plugin (vimenu.asi) for larp: the same menu as the VX Overlay add-on's F5 menu, with no
// ReShade. It runs on the game's own script thread (larp's Script Hook VI, LARP_SHVI=1) and is drawn by larp's overlay.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// How the add-on's parts are carried over:
// - Natives: the pages post their calls to the trainer channel (trainer.h) as before. This plugin makes that channel
//   itself ("Local\VictoryTrainer.<pid>") and, on each script tick, runs what was posted through Script Hook VI
//   (nativeInit / nativePush64 / nativeCall), as Darner's host did (darner-hle shvi_trainer.rs): POSTED -> DONE, or
//   REPEATING every repeat_ms; a text argument is passed as a pointer to the slot's text.
// - Drawing: larp's overlay (larp_set_host, larp_api.h): the menu as a panel at the left (or right) side, the HUD
//   (speedometer, clock, coordinates...) as a small panel in the bottom right corner.
// - Input: the keyboard (only while the game's window is in front) and the host pads' buttons from larp. While the
//   menu is open larp gives the title no input.
// - Settings: vimenu.ini beside this file (ReShade.ini's sections and keys); the pages' own files beside it too.
//
// vimenu.ini [VIMenu]: OpenKey = F5 (F1-F12, or a virtual-key number); ControllerDrivesMenu = 0 (1: once open, the
// D-pad, A and B drive the menu); PadOpenButtons = 0 (GameInput bits as a number; none by default, since every pad combo
// the game leaves free clashes with something, RB + D-pad Right with the character switch).
#define VX_ASI 1
#include <windows.h>
#include "imgui.h"
#include "reshade.hpp"
#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <deque>
#include <string>
#include <unordered_map>
#include <vector>
#include "../feed.h"
#include "../trainer_menu.hpp"
#include "../police.hpp"
#include "../vmenu.hpp"
#include "../vi_modules.hpp"
#include "../vi_wallet.hpp"
#include "../vi_addr.hpp"
#include "larp_api.h"

namespace vx_asi {

// ---------------------------------------------------------------- Script Hook VI and larp

struct shvi_t {
    void (*scriptRegister)(uintptr_t, void (*)()) = nullptr;
    void (*scriptWait)(uint32_t) = nullptr;
    void (*nativeInit)(uint64_t) = nullptr;
    void (*nativePush64)(uint64_t) = nullptr;
    uint64_t *(*nativeCall)() = nullptr;
    void (*shviLog)(const char *) = nullptr;

    bool load() {
        HMODULE m = GetModuleHandleW(L"ScriptHookVI.dll");
        if (!m)
            return false;
        auto get = [m](auto &f, const char *name) {
            f = reinterpret_cast<std::remove_reference_t<decltype(f)>>(reinterpret_cast<void *>(GetProcAddress(m, name)));
            return f != nullptr;
        };
        bool ok = get(scriptRegister, "scriptRegister") & get(scriptWait, "scriptWait") & get(nativeInit, "nativeInit") &
                  get(nativePush64, "nativePush64") & get(nativeCall, "nativeCall");
        get(shviLog, "shviLog");
        return ok;
    }
};

shvi_t g_shvi;
const larp_api *g_larp = nullptr;

void log(const char *fmt, ...) {
    char b[512];
    va_list a;
    va_start(a, fmt);
    vsnprintf(b, sizeof(b), fmt, a);
    va_end(a);
    if (g_shvi.shviLog)
        g_shvi.shviLog(b);
    else
        OutputDebugStringA(b);
}

// ---------------------------------------------------------------- the calls, in the log

// Each call the pages ask for is logged before it runs (but the player and clock reads polled all the time, the
// same call with the same arguments again within 5 s, and moves within a second of the last), so after a crash the log's last lines say what was asked last.
struct call_log {
    struct last { uint64_t hash, digest, at; };
    std::vector<last> seen;

    // By hash through an index made on first use (a scan of the ~1,800 natives ran for every call logged).
    static const char *name_of(uint64_t hash) {
        static const std::unordered_map<uint64_t, const char *> index = [] {
            std::unordered_map<uint64_t, const char *> m;
            m.reserve(sizeof(vx::nat::all) / sizeof(vx::nat::all[0]));
            for (const auto &n : vx::nat::all)
                m.emplace(n.hash, n.name);
            return m;
        }();
        const auto it = index.find(hash);
        // A hash only VISE names (natives_vise.hpp): its name in the log too.
        return it == index.end() ? vx::nat::vise_name(hash) : it->second;
    }
    static bool polled(const char *name) {
        static const char *const reads[] = {"PLAYER_PED_ID", "GET_ENTITY_COORDS", "GET_VEHICLE_PED_IS_USING",
                                            "GET_PLAYER_WANTED_LEVEL", "GET_PED_MAX_HEALTH", "GET_ENTITY_HEADING",
                                            "GET_ENTITY_SPEED", "GET_PLAYER_INDEX", "GET_CLOCK_HOURS", "GET_CLOCK_MINUTES"};
        for (const char *r : reads)
            if (name && std::strcmp(name, r) == 0)
                return true;
        return false;
    }
    // The Clothing picker's reads (vi_clothes.hpp): thousands, once per ped model; it logs them in one "vimenu: clothing:" line.
    static bool quiet(uint64_t hash) { return hash == 0x8822848B713C385Eull || hash == 0xDD880D8F2B9452E2ull; }
    void note(const vx::tr::slot &s, const uint64_t *args, uint32_t argc, const char *text, uint64_t now) {
        const char *name = name_of(s.hash);
        if (polled(name) || quiet(s.hash))
            return;
        uint64_t d = 1469598103934665603ull;
        auto mix = [&d](uint64_t v) { d = (d ^ v) * 1099511628211ull; };
        for (uint32_t i = 0; i < argc; ++i)
            mix(args[i]);
        for (const char *t = text; *t; ++t)
            mix(static_cast<unsigned char>(*t));
        // Calls made every tick while something moves (No Clip, Fast Run and Super Jump's pushes, the flying car,
        // nitro, the freecam, black hole and magnet) at most once a second each: a log line a tick otherwise.
        static const char *const moves[] = {"SET_ENTITY_COORDS", "SET_ENTITY_VELOCITY", "SET_ENTITY_ROTATION",
                                            "SET_VEHICLE_FORWARD_SPEED", "SET_CAM_COORD", "SET_CAM_ROT",
                                            "SET_FOCUS_POS_AND_VEL"};
        bool move = false;
        for (const char *m : moves)
            move |= name && std::strcmp(name, m) == 0;
        for (auto &l : seen)
            if (l.hash == s.hash) {
                if ((l.digest == d && now < l.at + 5000) || (move && now < l.at + 1000))
                    return;
                l.digest = d;
                l.at = now;
                d = 0;
                break;
            }
        if (d != 0)
            seen.push_back({s.hash, d, now});
        char line[480];
        int n = name ? snprintf(line, sizeof(line), "vimenu: calls %s(", name)
                     : snprintf(line, sizeof(line), "vimenu: calls %016llx(", static_cast<unsigned long long>(s.hash));
        for (uint32_t i = 0; i < argc && n > 0 && n < static_cast<int>(sizeof(line)) - 40; ++i) {
            if (i == s.text_arg)
                n += snprintf(line + n, sizeof(line) - n, "%s\"%.40s\"", i ? ", " : "", text);
            else
                n += snprintf(line + n, sizeof(line) - n, "%s%llx", i ? ", " : "", static_cast<unsigned long long>(args[i]));
        }
        if (n > 0 && n < static_cast<int>(sizeof(line)) - 30)
            snprintf(line + n, sizeof(line) - n, s.repeat_ms ? ") every %u ms" : ")", s.repeat_ms);
        log("%s", line);
    }
};

call_log g_calls;

// ---------------------------------------------------------------- async natives: the game's wrappers, or refused

// The game's async natives (creating entities, giving one weapon, changing a look or an outfit) build a script Task
// from their last argument: a Task<T> type token in the calling script program's type space. A plugin is not a script
// program, and the pages pass made-up numbers there (as "call sites"). The game then crashes in its allocator moments
// later: 2026-12-06, 40 ms after _FINALIZE_APPEARANCE_REQUEST from Strip (image+0x558f29b, as in three earlier
// crashes). chiev-vi (github.com/Lechefdev/chiev-vi, docs/TRAINER.md section 5) found the same with every token a
// plugin can pass; what works is calling the game's own script wrappers with the task held. larp (LarpApi version 2,
// script_call) runs those for vehicles, objects and peds: see wrapper_routes below. The rest are refused, never called.
struct async_native { uint64_t hash; const char *name; };
constexpr async_native async_natives[] = {
    {0x7CB2C44217AD78A0ull, "_FINALIZE_APPEARANCE_REQUEST"},
    {0xCB938A84ADA7AA53ull, "_APPLY_APPEARANCE_REQUEST_TO_PED_ASYNC"},
    {0x0D705C30D6E46F42ull, "ped outfit (0x0D705C30D6E46F42)"},
    {0xE964952958DEF7B3ull, "_CREATE_VEHICLE_ASYNC"},
    {0xB5D931480F975EE7ull, "_CREATE_OBJECT_ASYNC"},
    {0x84FAC91ED5FE7B56ull, "VI_CREATE_PED_ASYNC"},
    {0x2871A7B6560A108Eull, "ped by hash (0x2871A7B6560A108E)"},
    {0x369B62E9F091CA37ull, "VI_CREATE_WORLD_ITEM_ASYNC"},
    {0xF6B90B9A3B4F8493ull, "_GIVE_WEAPON (VI_GIVE_ITEM_TO_PED_ASYNC)"},
    {0x8D3BF9249A7145EEull, "_REQUEST_MODEL_ASYNC"},
};
const char *async_name(uint64_t hash) {
    for (const auto &a : async_natives)
        if (a.hash == hash)
            return a.name;
    return nullptr;
}

// What larp runs instead: the game's own wrappers in its "native" script program, which pass the right Task<T>
// themselves (chiev-vi, confirmed there in game on this build: ped and object 2026-11-26, vehicle 2026-11-27). The
// wrapper's cells are built from what the page asked for (model, position, heading) exactly as chiev-vi built them
// (trainer.hpp SpawnVehicle / SpawnObject / SpawnPed); the pages' own flags and trailing "call site" are not passed.
constexpr uint32_t native_program = 0x48391B87u;
struct wrapper_route { uint64_t hash; uint32_t offset; uint32_t argc; const char *what; };
constexpr wrapper_route wrapper_routes[] = {
    {0xE964952958DEF7B3ull, 0xFFFFFF01u, 13, "vehicle"}, // larp's vehicle wrapper (the ped wrapper, re-aimed)
    {0xB5D931480F975EE7ull, 0x1BE38u, 10, "object"},     // native.func_01BE38
    {0x84FAC91ED5FE7B56ull, 0x18247u, 13, "ped"},        // native.func_018247
    // Strip / Undress / Dress Again / copy a look: larp's look wrappers (the ped wrapper re-aimed at the appearance
    // natives, larp 2026-12-06). The program has no wrapper of its own for them; the task type passed is its
    // Task<Look> (0xF80), the type its own look natives are called with.
    {0x7CB2C44217AD78A0ull, 0xFFFFFF05u, 13, "look finalize"},
    {0xCB938A84ADA7AA53ull, 0xFFFFFF06u, 13, "look apply"},
    // Outfits: larp's outfit wrapper (the ped wrapper re-aimed at the ped outfit native, larp 2026-12-07; an older
    // larp answers it unsupported and the page says refused).
    {0x0D705C30D6E46F42ull, 0xFFFFFF07u, 13, "look outfit"},
    // Weapons: larp's give wrapper (re-aimed at VI_GIVE_ITEM_TO_PED_ASYNC, larp 2026-12-07).
    {0xF6B90B9A3B4F8493ull, 0xFFFFFF08u, 13, "give weapon"},
};
constexpr uint64_t look_task_type = 0xF80;
bool is_look_route(const wrapper_route &r) { return r.offset == 0xFFFFFF05u || r.offset == 0xFFFFFF06u || r.offset == 0xFFFFFF07u || r.offset == 0xFFFFFF08u; }
// Becoming any person: chiev-vi's player switch (their core's sentinel 0xFFFFFF04: the engine's own switch on a
// person's ped), which larp runs as script_call(native, 0xFFFFFF04, the person's 2 cells) -> 1 switched, 2 already
// the player, 0 refused. CHANGE_PLAYER_PED switches only between Jason and Lucia. The pages post this made-up hash
// (no game native has it) with the person's 2 cells.
constexpr uint64_t become_hash = 0x4C41525042454321ull;
constexpr uint32_t become_offset = 0xFFFFFF04u;
// Adding cash: the game's own playercash body ($250,000), which larp-sf-cash runs as script_call(native, 0xFFFFFF09) at
// the engine's next call of the cheat program's LB/RB handler (LARP_SHVI_CASH=1). The money page posts this made-up
// hash ("LARPCASH", vi_money.hpp larp_cash) with no cells.
constexpr uint64_t cash_hash = 0x4C41525043415348ull;
constexpr uint32_t cash_offset = 0xFFFFFF09u;
// Setting cash exactly (Money > Set Cash To / Set Bank To / Set Stash To): the game's own inventory code, called from
// here on the script thread (vi_wallet.hpp, ported from Kerosene, MIT). The money page posts this made-up hash
// ("VIMNWALT", vi_money.hpp wallet_set; no game native has it) with cells (bucket 0 cash / 1 bank / 2 stash / 3 savings,
// amount, and optionally the carry limit for cash; amount 0 only reads). ret: [0] result (vi_wallet.hpp), [1] before, [2] after, [3] stacks, [4..7] the game's cash, bank,
// stash and total after. Never passed on to the game as a native.
constexpr uint64_t wallet_hash = 0x56494D4E57414C54ull;
// Licence Plate text, Random Plate and Body Scale: the game's own functions, called from here on the script thread
// (vi_addr.hpp). The pages post this made-up hash ("VIMNADDR"; no game native has it) with cells (op, the vehicle's 2
// cells, the scale's float bits) and the plate text in the slot's text. ret: [0] result (vi_addr.hpp), [1] before,
// [2] after. Never passed on to the game as a native.
constexpr uint64_t addr_hash = vx::vi::addr::request_hash;
constexpr uint32_t pad_lb_rb = 0x400u | 0x800u; // LARP_PAD_LEFT_SHOULDER | LARP_PAD_RIGHT_SHOULDER
const wrapper_route *route_of(uint64_t hash) {
    for (const auto &r : wrapper_routes)
        if (r.hash == hash)
            return &r;
    return nullptr;
}

// The wrapper's 13 cells (the first r.argc used) from the page's cells `in`.
void wrapper_cells(const wrapper_route &r, const uint64_t *in, uint32_t n, uint64_t out[13]) {
    auto cell = [&](uint32_t i) { return i < n ? in[i] : 0ull; };
    for (int i = 0; i < 13; ++i)
        out[i] = 0;
    if (r.offset == 0xFFFFFF01u) {
        // The page's 96-byte request (12 cells) gives the model (+0x00), position (+0x20, +0x28) and heading
        // (+0x30); the rest as the game's initializer (native.func_00D151) and its caller leave it: -1 at +0x1C,
        // 1 at +0x3A and +0x45, -1.0 at +0x54. Cell 12, the cancellation token, stays 0.
        out[0] = cell(0);
        out[3] = 0xFFFFFFFFull << 32;
        out[4] = cell(4);
        out[5] = cell(5) & 0xFFFFFFFFull;
        out[6] = cell(6) & 0xFFFFFFFFull;
        out[7] = 1ull << 16;
        out[8] = 1ull << 40;
        out[10] = 0xBF800000ull << 32;
        // A styled vehicle (police cars and the like): the population set at +0x08 and its entry at +0x3C, as the
        // game's own spawner passes them (native.ysc.cs func_02CD4A). Left out (0) for a plain model, as before.
        const uint32_t style = static_cast<uint32_t>(cell(1));
        if (style) {
            out[1] = style;
            out[7] |= cell(7) & 0xFFFFFFFF00000000ull;
        }
    } else if (r.offset == 0xFFFFFF05u) {
        out[0] = cell(0);         // the appearance request; token 0; the task type (the native's 3rd cell)
        out[2] = look_task_type;
    } else if (r.offset == 0xFFFFFF08u) {
        for (int i = 0; i < 8; ++i)
            out[i] = cell(i);     // the ped (2 cells), the 48-byte give request (6); token 0; the task type (10th cell)
        out[9] = look_task_type;
    } else if (r.offset == 0xFFFFFF07u) {
        out[0] = cell(0);         // the ped (2 cells), the outfit hash; token 0; the task type (the native's 5th cell)
        out[1] = cell(1);
        out[2] = cell(2) & 0xFFFFFFFFull;
        out[4] = look_task_type;
    } else if (r.offset == 0xFFFFFF06u) {
        out[0] = cell(0);         // the ped (2 cells), the request; token 0; the task type (the native's 5th cell)
        out[1] = cell(1);
        out[2] = cell(2);
        out[4] = look_task_type;
    } else if (r.offset == 0x1BE38u) {
        out[0] = cell(0); // model, position (2 cells); flags, int and token 0
        out[1] = cell(1);
        out[2] = cell(2);
    } else {
        out[0] = cell(0); // model, position (2 cells), heading
        out[1] = cell(1);
        out[2] = cell(2);
        out[3] = cell(3);
        out[6] = 1; // the third flag and the one after the int, as a shipped script calls the native
        out[10] = 1;
    }
}

// Reads n bytes of the game's memory if committed and readable.
bool read_mem(uint64_t addr, void *out, size_t n) {
    MEMORY_BASIC_INFORMATION mbi = {};
    if (!addr || !VirtualQuery(reinterpret_cast<void *>(addr), &mbi, sizeof(mbi)) || mbi.State != MEM_COMMIT ||
        (mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD)) ||
        !(mbi.Protect & (PAGE_READONLY | PAGE_READWRITE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_WRITECOPY)))
        return false;
    if (addr + n > reinterpret_cast<uint64_t>(mbi.BaseAddress) + mbi.RegionSize)
        return false;
    std::memcpy(out, reinterpret_cast<const void *>(addr), n);
    return true;
}
// A creation task: its status byte (3 running, 5 complete) and the entity it made (+0x28, 2 cells).
uint8_t task_status(uint64_t task) {
    uint8_t s = 0;
    return read_mem(task + 0x12, &s, 1) ? s : 0;
}
bool task_made(uint64_t task) {
    uint64_t h[2] = {};
    return read_mem(task + 0x28, h, 16) && (h[0] | h[1]);
}

// Tasks larp holds for us: let go 5 s after they finish (the pages read the entity well before) or after 30 s.
struct held_task { uint64_t task, pin, since, done_at; const char *what; };
std::vector<held_task> g_held;

void release_held(uint64_t now) {
    for (size_t i = 0; i < g_held.size();) {
        held_task &h = g_held[i];
        if (!h.done_at && (task_status(h.task) == 5 || task_made(h.task)))
            h.done_at = now;
        if ((h.done_at && now >= h.done_at + 5000) || now >= h.since + 30000) {
            log("vimenu: %s task %llx let go (%s)", h.what, static_cast<unsigned long long>(h.task),
                h.done_at ? (task_made(h.task) ? "made" : "finished, nothing made") : "never finished");
            g_larp->script_unpin(h.pin);
            g_held.erase(g_held.begin() + static_cast<ptrdiff_t>(i));
            continue;
        }
        ++i;
    }
}

// ---------------------------------------------------------------- calls the game keeps per script

// On a ped, some natives set no flag: they add or remove an entry keyed by (the calling script's thread id,
// 0x48391B87) in a set the ped keeps per feature, and the feature holds while any entry is left (b99f876b: add 0x1A33B30,
// remove 0x1171240, the thread id from 0x11712A0 = the current script thread of the title's thread block +0x1478).
// Every native that reaches them, found by scanning .text for calls to both (2026-12-07), with the set and the flag
// value (cell 2) that adds:
//   SET_ENTITY_INVINCIBLE   0x3C26990 set 1, adds on 1      FREEZE_ENTITY_POSITION 0x3C32630 set 0, adds on 1
//   SET_ENTITY_COLLISION    0x3C27BA0 set 2, adds on 0      SET_ENTITY_VISIBLE     0x3C259A0 set 3, adds on 0
//   SET_EVERYONE_IGNORE_PLAYER 0x3E96610 set 7, adds on 1   (and SET_POLICE_IGNORE_PLAYER, two unnamed: not used here)
// larp runs this plugin on whichever game script makes the first native call of a frame, so a clear can run under
// another script than its set and remove nothing (the likely cause of God Mode and Freeze staying on, 2026-12-07).
// GET_ID_OF_THIS_THREAD returns that same id (0x4468FF0 calls 0x11712A0), so each set is recorded with the thread it
// ran under, and a clear is run again, with its own arguments, on a tick of each thread a set ran under, until none is
// left (60 s at most). Each step is logged. Vehicles and objects take another branch (a plain flag): recording them
// does no harm.
struct owner_ledger {
    struct rule { uint64_t hash; bool adds_on_nonzero; };
    struct entry {
        uint64_t hash, e0, e1;
        std::vector<int32_t> threads; // the threads a set ran under, not yet cleared there
        std::vector<uint64_t> clear;  // the clear call's arguments, run again
        uint64_t off_until = 0;       // a clear waits for those threads' ticks until then (0: none waiting)
        uint64_t last = 0;
    };
    std::vector<rule> rules;
    std::vector<entry> entries;
    uint64_t hash_thread = 0;

    void init() {
        const std::pair<const char *, bool> keyed[] = {{"SET_ENTITY_INVINCIBLE", true}, {"FREEZE_ENTITY_POSITION", true},
                                                       {"SET_EVERYONE_IGNORE_PLAYER", true}, {"SET_ENTITY_COLLISION", false},
                                                       {"SET_ENTITY_VISIBLE", false}};
        for (const auto &k : keyed)
            if (const auto *n = vx::trainer::find(k.first)) rules.push_back({n->hash, k.second});
        if (const auto *n = vx::trainer::find("GET_ID_OF_THIS_THREAD")) hash_thread = n->hash;
    }
    const rule *scoped(uint64_t hash, uint32_t argc) const {
        if (!hash_thread || argc < 3) return nullptr;
        for (const auto &r : rules)
            if (r.hash == hash) return &r;
        return nullptr;
    }
    static const char *name(uint64_t hash) {
        for (const auto &n : vx::nat::all)
            if (n.hash == hash) return n.name;
        return "?";
    }
    // The script thread this tick runs under (the id the game keys those entries with).
    int32_t this_thread() const {
        g_shvi.nativeInit(hash_thread);
        const uint64_t *r = g_shvi.nativeCall();
        return r ? static_cast<int32_t>(r[0]) : 0;
    }
    static std::string list(const std::vector<int32_t> &t) {
        std::string s;
        for (int32_t v : t) s += (s.empty() ? "" : ", ") + std::to_string(v);
        return s;
    }
    static std::string call_text(uint64_t hash, const std::vector<uint64_t> &a) {
        std::string s = std::string(name(hash)) + "(";
        char b[24];
        for (size_t i = 0; i < a.size(); ++i) {
            snprintf(b, sizeof(b), "%s%llx", i ? ", " : "", static_cast<unsigned long long>(a[i]));
            s += b;
        }
        return s + ")";
    }
    entry *get(uint64_t hash, uint64_t e0, uint64_t e1, bool make) {
        for (auto &e : entries)
            if (e.hash == hash && e.e0 == e0 && e.e1 == e1) return &e;
        if (!make) return nullptr;
        if (entries.size() >= 64) {
            // Oldest without a clear waiting goes (vehicles held invincible, peds left frozen by their pages...).
            auto old = entries.end();
            for (auto it = entries.begin(); it != entries.end(); ++it)
                if (!it->off_until && (old == entries.end() || it->last < old->last)) old = it;
            if (old == entries.end()) return nullptr;
            entries.erase(old);
        }
        entries.push_back({hash, e0, e1, {}, {}, 0, 0});
        return &entries.back();
    }
    // After one of those calls ran under `tid`.
    void ran(const rule &r, const uint64_t *a, uint32_t argc, int32_t tid, uint64_t now) {
        const bool adds = (static_cast<uint32_t>(a[2]) != 0) == r.adds_on_nonzero;
        const std::vector<uint64_t> args(a, a + argc);
        entry *e = get(r.hash, a[0], a[1], adds);
        if (!e) return;
        e->last = now;
        if (adds) {
            if (std::find(e->threads.begin(), e->threads.end(), tid) == e->threads.end()) {
                e->threads.push_back(tid);
                if (e->threads.size() <= 6)
                    log("vimenu: %s ran under script thread %d (set under: %s)", call_text(r.hash, args).c_str(), tid,
                        list(e->threads).c_str());
            }
            e->off_until = 0; // set again: no clear waits
            return;
        }
        const bool here = std::find(e->threads.begin(), e->threads.end(), tid) != e->threads.end();
        e->threads.erase(std::remove(e->threads.begin(), e->threads.end(), tid), e->threads.end());
        if (e->threads.empty()) {
            log("vimenu: %s ran under script thread %d%s", call_text(r.hash, args).c_str(), tid,
                here ? ", the one it was set under: cleared" : " (no set of ours recorded)");
            entries.erase(entries.begin() + (e - entries.data()));
            return;
        }
        e->clear = args;
        e->off_until = now + 60000;
        log("vimenu: %s ran under script thread %d, but it was set under %s: run again on their ticks",
            call_text(r.hash, args).c_str(), tid, list(e->threads).c_str());
    }
    // Once a tick: clears that wait, run under the threads that set them.
    void tick(uint64_t now) {
        bool waiting = false;
        for (const auto &e : entries) waiting |= e.off_until != 0;
        if (!waiting) return;
        const int32_t tid = this_thread();
        for (size_t i = 0; i < entries.size();) {
            entry &e = entries[i];
            if (!e.off_until) { ++i; continue; }
            if (now > e.off_until) {
                log("vimenu: %s: script thread(s) %s never ran this plugin again in 60 s: still set there",
                    call_text(e.hash, e.clear).c_str(), list(e.threads).c_str());
                entries.erase(entries.begin() + i);
                continue;
            }
            if (std::find(e.threads.begin(), e.threads.end(), tid) == e.threads.end()) { ++i; continue; }
            g_shvi.nativeInit(e.hash);
            for (uint64_t v : e.clear) g_shvi.nativePush64(v);
            g_shvi.nativeCall();
            e.threads.erase(std::remove(e.threads.begin(), e.threads.end(), tid), e.threads.end());
            log("vimenu: %s run again under script thread %d, which set it: %s", call_text(e.hash, e.clear).c_str(), tid,
                e.threads.empty() ? "cleared everywhere it was set" : ("still set under " + list(e.threads)).c_str());
            if (e.threads.empty()) { entries.erase(entries.begin() + i); continue; }
            ++i;
        }
    }
};

owner_ledger g_owners;

// ---------------------------------------------------------------- the channel's host

// Makes the channel the pages post to, and runs their calls on the script thread.
struct channel_host {
    vx::tr::block *b = nullptr;
    uint32_t refused = 0;

    bool create() {
        wchar_t name[64];
        swprintf_s(name, L"Local\\VictoryTrainer.%lu", GetCurrentProcessId());
        HANDLE mapping = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, sizeof(vx::tr::block), name);
        if (!mapping) {
            log("vimenu: the request channel was not made (error %lu): the menu can do nothing", GetLastError());
            return false;
        }
        if (GetLastError() == ERROR_ALREADY_EXISTS) {
            log("vimenu: another host already made the request channel: its requests are left to it");
            CloseHandle(mapping);
            return false;
        }
        b = static_cast<vx::tr::block *>(MapViewOfFile(mapping, FILE_MAP_READ | FILE_MAP_WRITE, 0, 0, sizeof(vx::tr::block)));
        if (!b) {
            log("vimenu: the request channel was not mapped (error %lu)", GetLastError());
            return false;
        }
        // A new mapping is zeroed: every slot FREE.
        b->magic_ = vx::tr::magic;
        b->version_ = vx::tr::version;
        b->size = sizeof(vx::tr::block);
        b->nslots = vx::tr::slots;
        b->base = reinterpret_cast<uint64_t>(GetModuleHandleW(nullptr));
        b->ready.store(1, std::memory_order_release);
        g_owners.init();
        return true;
    }

    // Runs slot `s` once; false if it was refused (then FAILED). `first`: its first call (logged).
    bool run(vx::tr::slot &s, uint64_t now, bool first) {
        auto fail = [&](uint32_t e) {
            if (refused++ < 50)
                log("vimenu: request refused: hash %016llx error %u", static_cast<unsigned long long>(s.hash), e);
            s.error = e;
            ++b->refused;
            s.state.store(vx::tr::FAILED, std::memory_order_release);
            return false;
        };
        const uint32_t argc = s.argc;
        if (argc > static_cast<uint32_t>(vx::tr::args))
            return fail(1);
        if (s.hash == become_hash)
            return run_become(s, now, first);
        if (s.hash == cash_hash)
            return run_cash(s, now, first);
        if (s.hash == wallet_hash)
            return run_wallet(s, now, first);
        if (s.hash == addr_hash)
            return run_addr(s, now, first);
        if (const char *name = async_name(s.hash)) {
            const wrapper_route *route = route_of(s.hash);
            if (route && larp_has_script_call(g_larp))
                return run_wrapper(s, *route, now, first);
            static uint32_t told = 0;
            if (told++ < 20)
                log(route ? "vimenu: refused %s: an async native, and this larp cannot run the game's wrapper for it (no script_call)"
                          : "vimenu: refused %s: an async native, it crashes the game when a menu calls it",
                    name);
            s.error = 5;
            ++b->refused;
            s.state.store(vx::tr::FAILED, std::memory_order_release);
            return false;
        }
        uint64_t args[vx::tr::args] = {};
        for (uint32_t i = 0; i < argc; ++i)
            args[i] = s.arg[i];
        char text[vx::tr::text + 1];
        std::memcpy(text, s.txt, vx::tr::text);
        text[vx::tr::text] = '\0';
        if (s.text_arg != 0xFFFFFFFFu) {
            if (s.text_arg >= argc)
                return fail(3);
            args[s.text_arg] = reinterpret_cast<uint64_t>(text);
        }
        if (first)
            g_calls.note(s, args, argc, text, now);
        const owner_ledger::rule *scoped = g_owners.scoped(s.hash, argc);
        const int32_t tid = scoped ? g_owners.this_thread() : 0;
        g_shvi.nativeInit(s.hash);
        for (uint32_t i = 0; i < argc; ++i)
            g_shvi.nativePush64(args[i]);
        const uint64_t *r = g_shvi.nativeCall();
        for (int i = 0; i < vx::tr::rets; ++i)
            s.ret[i] = r ? r[i] : 0;
        if (scoped)
            g_owners.ran(*scoped, args, argc, tid, now);
        ++s.calls;
        ++b->calls;
        return true;
    }

    // The player switch on the person in cells 0..1 (become_hash above). ret[0]: 1 switched, 2 already, 0 refused.
    // Errors: 5 this larp has no script_call, 6 larp could not run it.
    bool run_become(vx::tr::slot &s, uint64_t now, bool first) {
        uint64_t in[2] = {s.argc > 0 ? s.arg[0] : 0, s.argc > 1 ? s.arg[1] : 0};
        if (first)
            g_calls.note(s, in, 2, "", now);
        auto end = [&](uint32_t e, const char *why) {
            log("vimenu: switch to %llx:%llx not done: %s", static_cast<unsigned long long>(in[0]),
                static_cast<unsigned long long>(in[1]), why);
            s.error = e;
            ++b->refused;
            s.state.store(vx::tr::FAILED, std::memory_order_release);
            return false;
        };
        if (!larp_has_script_call(g_larp))
            return end(5, "this larp has no script_call");
        uint64_t r = 0;
        const int32_t st = g_larp->script_call(native_program, become_offset, in, 2, &r, 1, nullptr);
        if (st != larp_ok) {
            char why[64];
            snprintf(why, sizeof(why), "larp's script_call gave status %d", st);
            return end(6, why);
        }
        log("vimenu: switch to %llx:%llx: %s", static_cast<unsigned long long>(in[0]), static_cast<unsigned long long>(in[1]),
            r == 1 ? "done, you are that person" : r == 2 ? "already the player" : "refused (not a person)");
        for (int i = 0; i < vx::tr::rets; ++i)
            s.ret[i] = 0;
        s.ret[0] = r;
        ++s.calls;
        ++b->calls;
        return true;
    }

    // The game's playercash body (cash_hash above). larp waits for the cheat program's LB/RB handler, so LB+RB are
    // pressed for the call (the input hold let go meanwhile; the next frame says both again). ret[0]: 1 ran, 0 the cheat
    // object had no owner. Errors: 5 this larp has no script_call, 6 the cheat program's LB/RB handler did not come in
    // time (or the call failed), 8 larp refused it (an older larp, LARP_SHVI_CASH not 1, or a check failed: its log says).
    bool run_cash(vx::tr::slot &s, uint64_t now, bool first) {
        if (first)
            g_calls.note(s, nullptr, 0, "", now);
        auto end = [&](uint32_t e, const char *why) {
            log("vimenu: cash not added: %s", why);
            s.error = e;
            ++b->refused;
            s.state.store(vx::tr::FAILED, std::memory_order_release);
            return false;
        };
        if (!larp_has_script_call(g_larp))
            return end(5, "this larp has no script_call");
        const bool press = larp_has_pad_press(g_larp);
        if (press) {
            g_larp->hold_input(0);
            g_larp->pad_press(pad_lb_rb);
        }
        uint64_t r = 0;
        const int32_t st = g_larp->script_call(native_program, cash_offset, nullptr, 0, &r, 1, nullptr);
        if (press)
            g_larp->pad_press(0);
        if (st != larp_ok) {
            char why[128];
            snprintf(why, sizeof(why), "larp's script_call gave status %d (%s)", st,
                     st == larp_unsupported ? "refused: larp-sf-cash with LARP_SHVI_CASH=1 needed, or a check failed"
                     : st == larp_not_ready ? "the cheat program's LB/RB handler did not come in time"
                                            : "the call failed");
            return end(st == larp_unsupported ? 8 : 6, why);
        }
        log("vimenu: cash: %s", r == 1 ? "the game's playercash body ran ($250,000 as far as pocket and bank have room)"
                                       : "not run: the game's cheat object has no owner yet");
        for (int i = 0; i < vx::tr::rets; ++i)
            s.ret[i] = 0;
        s.ret[0] = r;
        ++s.calls;
        ++b->calls;
        return true;
    }

    // Cash set exactly (wallet_hash above): vi_wallet.hpp's checks, the write and the game's getters read back, logged.
    // Always DONE (the result in ret[0]) unless the request itself is malformed (FAILED, error 1).
    bool run_wallet(vx::tr::slot &s, uint64_t now, bool first) {
        if (first)
            g_calls.note(s, s.arg, s.argc, "", now);
        if (s.argc != 2 && s.argc != 3) {
            log("vimenu: wallet: not run: %u cells, 2 or 3 expected (bucket, amount, carry limit)", s.argc);
            s.error = 1;
            ++b->refused;
            s.state.store(vx::tr::FAILED, std::memory_order_release);
            return false;
        }
        const int64_t cap = s.argc == 3 ? static_cast<int64_t>(s.arg[2]) : vx::vi::wallet::wallet_cap;
        const vx::vi::wallet::outcome o = vx::vi::wallet::apply(static_cast<uint32_t>(s.arg[0]), static_cast<int64_t>(s.arg[1]), cap);
        log("vimenu: wallet: %s", o.line);
        s.ret[0] = o.result;
        s.ret[1] = static_cast<uint64_t>(o.before);
        s.ret[2] = static_cast<uint64_t>(o.after);
        s.ret[3] = o.stacks;
        s.ret[4] = static_cast<uint64_t>(o.cash);
        s.ret[5] = static_cast<uint64_t>(o.bank);
        s.ret[6] = static_cast<uint64_t>(o.stash);
        s.ret[7] = static_cast<uint64_t>(o.total);
        ++s.calls;
        ++b->calls;
        return true;
    }

    // Plate text, Random Plate, Body Scale (addr_hash above): vi_addr.hpp's checks, the game's functions, read back,
    // logged. Always DONE (the result in ret[0]) unless the request itself is malformed (FAILED, error 1).
    bool run_addr(vx::tr::slot &s, uint64_t now, bool first) {
        char text[vx::tr::text + 1];
        std::memcpy(text, s.txt, vx::tr::text);
        text[vx::tr::text] = '\0';
        if (first) {
            g_calls.note(s, s.arg, s.argc, text, now);
            if (s.argc >= 1 && s.arg[0] == vx::vi::addr::PLATE_SET)
                log("vimenu: addr: plate text asked: \"%.40s\"", text);
        }
        if (s.argc != 4) {
            log("vimenu: addr: not run: %u cells, 4 expected (op, vehicle, vehicle, scale)", s.argc);
            s.error = 1;
            ++b->refused;
            s.state.store(vx::tr::FAILED, std::memory_order_release);
            return false;
        }
        const vx::vi::addr::outcome o =
            vx::vi::addr::apply(static_cast<uint32_t>(s.arg[0]), s.arg[1], s.arg[2], s.arg[3], text);
        log("vimenu: addr: %s", o.line);
        for (int i = 0; i < vx::tr::rets; ++i)
            s.ret[i] = 0;
        s.ret[0] = o.result;
        s.ret[1] = o.before;
        s.ret[2] = o.after;
        ++s.calls;
        ++b->calls;
        return true;
    }

    // An async creation through the game's own wrapper (larp's script_call): ret[0] is the Task, as the native's
    // would be, held until release_held lets go. An instant refusal (complete at once, nothing made: an engine gate,
    // e.g. no script instance on the borrowed thread that may own entities) is tried again, up to 6 times, as
    // chiev-vi does. Errors: 6 larp could not run it, 7 the game refused it every time.
    bool run_wrapper(vx::tr::slot &s, const wrapper_route &r, uint64_t now, bool first) {
        uint64_t in[vx::tr::args] = {};
        const uint32_t n = std::min<uint32_t>(s.argc, static_cast<uint32_t>(vx::tr::args));
        for (uint32_t i = 0; i < n; ++i)
            in[i] = s.arg[i];
        if (first)
            g_calls.note(s, in, n, "", now);
        uint64_t cells[13];
        wrapper_cells(r, in, n, cells);
        static uint32_t logged = 0;
        auto end = [&](uint32_t e, const char *why) {
            if (logged++ < 40)
                log("vimenu: %s creation (model %016llx) not done: %s", r.what, static_cast<unsigned long long>(cells[0]), why);
            s.error = e;
            ++b->refused;
            s.state.store(vx::tr::FAILED, std::memory_order_release);
            return false;
        };
        const bool look = is_look_route(r);
        if (!look && !cells[0])
            return end(6, "no model");
        uint64_t task = 0, pin = 0;
        int32_t st = larp_failed;
        int tries = 0;
        for (; tries < 6; ++tries) {
            task = pin = 0;
            st = g_larp->script_call(native_program, r.offset, cells, r.argc, &task, 1, &pin);
            if (st != larp_ok || !task || look)
                break;
            if (!(task_status(task) == 5 && !task_made(task)))
                break;
            if (pin)
                g_larp->script_unpin(pin);
            pin = 0;
        }
        if (st != larp_ok || !task) {
            char why[96];
            snprintf(why, sizeof(why), "larp's script_call gave status %d, task %llx", st, static_cast<unsigned long long>(task));
            return end(6, why);
        }
        if (tries == 6)
            return end(7, "the game turned it down 6 times (finished at once, nothing made)");
        if (logged++ < 40)
            log(look ? "vimenu: %s (request %llx): task %llx, status %u, %s%s" : "vimenu: %s creation (model %016llx): task %llx, status %u, %s%s", r.what,
                static_cast<unsigned long long>(cells[0]), static_cast<unsigned long long>(task), task_status(task),
                pin ? "held" : "NOT held (it may be dropped)", tries ? " (after retries)" : "");
        if (pin)
            g_held.push_back({task, pin, now, 0, r.what});
        for (int i = 0; i < vx::tr::rets; ++i)
            s.ret[i] = 0;
        s.ret[0] = task;
        ++s.calls;
        ++b->calls;
        return true;
    }

    // The posted requests, and the repeating ones that are due.
    void tick(uint64_t now) {
        if (!b)
            return;
        b->beat.fetch_add(1, std::memory_order_relaxed);
        if (!g_held.empty())
            release_held(now);
        g_owners.tick(now);
        for (auto &s : b->s) {
            switch (s.state.load(std::memory_order_acquire)) {
            case vx::tr::POSTED:
                s.state.store(vx::tr::RUNNING, std::memory_order_relaxed);
                if (run(s, now, true)) {
                    s.last_ms = now;
                    s.state.store(s.repeat_ms > 0 ? vx::tr::REPEATING : vx::tr::DONE, std::memory_order_release);
                }
                break;
            case vx::tr::REPEATING:
                if (now >= s.last_ms + s.repeat_ms) {
                    s.last_ms = now;
                    run(s, now, false);
                    // A refused repeat is FAILED now; the page frees it.
                }
                break;
            default:
                break;
            }
        }
    }
};

channel_host g_host;

// ---------------------------------------------------------------- input

reshade::api::effect_runtime g_rt;
int g_open_vk = VK_F5;
uint32_t g_open_pad = 0; // no pad combo opens the menu unless vimenu.ini PadOpenButtons sets one

bool game_in_front() {
    DWORD pid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    return pid == GetCurrentProcessId();
}

// Keys are read by a thread of their own every 2 ms, not once a game frame: at 20-30 fps a tap shorter than a frame
// was missed, and a held arrow never repeated. The thread counts presses per key (held arrow / page keys repeat after
// 350 ms, then every 60 ms, by the clock); each tick takes one press per key, so presses made faster than the frame
// rate are not lost but come one a tick.
std::atomic<uint16_t> g_key_presses[256];
std::atomic<bool> g_key_down[256];

bool repeats(int vk) {
    switch (vk) {
    case VK_UP: case VK_DOWN: case VK_LEFT: case VK_RIGHT: case VK_PRIOR: case VK_NEXT: case VK_BACK:
    case VK_NUMPAD2: case VK_NUMPAD4: case VK_NUMPAD6: case VK_NUMPAD8: case VK_NUMPAD9: case VK_NUMPAD3:
        return true;
    default:
        return false;
    }
}

// The keys read through keys() / g_rt (the menu's keys, the open key, No Clip's, the jump key); the modules read the
// rest themselves (GetAsyncKeyState). Polling only these, not all 255, takes the thread from ~127,000 key reads a
// second to ~12,000. Made once, when the thread starts (after load_settings: the open key is known).
int g_watched[32];
int g_nwatched = 0;
void watch_keys() {
    const int vks[] = {VK_UP, VK_DOWN, VK_LEFT, VK_RIGHT, VK_PRIOR, VK_NEXT, VK_RETURN, VK_BACK, VK_NUMPAD0, VK_NUMPAD2,
                       VK_NUMPAD4, VK_NUMPAD5, VK_NUMPAD6, VK_NUMPAD8, VK_SPACE, VK_SHIFT, VK_CONTROL, 'W', 'A', 'S', 'D',
                       VK_HOME, VK_END, VK_INSERT, VK_F3, 'F', VK_NUMPAD9, VK_NUMPAD3, VK_NUMPAD7, VK_NUMPAD1, g_open_vk};
    g_nwatched = 0;
    for (int vk : vks) {
        if (vk <= 0 || vk >= 256) continue;
        bool seen = false;
        for (int i = 0; i < g_nwatched; ++i) seen |= g_watched[i] == vk;
        if (!seen && g_nwatched < static_cast<int>(std::size(g_watched))) g_watched[g_nwatched++] = vk;
    }
}

// The menu's keys as events, in the order they went down (and their repeats), from the key thread to the script thread
// (one writer, one reader). The per-key counts above gave each key one press a tick and read_key took only the first
// key of a fixed order, so a second key pressed in the same tick (down then select, a fast tap of each) was lost.
constexpr uint32_t kq_size = 64;
constexpr uint16_t kq_repeat = 0x100; // a held key's repeat, not a press
uint16_t g_kq[kq_size];
std::atomic<uint32_t> g_kq_head{0}, g_kq_tail{0};

bool menu_key(int vk) {
    switch (vk) {
    case VK_UP: case VK_DOWN: case VK_LEFT: case VK_RIGHT: case VK_RETURN: case VK_BACK:
    case VK_NUMPAD0: case VK_NUMPAD2: case VK_NUMPAD4: case VK_NUMPAD5: case VK_NUMPAD6: case VK_NUMPAD8:
    // Page up / down, first / last (numpad 9 / 3 / 7 / 1 too), pin (Insert), search (F3; Ctrl+F: key_thread).
    case VK_PRIOR: case VK_NEXT: case VK_HOME: case VK_END: case VK_INSERT: case VK_F3:
    case VK_NUMPAD9: case VK_NUMPAD3: case VK_NUMPAD7: case VK_NUMPAD1:
        return true;
    default:
        return false;
    }
}
void kq_push(uint16_t ev) {
    const uint32_t h = g_kq_head.load(std::memory_order_relaxed);
    if (h - g_kq_tail.load(std::memory_order_acquire) >= kq_size)
        return;
    g_kq[h % kq_size] = ev;
    g_kq_head.store(h + 1, std::memory_order_release);
}

DWORD WINAPI key_thread(void *) {
    bool down[256] = {};
    ULONGLONG next_repeat[256] = {};
    for (;;) {
        const bool front = game_in_front();
        const ULONGLONG now = GetTickCount64();
        for (int w = 0; w < g_nwatched; ++w) {
            const int vk = g_watched[w];
            const bool d = front && (GetAsyncKeyState(vk) & 0x8000) != 0;
            if (d && !down[vk]) {
                g_key_presses[vk].fetch_add(1, std::memory_order_relaxed);
                if (menu_key(vk))
                    kq_push(static_cast<uint16_t>(vk));
                else if (vk == 'F' && (GetAsyncKeyState(VK_CONTROL) & 0x8000))
                    kq_push(static_cast<uint16_t>(VK_F3)); // Ctrl+F: Search, as F3
                next_repeat[vk] = now + 350;
            } else if (d && repeats(vk) && now >= next_repeat[vk]) {
                // At most a few queued, so a long hold doesn't run on after the key is let go.
                if (g_key_presses[vk].load(std::memory_order_relaxed) < 2)
                    g_key_presses[vk].fetch_add(1, std::memory_order_relaxed);
                if (menu_key(vk))
                    kq_push(static_cast<uint16_t>(vk | kq_repeat));
                next_repeat[vk] = now + 60;
            }
            down[vk] = d;
            g_key_down[vk].store(d, std::memory_order_relaxed);
        }
        Sleep(2);
    }
}

// Every key's state now, and one press per key that went down (or repeated) since the last tick.
void poll_keys() {
    static bool started = false;
    if (!started) {
        started = true;
        watch_keys();
        if (HANDLE t = CreateThread(nullptr, 0, key_thread, nullptr, 0, nullptr))
            CloseHandle(t);
    }
    key_state &k = keys();
    for (int w = 0; w < g_nwatched; ++w) {
        const int vk = g_watched[w];
        uint16_t n = g_key_presses[vk].load(std::memory_order_relaxed);
        bool took = false;
        while (n > 0 && !(took = g_key_presses[vk].compare_exchange_weak(n, static_cast<uint16_t>(n - 1), std::memory_order_relaxed))) {
        }
        k.pressed[vk] = took;
        k.down[vk] = g_key_down[vk].load(std::memory_order_relaxed) || took;
    }
}

int parse_key(const char *s) {
    if (!s || !*s)
        return 0;
    if ((s[0] == 'F' || s[0] == 'f') && s[1] >= '1' && s[1] <= '9') {
        const int n = std::atoi(s + 1);
        return n >= 1 && n <= 24 ? VK_F1 + n - 1 : 0;
    }
    return static_cast<int>(std::strtol(s, nullptr, 0));
}

void load_settings() {
    char s[64] = {};
    size_t n = sizeof(s) - 1;
    if (reshade::get_config_value(nullptr, "VIMenu", "OpenKey", s, &n)) {
        const int vk = parse_key(s);
        if (vk > 0 && vk < 256)
            g_open_vk = vk;
    } else {
        reshade::set_config_value(nullptr, "VIMenu", "OpenKey", "F5");
    }
    n = sizeof(s) - 1;
    // The old keys (OpenPadButtons = RB + D-pad Right, Controller = 1) were written as defaults, so they are not read:
    // RB + D-pad Right switches characters in the game.
    if (reshade::get_config_value(nullptr, "VIMenu", "PadOpenButtons", s, &n))
        g_open_pad = static_cast<uint32_t>(std::strtoul(s, nullptr, 0));
    else
        reshade::set_config_value(nullptr, "VIMenu", "PadOpenButtons", "0");
    n = sizeof(s) - 1;
    if (reshade::get_config_value(nullptr, "VIMenu", "ControllerDrivesMenu", s, &n))
        vx::vmenu::g_pad_menu = std::strtol(s, nullptr, 0) != 0;
    else
        reshade::set_config_value(nullptr, "VIMenu", "ControllerDrivesMenu", vx::vmenu::g_pad_menu ? "1" : "0");
    vx::vmenu::g_save_pad_menu = [] {
        reshade::set_config_value(nullptr, "VIMenu", "ControllerDrivesMenu", vx::vmenu::g_pad_menu ? "1" : "0");
        log("vimenu: controller %s", vx::vmenu::g_pad_menu ? "drives the open menu (D-pad, A, B)" : "off for the menu (keyboard only)");
    };
}

// ---------------------------------------------------------------- drawing (larp's overlay)

constexpr int columns = 42;
constexpr int max_rows = 10;

// Characters, not bytes, of UTF-8 text.
size_t chars(const std::string &s) {
    size_t n = 0;
    for (unsigned char c : s)
        n += (c & 0xC0) != 0x80;
    return n;
}

// At most `n` characters, "..." at the end if cut.
std::string cut(const std::string &s, size_t n) {
    if (chars(s) <= n)
        return s;
    const size_t keep = n > 3 ? n - 3 : n;
    size_t at = 0, k = 0;
    while (at < s.size() && k < keep) {
        ++at;
        while (at < s.size() && (static_cast<unsigned char>(s[at]) & 0xC0) == 0x80)
            ++at;
        ++k;
    }
    return s.substr(0, at) + (n > 3 ? "..." : "");
}

void span(std::string &out, size_t column, const char *tone, std::string text) {
    for (char &c : text)
        if (c == '\n' || c == '\r' || c == '\t' || c == '\x1e' || c == '\x1f')
            c = ' ';
    out += '\x1f';
    out += std::to_string(column);
    out += '\x1e';
    out += tone;
    out += '\x1e';
    out += text;
}

// `text` broken into lines of at most `width` characters, at spaces where it can.
std::vector<std::string> wrap(const std::string &text, size_t width) {
    std::vector<std::string> lines;
    std::string line, word;
    auto flush_word = [&] {
        if (word.empty())
            return;
        if (!line.empty() && chars(line) + 1 + chars(word) > width) {
            lines.push_back(line);
            line.clear();
        }
        if (chars(word) > width)
            word = cut(word, width);
        line += (line.empty() ? "" : " ") + word;
        word.clear();
    };
    for (char c : text) {
        if (c == ' ' || c == '\n')
            flush_word();
        else
            word += c;
    }
    flush_word();
    if (!line.empty())
        lines.push_back(line);
    return lines;
}

// The title bar's counter: "row / rows", and on a page longer than the rows shown the page of rows it is on
// ("23 / 140 (3/14)"; PageUp / PageDown move a page).
std::string counter_text(const std::vector<vx::vmenu::item> &items, int page) {
    const int n = static_cast<int>(items.size());
    const int sel = n ? (std::min)(vx::vmenu::g.sel[page], n - 1) : 0;
    char c[48];
    if (n > max_rows)
        sprintf_s(c, "%d / %d (%d/%d)", sel + 1, n, sel / max_rows + 1, (n + max_rows - 1) / max_rows);
    else
        sprintf_s(c, "%d / %d", n ? sel + 1 : 0, n);
    return c;
}
// The selected row's description, after a short note from Search / Favourites for a moment (pinned, went there).
std::string desc_text(const std::vector<vx::vmenu::item> &items, int sel) {
    std::string d = sel >= 0 && sel < static_cast<int>(items.size()) ? items[static_cast<size_t>(sel)].desc : std::string();
    const std::string f = vx::vi::ux::flash_text();
    return f.empty() ? d : d.empty() ? f : f + ". " + d;
}

// The selected row's description in lines, kept while the text is the same (it was wrapped again every tick).
const std::vector<std::string> &wrapped(const std::string &text, size_t width) {
    static std::string last;
    static size_t last_width = 0;
    static std::vector<std::string> lines;
    if (width != last_width || text != last) {
        lines = wrap(text, width);
        last = text;
        last_width = width;
    }
    return lines;
}

// ---------------------------------------------------------------- drawing (vMenu's look, larp's overlay marks)

// ScriptHook VI's SDK table (larp-hle shvi/sdk.rs Api, ABI 1.8): only its native calls are used, for larp's
// UI_DRAW_RECT / UI_DRAW_TEXT. Those put rectangles and text on larp's overlay for the tick they are called in, so the
// menu can be drawn as vMenu draws it (banner, subtitle bar, white selected row, checkboxes, description box) instead
// of as a text panel. Without the table (an older larp) the text panel below is used.
struct sdk_api {
    uint32_t size;
    uint16_t abi_major, abi_minor;
    void *log, *game_name, *game_build, *is_blocked, *script_register, *module_unregister, *script_wait;
    void (*native_init)(uint64_t);
    void (*native_push64)(uint64_t);
    uint64_t *(*native_call)();
};
const sdk_api *g_sdk = nullptr;

// The SDK's name hash: "VI" tag | case-folded one-at-a-time.
constexpr uint64_t name_hash(const char *s) {
    uint32_t h = 0;
    for (; *s; ++s) {
        char c = *s;
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        h += static_cast<uint8_t>(c);
        h += h << 10;
        h ^= h >> 6;
    }
    h += h << 3;
    h ^= h >> 11;
    h += h << 15;
    return 0x5649ull << 48 | h;
}
constexpr uint64_t UI_DRAW_RECT = name_hash("UI_DRAW_RECT");
constexpr uint64_t UI_DRAW_TEXT = name_hash("UI_DRAW_TEXT");

uint64_t fbits(float f) {
    uint32_t u;
    std::memcpy(&u, &f, 4);
    return u;
}
constexpr uint32_t rgba(uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255) {
    return uint32_t(r) << 24 | uint32_t(g) << 16 | uint32_t(b) << 8 | a;
}

// In 1920x1080 pixels of the game's (16:9) picture.
void ui_rect(float x, float y, float w, float h, uint32_t c) {
    g_sdk->native_init(UI_DRAW_RECT);
    for (uint64_t v : {fbits(x / 1920.f), fbits(y / 1080.f), fbits(w / 1920.f), fbits(h / 1080.f), uint64_t(c)})
        g_sdk->native_push64(v);
    g_sdk->native_call();
}
// `px` high; face 0 regular, 1 bold, 2 narrow; align 0 left, 1 centre, 2 right (at x).
void ui_text(const std::string &t, float x, float y, float px, int face, uint32_t c, int align) {
    if (t.empty()) return;
    g_sdk->native_init(UI_DRAW_TEXT);
    for (uint64_t v : {reinterpret_cast<uint64_t>(t.c_str()), fbits(x / 1920.f), fbits(y / 1080.f), fbits(px / 1080.f / 0.06f),
                       uint64_t(face), uint64_t(c), uint64_t(align)})
        g_sdk->native_push64(v);
    g_sdk->native_call();
}

void draw_vmenu(const std::vector<vx::vmenu::item> &items, int page) {
    using namespace vx::vmenu;
    // vMenu / MenuAPI's measures at 1080p.
    const float W = 500, HEADER = 110, BAR = 38, ROW = 38, FS = 22, PAD = 10;
    const float x0 = g.right_side ? 1920 - W - 20 : 20, y0 = 20;
    // Banner: a blue gradient, the title in white.
    const int strips = 22;
    for (int i = 0; i < strips; ++i) {
        const float t = i / float(strips - 1);
        const auto mix = [t](int a, int b) { return static_cast<uint8_t>(a + (b - a) * t); };
        ui_rect(x0, y0 + HEADER * i / strips, W, HEADER / strips + 1, rgba(mix(37, 12), mix(117, 52), mix(222, 140), 250));
    }
    ui_text("VI Menu", x0 + W / 2, y0 + (HEADER - 58) / 2, 58, 1, rgba(255, 255, 255), 1);
    // Subtitle bar: the page in blue capitals, the counter on the right.
    float y = y0 + HEADER;
    ui_rect(x0, y, W, BAR, rgba(0, 0, 0, 255));
    std::string sub_title = title(page);
    for (auto &c : sub_title) c = static_cast<char>(toupper(static_cast<unsigned char>(c)));
    const std::string counter = counter_text(items, page);
    ui_text(cut(sub_title, 44 - (std::min<size_t>)(counter.size(), 20)), x0 + PAD, y + (BAR - FS) / 2, FS, 1, rgba(93, 182, 229), 0);
    ui_text(counter, x0 + W - PAD, y + (BAR - FS) / 2, FS, 0, rgba(255, 255, 255), 2);
    y += BAR;
    // Rows: at most 10, scrolled to keep the selection in view.
    const int rows = 10;
    int &top = g.top[page];
    const int sel = g.sel[page];
    if (sel < top) top = sel;
    if (sel >= top + rows) top = sel - rows + 1;
    if (top > 0 && top + rows > static_cast<int>(items.size())) top = (std::max)(0, static_cast<int>(items.size()) - rows);
    for (int i = top; i < static_cast<int>(items.size()) && i < top + rows; ++i) {
        const item &it = items[i];
        const bool on = i == sel;
        ui_rect(x0, y, W, ROW, on ? rgba(240, 240, 240, 250) : rgba(0, 0, 0, 170));
        const uint32_t fg = !it.enabled ? (on ? rgba(110, 110, 110) : rgba(130, 130, 130)) : on ? rgba(0, 0, 0) : rgba(255, 255, 255);
        const float ty = y + (ROW - FS) / 2;
        float right_room = 0;
        const float rx = x0 + W - PAD;
        switch (it.k) {
        case kind::sub:
            ui_text("\xE2\x86\x92\xE2\x86\x92\xE2\x86\x92", rx, ty, FS, 1, fg, 2); // →→→
            right_room = 50;
            break;
        case kind::check: {
            // vMenu's tick box: an outlined square, filled with a tick when on.
            const float b = 22, bx = rx - b, by = y + (ROW - b) / 2;
            const uint32_t edge = on ? rgba(0, 0, 0) : rgba(255, 255, 255);
            ui_rect(bx, by, b, 2, edge); ui_rect(bx, by + b - 2, b, 2, edge);
            ui_rect(bx, by, 2, b, edge); ui_rect(bx + b - 2, by, 2, b, edge);
            if (it.flag && *it.flag) {
                ui_rect(bx + 5, by + 5, b - 10, b - 10, on ? rgba(0, 0, 0) : rgba(255, 255, 255));
            }
            right_room = b + 8;
            break;
        }
        case kind::list:
        case kind::fslider:
        case kind::islider: {
            std::string v;
            if (it.k == kind::list) {
                if (it.index && !it.options.empty()) v = it.options[static_cast<size_t>(*it.index) % it.options.size()];
            } else {
                char b[32];
                if (it.k == kind::fslider) sprintf_s(b, "%.1f", it.value ? *it.value : 0.0f);
                else sprintf_s(b, "%d", it.index ? *it.index : 0);
                v = b;
            }
            v = cut(v, 22);
            // Arrows only on the selected row, as vMenu does.
            const std::string shown = on ? "\xE2\x86\x90 " + v + " \xE2\x86\x92" : v; // ← v →
            ui_text(shown, rx, ty, FS, 0, fg, 2);
            right_room = 12.f * static_cast<float>(chars(shown)) + 10;
            break;
        }
        case kind::button:
            if (!it.right.empty()) {
                const std::string r = cut(it.right, 22);
                ui_text(r, rx, ty, FS, 0, on ? fg : rgba(200, 200, 200), 2);
                right_room = 12.f * static_cast<float>(chars(r)) + 10;
            }
            break;
        }
        const size_t room = static_cast<size_t>((std::max)(8.f, (W - 2 * PAD - right_room) / 11.f));
        ui_text(cut(it.label, room), x0 + PAD, ty, FS, 0, fg, 0);
        y += ROW;
    }
    // More above / below: vMenu's small arrows bar.
    if (items.size() > static_cast<size_t>(rows)) {
        ui_rect(x0, y, W, 26, rgba(0, 0, 0, 200));
        ui_text(std::string(top > 0 ? "\xE2\x96\xB2" : "") + (top + rows < static_cast<int>(items.size()) ? " \xE2\x96\xBC" : ""),
                x0 + W / 2, y + 4, 18, 0, rgba(255, 255, 255), 1);
        y += 26;
    }
    // Description: a thin black line, then the text on a dark box.
    if (const std::string d = desc_text(items, sel); !d.empty()) {
        y += 4;
        const auto &lines = wrapped(d, 46);
        const int n = (std::min)(static_cast<int>(lines.size()), 5);
        ui_rect(x0, y, W, 3, rgba(0, 0, 0, 255));
        ui_rect(x0, y + 3, W, 12 + n * 27.f, rgba(0, 0, 0, 170));
        for (int i = 0; i < n; ++i)
            ui_text(lines[i], x0 + PAD, y + 9 + i * 27.f, 20, 0, rgba(255, 255, 255), 0);
    }
}

std::string g_last_menu;

void draw_panel(const std::vector<vx::vmenu::item> &items, int page);

void draw(const std::vector<vx::vmenu::item> &items, int page) {
    if (g_sdk) {
        // Drawn again every tick (the overlay's marks last one tick); the text panel is put away.
        if (g_larp && !g_last_menu.empty()) {
            g_larp->menu_hide();
            g_last_menu.clear();
        }
        draw_vmenu(items, page);
        return;
    }
    draw_panel(items, page);
}

void draw_panel(const std::vector<vx::vmenu::item> &items, int page) {
    using namespace vx::vmenu;
    std::string out = "H";
    span(out, (columns - 14) / 2, "#ffffff", "VI Menu");
    // Subtitle bar: the page and the counter.
    std::string sub_title = title(page);
    for (auto &c : sub_title)
        c = static_cast<char>(toupper(static_cast<unsigned char>(c)));
    const std::string counter = counter_text(items, page);
    out += "\nT";
    span(out, 0, "#5db6e5", cut(sub_title, columns - counter.size() - 2));
    span(out, columns - counter.size(), "t", counter);
    // Rows (at most max_rows, scrolled to keep the selection in view).
    int &top = g.top[page];
    const int sel = g.sel[page];
    if (sel < top)
        top = sel;
    if (sel >= top + max_rows)
        top = sel - max_rows + 1;
    if (top > 0 && top + max_rows > static_cast<int>(items.size()))
        top = (std::max)(0, static_cast<int>(items.size()) - max_rows);
    for (int i = top; i < static_cast<int>(items.size()) && i < top + max_rows; ++i) {
        const item &it = items[i];
        const bool on = i == sel;
        std::string r = it.right;
        const char *rtone = "v";
        switch (it.k) {
        case kind::sub: r = ">"; break;
        case kind::list:
            if (it.index && !it.options.empty())
                r = "< " + it.options[static_cast<size_t>(*it.index) % it.options.size()] + " >";
            break;
        case kind::fslider: { char b[32]; sprintf_s(b, "< %.1f >", it.value ? *it.value : 0.0f); r = b; break; }
        case kind::islider: { char b[32]; sprintf_s(b, "< %d >", it.index ? *it.index : 0); r = b; break; }
        case kind::check:
            r = it.flag && *it.flag ? "[x]" : "[ ]";
            if (it.flag && *it.flag) rtone = "n";
            break;
        case kind::button: break;
        }
        const char *tone = !it.enabled ? "d" : on ? "h" : "t";
        if (!it.enabled) rtone = "d";
        r = cut(r, columns / 2);
        const size_t room = columns - (r.empty() ? 0 : chars(r) + 1);
        out += on ? "\nS" : "\nP";
        span(out, 0, tone, cut(it.label, room));
        if (!r.empty())
            span(out, columns - chars(r), rtone, r);
    }
    if (items.size() > static_cast<size_t>(max_rows)) {
        out += "\nP";
        span(out, 0, "d", std::string(top > 0 ? "^ " : "  ") + (top + max_rows < static_cast<int>(items.size()) ? "v more" : ""));
    }
    // Description.
    if (const std::string d = desc_text(items, sel); !d.empty()) {
        out += "\nR";
        int n = 0;
        for (const auto &line : wrapped(d, columns)) {
            if (++n > 5) break;
            out += "\nP";
            span(out, 0, "t", line);
        }
    }
    if (g_larp && out != g_last_menu) {
        g_larp->menu_show(out.c_str(), columns, g.right_side ? 1 : 0);
        g_last_menu = out;
    }
}

void hide_menu() {
    if (g_larp && !g_last_menu.empty()) {
        g_larp->menu_hide();
        g_last_menu.clear();
    }
}

// The HUD's text (vi_world.hpp's, and the coordinates), four times a second: gathered only on those ticks (hud_due,
// set in tick()), not formatted every tick and thrown away.
uint64_t g_hud_next = 0;
void hud_flush(uint64_t now) {
    if (!hud_due())
        return;
    g_hud_next = now + 250;
    auto &h = hud();
    using vx::trainer::g_m;
    using vx::trainer::g_me;
    if (g_m.show_coords && g_me.have) {
        char t[160];
        sprintf_s(t, "X %.1f  Y %.1f  Z %.1f  |  heading %.0f  |  %.0f km/h", g_me.pos.x, g_me.pos.y, g_me.pos.z, g_me.heading,
                  g_me.speed * 3.6f);
        h.push_back({0.0f, -1.0f, t});
    }
    static bool shown = false;
    if (h.empty()) {
        if (shown && g_larp)
            g_larp->hud_hide();
        shown = false;
        return;
    }
    if (!g_larp)
        return;
    std::stable_sort(h.begin(), h.end(), [](const hud_text &a, const hud_text &b) { return a.y < b.y; });
    std::string out;
    size_t width = 8;
    for (const auto &t : h) {
        const std::string line = cut(t.text, 100);
        width = (std::max)(width, chars(line));
        out += out.empty() ? "P" : "\nP";
        span(out, 0, "t", line);
    }
    g_larp->hud_show(out.c_str(), static_cast<uint32_t>(width));
    shown = true;
}

// ---------------------------------------------------------------- the menu, once a tick

// A row acted on, in the log (before its action runs: its calls follow it).
void pressed(const vx::vmenu::item &it, const char *how) {
    log("vimenu: %s on \"%s\"", how, it.label.c_str());
}

bool g_swallow = false;
uint32_t g_last_combo = 0;
// Opened with the keyboard (OpenKey) on a larp with hold_keys: the keyboard drives the menu and only the keyboard is
// kept from the game, so a controller keeps walking the player around; the pad's buttons do not move the menu then.
// Opened with the pad's buttons (OpenPadButtons): the pad drives it and the game gets no input, as before.
bool g_kb_menu = false;

// The open page's rows, kept between ticks: build() makes every row's label, description and action each time, hundreds
// of rows on the long lists (spawners, props, people), and it ran every tick the menu was open (twice on a page change).
// Built again: on another page; on left, right or select (the action runs on rows as they are now); every tick for 3
// ticks after an action (what it changed shows at once); every tick on a page that reads the keyboard while it is built
// (typing: vmenu::g_build_live); otherwise every 4th tick (status rows and values stay current). Up and down do not
// rebuild: scrolling a long list costs nothing.
constexpr int items_every = 4;
std::vector<vx::vmenu::item> g_items;
int g_items_page = -1;
int g_items_age = 0;
int g_items_fresh = 0;
bool g_items_live = false;

void build_items(int page) {
    vx::vmenu::g_build_live = false;
    g_items = vx::vmenu::build(page);
    g_items_live = vx::vmenu::g_build_live;
    g_items_page = page;
    g_items_age = 0;
}

// The menu's keys this tick, in order: the keyboard's from the key thread's queue, then the pad's buttons that went down
// since the last tick (and a held d-pad direction's repeats, as vmenu::read_key times them). Kept until handled: up and
// down are all handled in the tick they come in; an action or back ends the tick's keys, the rest wait for the next.
// Repeats are dropped while two keys already wait, so a long hold does not run on after it is let go.
std::deque<vx::vmenu::key> g_menu_keys;

vx::vmenu::key key_of(int vk) {
    using namespace vx::vmenu;
    switch (vk) {
    case VK_UP: case VK_NUMPAD8: return K_UP;
    case VK_DOWN: case VK_NUMPAD2: return K_DOWN;
    case VK_LEFT: case VK_NUMPAD4: return K_LEFT;
    case VK_RIGHT: case VK_NUMPAD6: return K_RIGHT;
    case VK_RETURN: case VK_NUMPAD5: return K_SELECT;
    case VK_BACK: case VK_NUMPAD0: return K_BACK;
    case VK_PRIOR: case VK_NUMPAD9: return K_PGUP;
    case VK_NEXT: case VK_NUMPAD3: return K_PGDN;
    case VK_HOME: case VK_NUMPAD7: return K_HOME;
    case VK_END: case VK_NUMPAD1: return K_END;
    case VK_INSERT: return K_PIN;
    case VK_F3: return K_SEARCH;
    default: return K_NONE;
    }
}
void menu_key_in(vx::vmenu::key k, bool repeat) {
    if (k == vx::vmenu::K_NONE || (repeat && g_menu_keys.size() >= 2) || g_menu_keys.size() >= 16)
        return;
    g_menu_keys.push_back(k);
}
// Takes the keyboard's events; `keep` false: thrown away (the menu is closed: keys played the game).
void drain_key_queue(bool keep) {
    const uint32_t h = g_kq_head.load(std::memory_order_acquire);
    for (uint32_t t = g_kq_tail.load(std::memory_order_relaxed); t != h; ++t) {
        const uint16_t ev = g_kq[t % kq_size];
        if (keep)
            menu_key_in(key_of(ev & 0xFF), (ev & kq_repeat) != 0);
    }
    g_kq_tail.store(h, std::memory_order_release);
}
// `pad`: the buttons that drive the menu (0 when the controller does not).
void queue_menu_keys(uint32_t pad) {
    using namespace vx::vmenu;
    drain_key_queue(true);
    const uint32_t down_now = pad & ~g.last_pad;
    g.last_pad = pad;
    const struct { uint32_t bit; key k; } buttons[] = {{vx::pad_up, K_UP}, {vx::pad_down, K_DOWN}, {vx::pad_left, K_LEFT},
                                                       {vx::pad_right, K_RIGHT}, {vx::pad_a, K_SELECT}, {vx::pad_b, K_BACK},
                                                       {vx::pad_lb, K_PGUP}, {vx::pad_rb, K_PGDN}, {vx::pad_x, K_SEARCH},
                                                       {vx::pad_y, K_PIN}};
    for (const auto &b : buttons)
        if (down_now & b.bit)
            menu_key_in(b.k, false);
    // A held d-pad direction repeats after 250 ms, every 70 ms, every 35 ms once held over a second.
    static uint32_t held_bit = 0;
    static DWORD held_since = 0, last_repeat = 0;
    const DWORD now = GetTickCount();
    bool any = false;
    for (int i = 0; i < 4 && !any; ++i) {
        if (!(pad & buttons[i].bit))
            continue;
        any = true;
        if (held_bit != buttons[i].bit) {
            held_bit = buttons[i].bit;
            held_since = last_repeat = now;
        } else if (now - held_since > 250 && now - last_repeat >= (now - held_since > 1250 ? 35u : 70u)) {
            last_repeat = now;
            menu_key_in(buttons[i].k, true);
        }
    }
    if (!any)
        held_bit = 0;
}

// Left, right or select on the row under the cursor: the page is built again first and the action runs on the fresh
// row, the one drawn there (found by its label: rows may have come or gone since it was drawn, a status line, scan
// results). The same index when its label is still there, else the nearest row with that label, else the same index if
// the page kept its length (the row only changed its label); otherwise nothing runs and the fresh rows are drawn.
void act_on_row(int page, vx::vmenu::key k) {
    using namespace vx::vmenu;
    int &sel = g.sel[page];
    const bool had = sel >= 0 && sel < static_cast<int>(g_items.size());
    if (!had)
        return; // no row under the cursor
    const std::string drawn = g_items[static_cast<size_t>(sel)].label;
    const size_t drawn_rows = g_items.size();
    build_items(page);
    const int n = static_cast<int>(g_items.size());
    int at = -1;
    if (had && sel < n && g_items[static_cast<size_t>(sel)].label == drawn) {
        at = sel;
    } else if (had) {
        for (int d = 1; d <= sel + n && at < 0; ++d) {
            if (sel - d >= 0 && sel - d < n && g_items[static_cast<size_t>(sel - d)].label == drawn) at = sel - d;
            else if (sel + d < n && g_items[static_cast<size_t>(sel + d)].label == drawn) at = sel + d;
        }
        if (at < 0 && g_items.size() == drawn_rows && sel < n)
            at = sel;
    }
    if (at < 0) {
        log("vimenu: the row under the cursor (\"%s\") changed before the press: nothing done", drawn.c_str());
        if (sel >= n) sel = n > 0 ? n - 1 : 0;
        return;
    }
    sel = at;
    item &it = g_items[static_cast<size_t>(at)];
    if (!it.enabled)
        return;
    const int dir = k == K_LEFT ? -1 : k == K_RIGHT ? +1 : 0;
    pressed(it, dir < 0 ? "left" : dir > 0 ? "right" : "select");
    change(it, dir);
}

// The add-on's vmenu::frame, with larp in place of ReShade.
void menu_frame() {
    using namespace vx::vmenu;
    using vx::trainer::g_ch;
    const uint32_t pad = g_larp ? g_larp->pad_buttons() : 0;
    const bool combo = vx::vmenu::g_pad_menu && g_open_pad != 0 && (pad & g_open_pad) == g_open_pad;
    const bool combo_pressed = combo && !g_last_combo;
    g_last_combo = combo;
    if (g_rt.is_key_pressed(static_cast<uint32_t>(g_open_vk)) || combo_pressed) {
        g.open = !g.open;
        if (g.open)
            // Controller on: whichever opened it, both drive it. Off: the keyboard alone, the controller keeps playing.
            g_kb_menu = !vx::vmenu::g_pad_menu && larp_has_hold_keys(g_larp);
        log("vimenu: menu %s%s", g.open ? "opened" : "closed", g.open && g_kb_menu ? " (keyboard; the controller keeps playing)" : "");
        g.last_pad = pad;
        if (!g.open)
            g_swallow = true;
    }
    // An animal you became from the menu attacks with B (the game gives it none), the menu closed.
    {
        static uint32_t last_pad = 0;
        if (!g.open && g_m.experimental && (pad & vx::pad_b) && !(last_pad & vx::pad_b) && vx::vi::self::g_animal_model)
            vx::vi::self::g_bite.go();
        // Super jump: the jump button itself (the game never reports the jump; see vi_self.hpp jump_tick): pad X (A
        // sprints) also while a keyboard menu is open, since the controller still plays then; Space with the menu closed.
        vx::vi::self::g_game_input_under_menu = g.open && g_kb_menu;
        const bool x_pressed = (pad & vx::pad_x) && !(last_pad & vx::pad_x);
        if (!g_noclip.on && ((x_pressed && (!g.open || g_kb_menu)) || (!g.open && g_rt.is_key_pressed(VK_SPACE))))
            vx::vi::self::jump_pressed();
        last_pad = pad;
    }
    // Noclip flies while the menu is closed (its keys are the menu's otherwise). With larp's sticks (version 4) the pad
    // flies it too, the left stick, the triggers and A kept from the title meanwhile (the right stick still turns the
    // camera).
    if (!g.open) {
        vx::trainer::noclip_pad np;
        if (g_noclip.on && larp_has_pad_axes(g_larp)) {
            float ax[6] = {};
            g_larp->pad_axes(ax);
            np = {ax[0], ax[1], ax[2], ax[3], (pad & vx::pad_a) != 0};
        }
        g_noclip.tick([](int vk) { return g_rt.is_key_down(static_cast<uint32_t>(vk)); }, np);
    }
    if (larp_has_pad_axes(g_larp)) {
        static bool holding = false;
        const bool hold = g_noclip.on && !g.open;
        if (hold)
            g_larp->pad_hold(vx::pad_a, larp_hold_left_trigger | larp_hold_right_trigger | larp_hold_left_stick);
        else if (holding)
            g_larp->pad_hold(0, 0);
        holding = hold;
    }
    if (g.open) {
        const int page = g.stack.back();
        queue_menu_keys(g_kb_menu || !vx::vmenu::g_pad_menu ? 0u : pad);
        if (page != g_items_page || g_items_live || g_items_fresh > 0 || ++g_items_age >= items_every)
            build_items(page);
        if (g_items_fresh > 0)
            --g_items_fresh;
        std::vector<item> &items = g_items;
        int &sel = g.sel[page];
        if (sel >= static_cast<int>(items.size()))
            sel = items.empty() ? 0 : static_cast<int>(items.size()) - 1;
        // Up and down move over the rows drawn, every one that came in; left, right and select (on a fresh build,
        // act_on_row) or back end this tick's keys.
        bool acts = false;
        while (!g_menu_keys.empty()) {
            const key k = g_menu_keys.front();
            g_menu_keys.pop_front();
            const int n = static_cast<int>(items.size());
            if (k == K_UP) { if (n) sel = (sel - 1 + n) % n; continue; }
            if (k == K_DOWN) { if (n) sel = (sel + 1) % n; continue; }
            // A page of rows at a time (numbered in the title bar), or the first / last row.
            if (k == K_PGUP || k == K_PGDN || k == K_HOME || k == K_END) {
                if (!n) continue;
                const int at = (std::min)(sel, n - 1) / max_rows;
                sel = k == K_HOME ? 0 : k == K_END ? n - 1 : k == K_PGUP ? (std::max)(0, (at - 1) * max_rows) : (std::min)(n - 1, (at + 1) * max_rows);
                g.top[page] = (sel / max_rows) * max_rows;
                continue;
            }
            if (k == K_PIN) {
                vx::vi::ux::pin(page, items, sel);
                g_items_fresh = 3;
                continue;
            }
            if (k == K_SEARCH) {
                vx::vi::ux::search_key(page, sel);
                acts = true;
                break;
            }
            if (k == K_BACK) {
                if (g.stack.size() > 1) g.stack.pop_back(); else { g.open = false; log("vimenu: menu closed"); }
                break;
            }
            act_on_row(page, k);
            acts = true;
            break;
        }
        // What an action changed (labels, rows, results) shows over the next ticks.
        if (acts)
            g_items_fresh = 3;
        if (g.open) {
            const int now_page = g.stack.back();
            if (now_page != page)
                build_items(now_page);
            draw(g_items, now_page);
        } else {
            g_swallow = true;
        }
    }
    if (!g.open && g_items_page != -1) {
        g_items.clear();
        g_items_page = -1;
    }
    // Closed: the keys played the game; none is kept for the menu.
    if (!g.open) {
        drain_key_queue(false);
        g_menu_keys.clear();
    }
    // The controller switch (main menu, Misc Settings) takes effect at once, also while the menu is open.
    if (g.open)
        g_kb_menu = !vx::vmenu::g_pad_menu && larp_has_hold_keys(g_larp);
    if (!g.open)
        hide_menu();
    g_ch.set_menu_open(g.open);
    // After closing, the title still gets nothing until the keys and buttons that drove the menu are let go.
    if (g_swallow) {
        const key_state &k = keys();
        const uint32_t buttons = vx::pad_up | vx::pad_down | vx::pad_left | vx::pad_right | vx::pad_a | vx::pad_b | vx::pad_x |
                                 vx::pad_y | vx::pad_lb | vx::pad_rb | g_open_pad;
        bool held = (!g_kb_menu && (pad & buttons) != 0) || k.down[g_open_vk];
        for (int vk : {VK_UP, VK_DOWN, VK_LEFT, VK_RIGHT, VK_RETURN, VK_BACK, VK_NUMPAD0, VK_NUMPAD2, VK_NUMPAD4, VK_NUMPAD5,
                       VK_NUMPAD6, VK_NUMPAD8, VK_PRIOR, VK_NEXT, VK_HOME, VK_END, VK_INSERT, VK_F3, VK_NUMPAD9, VK_NUMPAD3,
                       VK_NUMPAD7, VK_NUMPAD1})
            held |= k.down[vk];
        g_swallow = held;
    }
    if (g_larp) {
        const bool holding = g.open || g_swallow;
        // A keyboard menu keeps only the keyboard from the game; a pad menu keeps everything.
        g_larp->hold_input(holding && !g_kb_menu ? 1 : 0);
        if (larp_has_hold_keys(g_larp))
            g_larp->hold_keys(holding && g_kb_menu ? 1 : 0);
    }
    // The cheat codes' buttons (trainer_menu.hpp cheat_player) go to larp's pads; said again each frame.
    if (larp_has_pad_press(g_larp) && g_ch.b && g_ch.b->size >= sizeof(vx::tr::block))
        g_larp->pad_press(g_ch.b->pad_press.load(std::memory_order_relaxed));
}

// ---------------------------------------------------------------- the script

void tick(uint64_t now) {
    ++frame_count();
    hud_due() = now >= g_hud_next;
    if (hud_due())
        hud().clear();
    poll_keys();
    // The add-on's per-frame work (vx_overlay.cpp on_overlay), then the menu.
    vx::trainer::frame();
    if (vx::trainer::g_ch.get())
        for (auto &t : vx::vmenu::ext_ticks())
            t();
    menu_frame();
    hud_flush(now);
    // What was posted, run now on this thread.
    g_host.tick(now);
}

void script_main() {
    log("vimenu: script running on the game's script thread (larp menu functions: %s; the game's spawn wrappers: %s)",
        g_larp ? "yes" : "NO - nothing can be drawn",
        larp_has_script_call(g_larp) ? "yes" : "no - spawning is refused");
    load_settings();
    // Every result the pages show on their Status row goes to the log too.
    vx::vi::self::g_note_log = [](const char *s) { log("vimenu: status: %s", s); };
    // Read-backs after God Mode, Freeze Player, Commit Suicide and super jump ("vimenu: check ...").
    vx::vi::self::g_diag_log = [](const char *s) { log("%s", s); };
    vx::vi::vehicle::g_log = [](const char *s) { log("%s", s); };
    vx::vi::world::g_log = [](const char *s) { log("%s", s); };
    g_host.create();
    vx::trainer::load_models(&g_rt);
    log("vimenu: open key %d (virtual key), pad buttons 0x%X; settings in %s", g_open_vk, g_open_pad, ini_path().c_str());
    log("vimenu: drawn %s", g_sdk ? "in vMenu's look (larp's overlay marks)" : "as a text panel (no SDK drawing in this larp)");
    bool told_channel = false, told_player = false, told_error = false;
    for (;;) {
        try {
            tick(GetTickCount64());
        } catch (const std::exception &e) {
            if (!told_error) log("vimenu: error in a tick: %s", e.what());
            told_error = true;
        } catch (...) {
            if (!told_error) log("vimenu: error in a tick");
            told_error = true;
        }
        if (!told_channel && vx::trainer::g_ch.b) {
            log("vimenu: request channel up (%zu pages from the modules)", vx::vmenu::ext_pages().size());
            told_channel = true;
        }
        if (!told_player && vx::trainer::g_me.have) {
            log("vimenu: player found; F5 opens the menu");
            told_player = true;
        }
        g_shvi.scriptWait(0);
    }
}

void script_entry() { script_main(); }

} // namespace vx_asi

// ScriptHook VI's SDK table, given right after this plugin loads (larp-hle shvi/sdk.rs): kept for its drawing natives.
// 0 = loaded; the menu's scripts stay registered through ScriptHookVI.dll as before.
extern "C" __declspec(dllexport) int shvi_plugin_load(const vx_asi::sdk_api *api) {
    if (api && api->abi_major == 1 && api->size >= sizeof(vx_asi::sdk_api) && api->native_init && api->native_push64 &&
        api->native_call)
        vx_asi::g_sdk = api;
    return 0;
}

// larp's additions (larp-hle shvi.rs LarpApi), given right after this plugin loads.
extern "C" __declspec(dllexport) int larp_set_host(const vx_asi::larp_api *api) {
    // Version 1 (the menu and HUD functions) is enough; version 2's script_call is used when there.
    if (!api || api->version < 1 || api->size < offsetof(vx_asi::larp_api, script_call))
        return 0;
    vx_asi::g_larp = api;
    // Version 3: larp presses pad buttons for the menu (the cheat codes).
    vx::trainer::g_can_press_pad = vx_asi::larp_has_pad_press(api);
    return 1;
}

BOOL APIENTRY DllMain(HMODULE module, DWORD why, LPVOID) {
    if (why != DLL_PROCESS_ATTACH)
        return TRUE;
    DisableThreadLibraryCalls(module);
    char path[MAX_PATH] = {};
    GetModuleFileNameA(module, path, MAX_PATH);
    std::string dir = path;
    const size_t cut = dir.find_last_of("\\/");
    dir = cut == std::string::npos ? std::string() : dir.substr(0, cut + 1);
    vx_asi::ini_path() = dir + "vimenu.ini";
    if (!vx_asi::g_shvi.load()) {
        OutputDebugStringA("vimenu: ScriptHookVI.dll not loaded: nothing to do\n");
        return TRUE;
    }
    vx_asi::g_shvi.scriptRegister(reinterpret_cast<uintptr_t>(module), vx_asi::script_entry);
    vx_asi::log("vimenu: loaded from %s", path);
    return TRUE;
}
