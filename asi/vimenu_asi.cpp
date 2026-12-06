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
// vimenu.ini [VIMenu]: OpenKey = F5 (F1-F12, or a virtual-key number), OpenPadButtons = RB+RIGHT (GameInput bits as a
// number, 0 for none).
#define VX_ASI 1
#include <windows.h>
#include "imgui.h"
#include "reshade.hpp"
#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include "../feed.h"
#include "../trainer_menu.hpp"
#include "../police.hpp"
#include "../vmenu.hpp"
#include "../vi_modules.hpp"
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

    static const char *name_of(uint64_t hash) {
        for (const auto &n : vx::nat::all)
            if (n.hash == hash)
                return n.name;
        return nullptr;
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
    void note(const vx::tr::slot &s, const uint64_t *args, uint32_t argc, const char *text, uint64_t now) {
        const char *name = name_of(s.hash);
        if (polled(name))
            return;
        uint64_t d = 1469598103934665603ull;
        auto mix = [&d](uint64_t v) { d = (d ^ v) * 1099511628211ull; };
        for (uint32_t i = 0; i < argc; ++i)
            mix(args[i]);
        for (const char *t = text; *t; ++t)
            mix(static_cast<unsigned char>(*t));
        // Moves (No Clip's, one a tick while flying) at most once a second.
        const bool move = name && std::strcmp(name, "SET_ENTITY_COORDS") == 0;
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
};
constexpr uint64_t look_task_type = 0xF80;
bool is_look_route(const wrapper_route &r) { return r.offset == 0xFFFFFF05u || r.offset == 0xFFFFFF06u; }
// Becoming any person: chiev-vi's player switch (their core's sentinel 0xFFFFFF04: the engine's own switch on a
// person's ped), which larp runs as script_call(native, 0xFFFFFF04, the person's 2 cells) -> 1 switched, 2 already
// the player, 0 refused. CHANGE_PLAYER_PED switches only between Jason and Lucia. The pages post this made-up hash
// (no game native has it) with the person's 2 cells.
constexpr uint64_t become_hash = 0x4C41525042454321ull;
constexpr uint32_t become_offset = 0xFFFFFF04u;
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
    } else if (r.offset == 0xFFFFFF05u) {
        out[0] = cell(0);         // the appearance request; token 0; the task type (the native's 3rd cell)
        out[2] = look_task_type;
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
        g_shvi.nativeInit(s.hash);
        for (uint32_t i = 0; i < argc; ++i)
            g_shvi.nativePush64(args[i]);
        const uint64_t *r = g_shvi.nativeCall();
        for (int i = 0; i < vx::tr::rets; ++i)
            s.ret[i] = r ? r[i] : 0;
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
uint32_t g_open_pad = vx::pad_rb | vx::pad_right;

bool game_in_front() {
    DWORD pid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    return pid == GetCurrentProcessId();
}

// Every key's state now, and which went down since the last tick.
void poll_keys() {
    key_state &k = keys();
    const bool front = game_in_front();
    for (int vk = 1; vk < 256; ++vk) {
        const bool d = front && (GetAsyncKeyState(vk) & 0x8000) != 0;
        k.pressed[vk] = d && !k.down[vk];
        k.down[vk] = d;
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
    if (reshade::get_config_value(nullptr, "VIMenu", "OpenPadButtons", s, &n)) {
        g_open_pad = static_cast<uint32_t>(std::strtoul(s, nullptr, 0));
    } else {
        char v[32];
        sprintf_s(v, "0x%X", g_open_pad);
        reshade::set_config_value(nullptr, "VIMenu", "OpenPadButtons", static_cast<const char *>(v));
    }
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

std::string g_last_menu;

void draw(const std::vector<vx::vmenu::item> &items, int page) {
    using namespace vx::vmenu;
    std::string out = "H";
    span(out, (columns - 14) / 2, "#ffffff", "VI Menu");
    // Subtitle bar: the page and the counter.
    std::string sub_title = title(page);
    for (auto &c : sub_title)
        c = static_cast<char>(toupper(static_cast<unsigned char>(c)));
    char counter[32];
    sprintf_s(counter, "%d / %zu", items.empty() ? 0 : g.sel[page] + 1, items.size());
    out += "\nT";
    span(out, 0, "#5db6e5", cut(sub_title, columns - std::strlen(counter) - 2));
    span(out, columns - std::strlen(counter), "t", counter);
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
    if (sel < static_cast<int>(items.size()) && !items[sel].desc.empty()) {
        out += "\nR";
        int n = 0;
        for (const auto &line : wrap(items[sel].desc, columns)) {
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

// The HUD's text (vi_world.hpp's, and the coordinates), at most four times a second.
void hud_flush(uint64_t now) {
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
    static uint64_t next = 0;
    if (h.empty()) {
        if (shown && g_larp)
            g_larp->hud_hide();
        shown = false;
        return;
    }
    if (now < next || !g_larp)
        return;
    next = now + 250;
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

// The add-on's vmenu::frame, with larp in place of ReShade.
void menu_frame() {
    using namespace vx::vmenu;
    using vx::trainer::g_ch;
    const uint32_t pad = g_larp ? g_larp->pad_buttons() : 0;
    const bool combo = g_open_pad != 0 && (pad & g_open_pad) == g_open_pad;
    const bool combo_pressed = combo && !g_last_combo;
    g_last_combo = combo;
    if (g_rt.is_key_pressed(static_cast<uint32_t>(g_open_vk)) || combo_pressed) {
        g.open = !g.open;
        log("vimenu: menu %s", g.open ? "opened" : "closed");
        g.last_pad = pad;
        if (!g.open)
            g_swallow = true;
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
        std::vector<item> items = build(page);
        int &sel = g.sel[page];
        if (sel >= static_cast<int>(items.size()))
            sel = items.empty() ? 0 : static_cast<int>(items.size()) - 1;
        switch (read_key(&g_rt, pad)) {
        case K_UP: if (!items.empty()) sel = (sel - 1 + static_cast<int>(items.size())) % static_cast<int>(items.size()); break;
        case K_DOWN: if (!items.empty()) sel = (sel + 1) % static_cast<int>(items.size()); break;
        case K_LEFT: if (!items.empty() && items[sel].enabled) { pressed(items[sel], "left"); change(items[sel], -1); } break;
        case K_RIGHT: if (!items.empty() && items[sel].enabled) { pressed(items[sel], "right"); change(items[sel], +1); } break;
        case K_SELECT: if (!items.empty() && items[sel].enabled) { pressed(items[sel], "select"); change(items[sel], 0); } break;
        case K_BACK:
            if (g.stack.size() > 1) g.stack.pop_back(); else { g.open = false; log("vimenu: menu closed"); }
            break;
        case K_NONE: break;
        }
        if (g.open) {
            const int now_page = g.stack.back();
            draw(now_page == page ? items : build(now_page), now_page);
        } else {
            g_swallow = true;
        }
    }
    if (!g.open)
        hide_menu();
    g_ch.set_menu_open(g.open);
    // After closing, the title still gets nothing until the keys and buttons that drove the menu are let go.
    if (g_swallow) {
        const key_state &k = keys();
        const uint32_t buttons = vx::pad_up | vx::pad_down | vx::pad_left | vx::pad_right | vx::pad_a | vx::pad_b | g_open_pad;
        bool held = (pad & buttons) != 0 || k.down[g_open_vk];
        for (int vk : {VK_UP, VK_DOWN, VK_LEFT, VK_RIGHT, VK_RETURN, VK_BACK, VK_NUMPAD0, VK_NUMPAD2, VK_NUMPAD4, VK_NUMPAD5,
                       VK_NUMPAD6, VK_NUMPAD8})
            held |= k.down[vk];
        g_swallow = held;
    }
    if (g_larp)
        g_larp->hold_input(g.open || g_swallow ? 1 : 0);
    // The cheat codes' buttons (trainer_menu.hpp cheat_player) go to larp's pads; said again each frame.
    if (larp_has_pad_press(g_larp) && g_ch.b && g_ch.b->size >= sizeof(vx::tr::block))
        g_larp->pad_press(g_ch.b->pad_press.load(std::memory_order_relaxed));
}

// ---------------------------------------------------------------- the script

void tick(uint64_t now) {
    ++frame_count();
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
    g_host.create();
    vx::trainer::load_models(&g_rt);
    log("vimenu: open key %d (virtual key), pad buttons 0x%X; settings in %s", g_open_vk, g_open_pad, ini_path().c_str());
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
