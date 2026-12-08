// VX Overlay: the "VX Trainer" tab of the ReShade menu - a mod menu (in the spirit of Menyoo / vMenu) driving the
// title's own script natives through the host's channel (trainer.h, VICTORY_TRAINER=1).
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Included once by vx_overlay.cpp (after imgui.h / reshade.hpp / windows.h).
//
// Values in this title's VM: an entity handle and a position each take TWO 8-byte slots (as the natives return
// them: a position's first slot packs x and y as two floats, the second holds z); floats sit in a slot's low 32 bits.
// Natives whose slot layout is not confirmed yet are only offered with "Experimental" on (a wrong layout can crash
// the title).
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>
#include "natives.hpp"
#include "trainer.h"
#include "weapons.hpp"
#include "perschars.hpp"
#include "vehicles.hpp"
#include "objects.hpp"
#include "cheats.hpp"

namespace vx::trainer {

// ---------------------------------------------------------------- natives by name

// By name through an index made on first use: the table has about 1,800 natives, and a strcmp scan of it ran about
// 45 times a tick (the player polls, the held options, the modules' ticks). A name in the table twice keeps its first
// entry, as the scan did.
inline const nat::native *find(const char *name) {
    if (!name)
        return nullptr;
    static const std::unordered_map<std::string_view, const nat::native *> index = [] {
        std::unordered_map<std::string_view, const nat::native *> m;
        m.reserve(sizeof(nat::all) / sizeof(nat::all[0]));
        for (const auto &n : nat::all)
            m.emplace(n.name, &n);
        return m;
    }();
    const auto it = index.find(std::string_view(name));
    return it == index.end() ? nullptr : it->second;
}

inline uint32_t joaat(const char *s) {
    uint32_t h = 0;
    for (; *s; ++s) {
        h += static_cast<uint8_t>(*s >= 'A' && *s <= 'Z' ? *s + 32 : *s);
        h += h << 10;
        h ^= h >> 6;
    }
    h += h << 3;
    h ^= h >> 11;
    h += h << 15;
    return h;
}

// A model id from its name: the low 64 bits of MurmurHash3_x64_128(lower-case name, seed 0)
// (fork-review/natives2: murmur3("tailgater2") = 0x973E6181F0D879DD; all 290 vehicle names reproduce).
inline uint64_t model_id(const char *name) {
    std::string s = name;
    for (auto &c : s) c = static_cast<char>(c >= 'A' && c <= 'Z' ? c + 32 : c);
    const auto *data = reinterpret_cast<const uint8_t *>(s.data());
    const size_t len = s.size();
    const uint64_t c1 = 0x87C37B91114253D5ull, c2 = 0x4CF5AD432745937Full;
    auto rotl = [](uint64_t x, int r) { return (x << r) | (x >> (64 - r)); };
    auto fmix = [](uint64_t k) {
        k ^= k >> 33; k *= 0xFF51AFD7ED558CCDull; k ^= k >> 33; k *= 0xC4CEB9FE1A85EC53ull; k ^= k >> 33;
        return k;
    };
    uint64_t h1 = 0, h2 = 0;
    const size_t blocks = len / 16;
    for (size_t i = 0; i < blocks; ++i) {
        uint64_t k1, k2;
        std::memcpy(&k1, data + i * 16, 8);
        std::memcpy(&k2, data + i * 16 + 8, 8);
        k1 *= c1; k1 = rotl(k1, 31); k1 *= c2; h1 ^= k1;
        h1 = rotl(h1, 27); h1 += h2; h1 = h1 * 5 + 0x52DCE729;
        k2 *= c2; k2 = rotl(k2, 33); k2 *= c1; h2 ^= k2;
        h2 = rotl(h2, 31); h2 += h1; h2 = h2 * 5 + 0x38495AB5;
    }
    const uint8_t *tail = data + blocks * 16;
    const size_t t = len & 15;
    uint64_t k1 = 0, k2 = 0;
    for (size_t i = t; i > 8; --i) k2 |= static_cast<uint64_t>(tail[i - 1]) << ((i - 9) * 8);
    if (t > 8) { k2 *= c2; k2 = rotl(k2, 33); k2 *= c1; h2 ^= k2; }
    for (size_t i = std::min<size_t>(t, 8); i > 0; --i) k1 |= static_cast<uint64_t>(tail[i - 1]) << ((i - 1) * 8);
    if (t > 0) { k1 *= c1; k1 = rotl(k1, 31); k1 *= c2; h1 ^= k1; }
    h1 ^= len; h2 ^= len;
    h1 += h2; h2 += h1;
    h1 = fmix(h1); h2 = fmix(h2);
    h1 += h2;
    return h1;
}

inline uint64_t f32(float f) { uint32_t u; std::memcpy(&u, &f, 4); return u; }
inline float as_f32(uint64_t v) { uint32_t u = static_cast<uint32_t>(v); float f; std::memcpy(&f, &u, 4); return f; }

struct vec { float x = 0, y = 0, z = 0; };
inline vec unpack(const uint64_t *r) { return {as_f32(r[0]), as_f32(r[0] >> 32), as_f32(r[1])}; }
inline void pack(std::vector<uint64_t> &a, vec v) { a.push_back(f32(v.x) | (f32(v.y) << 32)); a.push_back(f32(v.z)); }

// ---------------------------------------------------------------- the channel

struct channel {
    tr::block *b = nullptr;
    HANDLE mapping = nullptr;
    DWORD next_try = 0;
    uint32_t seq = 1;
    std::vector<int> fire_and_forget;

    tr::block *get() {
        if (b)
            return b;
        const DWORD now = GetTickCount();
        if (now < next_try)
            return nullptr;
        next_try = now + 1000;
        wchar_t name[64];
        swprintf_s(name, L"Local\\VictoryTrainer.%lu", GetCurrentProcessId());
        mapping = OpenFileMappingW(FILE_MAP_READ | FILE_MAP_WRITE, FALSE, name);
        if (!mapping)
            return nullptr;
        void *view = MapViewOfFile(mapping, FILE_MAP_READ | FILE_MAP_WRITE, 0, 0, 0);
        auto *candidate = static_cast<tr::block *>(view);
        if (!view || candidate->magic_ != tr::magic || candidate->version_ < tr::version || candidate->size < offsetof(tr::block, menu_open)) {
            if (view)
                UnmapViewOfFile(view);
            CloseHandle(mapping);
            mapping = nullptr;
            next_try = now + 5000;
            return nullptr;
        }
        b = candidate;
        return b;
    }

    // Posts a call of `n`; returns the slot or -1 (no channel / all slots busy).
    int post(const nat::native *n, const std::vector<uint64_t> &args, const char *text = nullptr, int text_arg = -1,
             uint32_t repeat_ms = 0) {
        tr::block *blk = get();
        if (!blk || !n || args.size() > tr::args)
            return -1;
        for (int i = 0; i < tr::slots; ++i) {
            tr::slot &s = blk->s[i];
            if (s.state.load(std::memory_order_acquire) != tr::FREE)
                continue;
            s.seq = seq++;
            s.hash = n->hash;
            s.rva = n->rva;
            s.argc = static_cast<uint32_t>(args.size());
            for (size_t k = 0; k < args.size(); ++k)
                s.arg[k] = args[k];
            std::memset(s.txt, 0, sizeof(s.txt));
            if (text)
                strncpy_s(s.txt, text, sizeof(s.txt) - 1);
            s.text_arg = text_arg < 0 ? 0xFFFFFFFFu : static_cast<uint32_t>(text_arg);
            s.repeat_ms = repeat_ms;
            s.error = 0;
            s.state.store(tr::POSTED, std::memory_order_release);
            return i;
        }
        return -1;
    }
    // Posts and frees the slot by itself once it ran.
    bool fire(const nat::native *n, const std::vector<uint64_t> &args, const char *text = nullptr, int text_arg = -1) {
        const int i = post(n, args, text, text_arg);
        if (i >= 0)
            fire_and_forget.push_back(i);
        return i >= 0;
    }
    // Pad buttons for the host to press (hosts with VICTORY_TRAINER_PAD=1).
    void set_pad_press(uint32_t buttons) {
        if (b && b->size >= sizeof(tr::block))
            b->pad_press.store(buttons, std::memory_order_relaxed);
    }
    // Tells the host the in-game menu is open (hosts that have the field).
    void set_menu_open(bool open) {
        if (b && b->size >= sizeof(tr::block))
            b->menu_open.store(open ? 1u : 0u, std::memory_order_relaxed);
    }
    uint32_t state(int i) const { return b && i >= 0 ? b->s[i].state.load(std::memory_order_acquire) : tr::FREE; }
    const uint64_t *rets(int i) const { return b->s[i].ret; }
    void free(int i) {
        if (b && i >= 0)
            b->s[i].state.store(tr::FREE, std::memory_order_release);
    }
    // Once a frame: frees the fire-and-forget slots that ran.
    void reap() {
        if (!b)
            return;
        for (size_t k = 0; k < fire_and_forget.size();) {
            const uint32_t st = state(fire_and_forget[k]);
            if (st == tr::DONE || st == tr::FAILED) {
                free(fire_and_forget[k]);
                fire_and_forget[k] = fire_and_forget.back();
                fire_and_forget.pop_back();
            } else {
                ++k;
            }
        }
    }
    void close() {
        if (b) {
            for (int i = 0; i < tr::slots; ++i) {
                const uint32_t st = b->s[i].state.load();
                if (st == tr::REPEATING || st == tr::DONE || st == tr::FAILED)
                    free(i);
            }
            UnmapViewOfFile(b);
        }
        if (mapping)
            CloseHandle(mapping);
        b = nullptr;
        mapping = nullptr;
    }
};

inline channel g_ch;

// A call that repeats every `ms` while `on` (per-frame natives, held states); restarted when its args change.
struct held {
    int slot = -1;
    std::vector<uint64_t> args;
    void set(const nat::native *n, bool on, const std::vector<uint64_t> &a, uint32_t ms) {
        if (slot >= 0 && (!on || a != args || g_ch.state(slot) == tr::FAILED)) {
            g_ch.free(slot);
            slot = -1;
        }
        if (on && slot < 0 && n) {
            slot = g_ch.post(n, a, nullptr, -1, ms);
            args = a;
        }
    }
};

// ---------------------------------------------------------------- polled reads (one native, its result kept)

// A read posted every `every_ms`, its return slots kept.
struct poller {
    int slot = -1;
    DWORD next = 0;
    uint64_t r[4] = {0, 0, 0, 0};
    bool ok = false;
    // Returns true when a new result came in.
    bool step(const nat::native *n, const std::vector<uint64_t> &args, DWORD every_ms, bool active = true) {
        bool fresh = false;
        if (slot >= 0) {
            const uint32_t st = g_ch.state(slot);
            if (st == tr::DONE || st == tr::FAILED) {
                ok = st == tr::DONE;
                if (ok) {
                    for (int i = 0; i < 4; ++i)
                        r[i] = g_ch.rets(slot)[i];
                    fresh = true;
                }
                g_ch.free(slot);
                slot = -1;
            }
        }
        const DWORD now = GetTickCount();
        if (active && slot < 0 && now >= next && n) {
            next = now + every_ms;
            slot = g_ch.post(n, args);
        }
        return fresh;
    }
};

// ---------------------------------------------------------------- the player's state

struct player_state {
    uint64_t ped[2] = {0, 0};
    uint64_t veh[2] = {0, 0};
    vec pos;
    int wanted = 0;
    bool have = false, in_vehicle = false;
    int max_health = 0;
    float heading = 0, speed = 0;
    uint64_t player = 0;
    poller p_ped, p_pos, p_veh, p_wanted, p_max, p_heading, p_speed, p_player;

    void poll() {
        if (p_ped.step(find("PLAYER_PED_ID"), {}, 250)) {
            ped[0] = p_ped.r[0];
            ped[1] = p_ped.r[1];
            have = (ped[0] | ped[1]) != 0;
        }
        if (p_pos.step(find("GET_ENTITY_COORDS"), {ped[0], ped[1], 0}, 250, have))
            pos = unpack(p_pos.r);
        if (p_veh.step(find("GET_VEHICLE_PED_IS_USING"), {ped[0], ped[1], 0}, 300, have)) {
            veh[0] = p_veh.r[0];
            veh[1] = p_veh.r[1];
            in_vehicle = (veh[0] | veh[1]) != 0;
        }
#ifndef VX_ASI // only the ReShade tab shows it: vimenu.asi has no reader (2 reads a second saved)
        if (p_wanted.step(find("GET_PLAYER_WANTED_LEVEL"), {ped[0], ped[1]}, 500, have))
            wanted = static_cast<int32_t>(p_wanted.r[0]);
#endif
        if (p_max.step(find("GET_PED_MAX_HEALTH"), {ped[0], ped[1]}, 2000, have))
            max_health = static_cast<int32_t>(p_max.r[0]);
        if (p_heading.step(find("GET_ENTITY_HEADING"), {ped[0], ped[1]}, 250, have))
            heading = as_f32(p_heading.r[0]);
        if (p_speed.step(find("GET_ENTITY_SPEED"), in_vehicle ? car() : me(), 250, have))
            speed = as_f32(p_speed.r[0]);
        if (p_player.step(find("GET_PLAYER_INDEX"), {}, 2000))
            player = p_player.r[0];
    }
    std::vector<uint64_t> me() const { return {ped[0], ped[1]}; }
    std::vector<uint64_t> car() const { return {veh[0], veh[1]}; }
};

inline player_state g_me;

// ---------------------------------------------------------------- data from the scripts (fork-review/natives)

struct named_hash { const char *name; uint32_t hash; };
// Weather types: joaat of the name, confirmed at SET_WEATHER_TYPE call sites.
inline constexpr named_hash weathers[] = {
    {"SUNNY", 0x614A1F91}, {"HIGHPRESSURE", 0xF5A87B65}, {"OVERCAST", 0xBB898D2D}, {"FOG", 0xD61BDE01},
    {"DRIZZLE", 0x995C7F44}, {"SHOWER", 0xE72679D5}, {"RAIN", 0x54A69840}, {"THUNDER", 0xB677829F},
    {"THUNDERSTORM", 0x7C1C4A13}, {"HURRICANE", 0x320D0951}, {"SANDSTORM", 0xB17F6111},
};
// Ammo types: joaat AMMO_*, confirmed at SET_PED_AMMO_BY_TYPE call sites (reason 0x4EB1D11A as most calls pass).
inline constexpr named_hash ammo_types[] = {
    {"Pistol", 0x743D4F54}, {"Revolver", 0x64356159}, {"SMG", 0x6C7D23B8}, {"Shotgun", 0x90083D3B},
    {"Rifle", 0x0D05319F}, {"MG", 0x6AA1343F}, {"Sniper", 0x4C98087B}, {"Molotov", 0x5633F9D5},
};
constexpr uint32_t ammo_reason = 0x4EB1D11A;

// ---------------------------------------------------------------- menu state

struct menu_state {
    // On by default (the user asked for the features; they are still marked Experimental: unconfirmed natives).
    bool experimental = true;
    // Player
    bool god = false, invisible = false, frozen = false, no_ragdoll = false, never_wanted = false, stamina = false;
    bool proofs = false;
    int proof_bits = 0xFF;
    bool auto_heal = false, no_drain = false, low_gravity = false, stay_on_bike = false;
    bool auto_repair = false;
    float wind = 0.0f;
    bool show_coords = false;
    int explosion_type = 0;
    // Vehicle
    bool car_god = false;
    float boost = 40.0f, top_speed = 1.0f;
    // Weapons
    bool infinite_clip = false;
    int ammo_amount = 9999;
    // World
    int hour = 22, minute = 0;
    bool clock_paused = false;
    float time_scale = 1.0f;
    float peds = 1.0f, vehicles = 1.0f;
    bool density = false;
    float clear_radius = 50.0f;
    int weather = 0;
    float weather_secs = 0.0f;
    bool weather_frozen = false;
    // Teleport
    float tp[3] = {0, 0, 0};
    std::vector<vec> saved;
    int wp_step = 0;
    int wp_tries = 0;
    vec wp;
    DWORD wp_next = 0;
    int wp_slot = -1;
    // Dev
    char dev_name[96] = "GET_CLOCK_HOURS";
    char dev_args[160] = "";
    int dev_slot = -1;
    std::string dev_result;
    // Held calls
    held h_god, h_never, h_never_clear, h_stamina, h_proofs, h_clip, h_car_god, h_car_dmg, h_car_tyres;
    held h_auto_heal, h_no_drain, h_auto_repair, h_stay_on_bike;
    held h_peds_a, h_peds_s, h_veh, h_veh_r, h_veh_p;
};

inline menu_state g_m;

// Out-parameters the game writes for us (same process): the ground query's z and normal, and a handle copy for the
// natives that take the address of a handle (DELETE_VEHICLE).
inline float g_ground_z = 0.0f;
inline float g_ground_normal[4] = {0, 0, 0, 0};
inline uint64_t g_handle_copy[2] = {0, 0};

inline void text_status(const char *what, const nat::native *n) {
    if (!n)
        ImGui::TextDisabled("(%s: native not identified yet)", what);
}

// A button active when the native is known, the player found and (for unconfirmed ones) Experimental on.
inline bool action(const char *label, const nat::native *n, bool confirmed = true, bool need_vehicle = false) {
    const bool ok = n && (confirmed || g_m.experimental) && g_me.have && (!need_vehicle || g_me.in_vehicle);
    ImGui::BeginDisabled(!ok);
    const bool pressed = ImGui::Button(label, ImVec2(0, 0));
    ImGui::EndDisabled();
    return pressed && ok;
}

inline void teleport(vec v) {
    std::vector<uint64_t> a = g_me.in_vehicle ? g_me.car() : g_me.me();
    pack(a, v);
    // The tail the title's scripts pass: 0, 1, 1, 0, -1.0.
    a.push_back(0);
    a.push_back(1);
    a.push_back(1);
    a.push_back(0);
    a.push_back(f32(-1.0f));
    g_ch.fire(find("SET_ENTITY_COORDS"), a);
}

// Teleport to the waypoint: its position, then (when it has no height) the ground there, asked a few times while
// the place streams in.
inline void waypoint_step() {
    if (g_m.wp_step == 0)
        return;
    const DWORD now = GetTickCount();
    if (g_m.wp_slot >= 0) {
        const uint32_t st = g_ch.state(g_m.wp_slot);
        if (st != tr::DONE && st != tr::FAILED)
            return;
        const bool ok = st == tr::DONE;
        const uint64_t *r = g_ch.rets(g_m.wp_slot);
        uint64_t r0 = r[0], r1 = r[1];
        g_ch.free(g_m.wp_slot);
        g_m.wp_slot = -1;
        if (!ok) { g_m.wp_step = 0; return; }
        if (g_m.wp_step == 1) {                 // IS_WAYPOINT_ACTIVE
            if (!static_cast<uint32_t>(r0)) { g_m.wp_step = 0; return; }
            g_m.wp_step = 2;
        } else if (g_m.wp_step == 2) {          // _GET_WAYPOINT_COORDS
            uint64_t rr[2] = {r0, r1};
            g_m.wp = unpack(rr);
            if (g_m.wp.z > 1.0f) { teleport(g_m.wp); g_m.wp_step = 0; return; }
            teleport({g_m.wp.x, g_m.wp.y, 800.0f});
            g_m.wp_step = 3;
            g_m.wp_tries = 0;
            g_m.wp_next = now + 500;
        } else if (g_m.wp_step == 3) {          // GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD
            if (static_cast<uint32_t>(r0) && g_ground_z != 0.0f) {
                teleport({g_m.wp.x, g_m.wp.y, g_ground_z + 1.0f});
                g_m.wp_step = 0;
                return;
            }
            if (++g_m.wp_tries > 12) {          // no ground found: stay up there
                g_m.wp_step = 0;
                return;
            }
            g_m.wp_next = now + 400;
        }
    }
    if (now < g_m.wp_next)
        return;
    if (g_m.wp_step == 1)
        g_m.wp_slot = g_ch.post(find("IS_WAYPOINT_ACTIVE"), {});
    else if (g_m.wp_step == 2)
        g_m.wp_slot = g_ch.post(find("_GET_WAYPOINT_COORDS"), {});
    else if (g_m.wp_step == 3) {
        g_ground_z = 0.0f;
        std::vector<uint64_t> a;
        pack(a, {g_m.wp.x, g_m.wp.y, 1000.0f});
        a.push_back(reinterpret_cast<uint64_t>(&g_ground_z));
        a.push_back(reinterpret_cast<uint64_t>(g_ground_normal));
        g_m.wp_slot = g_ch.post(find("GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD"), a);
    }
}

// ---------------------------------------------------------------- spawning (async natives, experimental)

// The title creates entities through asynchronous natives (found in its "native" script library, native.ysc.cs:
// the vehicle factory func_02C6FD calls _0xE964952958DEF7B3 with a 96-byte request; the object factory func_02DF9B
// calls _0xB5D931480F975EE7); each returns a Task object, and the entity handle (2 slots) is at task+0x28 once it is
// done. Handler offsets sort where CREATE_VEHICLE and CREATE_OBJECT sort in their blocks. The trailing arguments are
// a context reference (0 in the scripts' own object spawns) and a call-site number (2810 / 1443 as the library passes).
inline constexpr nat::native create_vehicle_async = {"_CREATE_VEHICLE_ASYNC (0xE964952958DEF7B3)", 0xE964952958DEF7B3ull, 0x04A80260u, 14, 1, "native.ysc.cs func_02C6FD"};
inline constexpr nat::native create_object_async = {"_CREATE_OBJECT_ASYNC (0xB5D931480F975EE7)", 0xB5D931480F975EE7ull, 0x04C129C0u, 11, 1, "native.ysc.cs func_02DF9B"};

// Reads 16 bytes of the title's memory (a Task object) if they are committed and readable.
inline bool read16(uint64_t addr, uint64_t out[2]) {
    MEMORY_BASIC_INFORMATION mbi = {};
    if (!addr || !VirtualQuery(reinterpret_cast<void *>(addr), &mbi, sizeof(mbi)) || mbi.State != MEM_COMMIT ||
        (mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD)) || !(mbi.Protect & (PAGE_READONLY | PAGE_READWRITE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_WRITECOPY)))
        return false;
    const uint64_t end = reinterpret_cast<uint64_t>(mbi.BaseAddress) + mbi.RegionSize;
    if (addr + 16 > end)
        return false;
    std::memcpy(out, reinterpret_cast<const void *>(addr), 16);
    return true;
}

// Police cars (and every styled service vehicle) are not models of their own: the game spawns a base model (lowline,
// montagne, ...) with a population set at request +0x08 and the set's entry at +0x3C. native.ysc.cs func_02EC4D ->
// func_02CD4A stores them there (state +0x34 -> +0x08, +0x38 -> +0x3C); the only caller (program 0x702B4D88) gets the
// model and entry from the set with _0x132937CB80C520A3 (func_003664), and shared.ysc.cs:3123447 gets the set from the
// player's jurisdiction: _0x285428D440A82814(_0xDF23DD34C99FFEF8(ped), 0x970DA494). In the engine the handler looks
// +0x08 up in the population-set store (FUN_1452afef0(store, 2, hash), the same store the resolver uses) and refuses a
// model that is not in the set (FUN_144ab8800, error 7). The set key is a 32-bit hash (GET_HASH_KEY = joaat on strings);
// some single-model sets are named after their model (live trace: ambulance 0x45D56ADA, sovereign107 0x0AAA8B43), others
// not (carbonrs 0xA871256D, sedna 0xB1242242). The police sets' names are not in the dump; their hashes are (data).
inline constexpr nat::native pop_set_resolve = {"_0x132937CB80C520A3 (population set -> model, entry)", 0x132937CB80C520A3ull, 0x04A8C4F0u, 3, 0, "native.ysc.cs func_003664"};
inline constexpr nat::native ped_jurisdiction = {"_0xDF23DD34C99FFEF8 (ped -> jurisdiction)", 0xDF23DD34C99FFEF8ull, 0x03E861F0u, 2, 1, "shared.ysc.cs:3123447"};
inline constexpr nat::native jurisdiction_set = {"_0x285428D440A82814 (jurisdiction, role -> population set)", 0x285428D440A82814ull, 0x03E84F40u, 2, 1, "shared.ysc.cs:3123447"};
inline constexpr uint32_t role_police_vehicles = 0x970DA494u; // the role the scripts ask before spawning a police car
inline constexpr uint32_t set_police_lowline = 0xE7E465F8u;   // trace-proven: the game spawned lowline and montagne with it

// The vehicle request (func_00D151's defaults, then the factory's flags for flags = 0). style: a population set for
// +0x08 (0: none), entry: its entry for +0x3C (as the set resolver gave it).
inline std::vector<uint64_t> vehicle_request(uint64_t model, vec at, float heading, uint32_t style = 0, int32_t entry = -1) {
    uint8_t b[96] = {};
    auto put32 = [&](int o, uint32_t v) { std::memcpy(b + o, &v, 4); };
    std::memcpy(b + 0x00, &model, 8);
    put32(0x08, style);
    put32(0x1C, 0xFFFFFFFFu);
    uint64_t v0 = f32(at.x) | (f32(at.y) << 32), v1 = f32(at.z);
    std::memcpy(b + 0x20, &v0, 8);
    std::memcpy(b + 0x28, &v1, 8);
    put32(0x30, static_cast<uint32_t>(f32(heading)));
    b[0x38] = 0;  // flags & 2
    b[0x39] = 1;  // !(flags & 4)
    b[0x3A] = 1;  // !(flags & 16)
    put32(0x3C, style ? static_cast<uint32_t>(entry) : 0xFFFFFFFFu);
    b[0x45] = 0;  // flags & 64
    b[0x46] = 1;
    b[0x48] = 1;
    put32(0x54, 0xBF800000u); // -1.0
    std::vector<uint64_t> a(12);
    std::memcpy(a.data(), b, 96);
    return a;
}

struct spawner {
    int step = 0;        // 0 idle, 1 requested, 2 creating, 3 waiting for the task, 4 resolving a population set
    uint64_t model = 0;
    uint32_t style = 0;  // population set for request +0x08 (start_set)
    int32_t entry = -1;  // its entry for +0x3C
    uint64_t got_model = 0, got_entry = 0; // the resolver writes here (the host runs it while the slot is posted)
    bool object = false; // an object (CREATE_OBJECT's async form) instead of a vehicle
    int slot = -1;
    uint64_t task = 0;
    DWORD deadline = 0, next = 0;
    bool warp = true;
    std::string note;
    uint64_t made[2] = {0, 0};

    void start(uint64_t m, bool as_object = false) {
        if (step || !m)
            return;
        model = m;
        object = as_object;
        style = 0; // a plain model (start_set puts its set back after calling this)
        entry = -1;
        g_ch.fire(find("REQUEST_MODEL"), {model, 0});
        step = 1;
        deadline = GetTickCount() + 8000;
        note = "loading the model...";
    }
    // A styled vehicle the game's way: the set gives the model and entry, then the model is loaded and made with both.
    void start_set(uint32_t set) {
        if (step || !set)
            return;
        style = set;
        entry = -1;
        object = false;
        got_model = 0;
        got_entry = 0xFFFFFFFFull;
        slot = g_ch.post(&pop_set_resolve, {set, reinterpret_cast<uint64_t>(&got_model), reinterpret_cast<uint64_t>(&got_entry)});
        if (slot < 0) { note = "busy"; return; }
        step = 4;
        deadline = GetTickCount() + 8000;
        note = "asking the population set for a model...";
    }
    void tick() {
        if (!step)
            return;
        const DWORD now = GetTickCount();
        if (now > deadline) {
            note = step == 3 ? "the vehicle was not made (task never finished)" : "timed out";
            if (slot >= 0) g_ch.free(slot);
            slot = -1;
            step = 0;
            return;
        }
        if (slot >= 0) {
            const uint32_t st = g_ch.state(slot);
            if (st != tr::DONE && st != tr::FAILED)
                return;
            const uint64_t r0 = g_ch.rets(slot)[0];
            g_ch.free(slot);
            slot = -1;
            if (st == tr::FAILED) { note = "refused by the host"; step = 0; return; }
            if (step == 4) {
                if (!got_model || got_model == ~0ull) { note = "the population set gave no model"; step = 0; return; }
                entry = static_cast<int32_t>(static_cast<uint32_t>(got_entry));
                step = 0;
                const uint32_t keep = style;
                const int32_t keep_entry = entry;
                start(got_model);
                style = keep;
                entry = keep_entry;
                return;
            }
            if (step == 1) {
                if (static_cast<uint32_t>(r0)) {
                    vec at = g_me.pos;
                    at.x += 4.0f;
                    if (object) {
                        // _0xB5D931480F975EE7(model, position (2), 0, 1, 0, 0, 1, 0, context 0, call site 1443): the
                        // library's object factory (func_02DF9B / func_001E76) with its own values.
                        std::vector<uint64_t> a = {model};
                        pack(a, at);
                        // natives3: the scripts' literal shape is (model, position, 1, 1, 0, 0, 1, 0, 0, call site).
                        for (uint64_t b : {1ull, 1ull, 0ull, 0ull, 1ull, 0ull, 0ull, 1443ull})
                            a.push_back(b);
                        slot = g_ch.post(&create_object_async, a);
                        step = 2;
                        note = "creating the object...";
                        return;
                    }
                    slot = g_ch.post(&create_vehicle_async, [&] {
                        auto a = vehicle_request(model, at, 0.0f, style, entry);
                        a.push_back(0);
                        a.push_back(2810);
                        return a;
                    }());
                    step = 2;
                    note = "creating...";
                    return;
                }
            } else if (step == 2) {
                task = r0;
                step = 3;
                note = "waiting for the task...";
            }
        }
        if (now < next)
            return;
        next = now + 100;
        if (step == 1 && slot < 0) {
            slot = g_ch.post(find("HAS_MODEL_LOADED"), {model});
        } else if (step == 3) {
            uint64_t h[2];
            if (read16(task + 0x28, h) && (h[0] | h[1])) {
                made[0] = h[0];
                made[1] = h[1];
                if (warp && !object && g_me.have)
                    g_ch.fire(find("SET_PED_INTO_VEHICLE"), {g_me.ped[0], g_me.ped[1], h[0], h[1], static_cast<uint64_t>(-1)});
                g_ch.fire(find("SET_MODEL_AS_NO_LONGER_NEEDED"), {model});
                note = "spawned";
                step = 0;
            }
        }
    }
};

inline spawner g_spawn;

struct saved_model { uint64_t model; char name[32]; };
inline std::vector<saved_model> g_models;
inline bool g_models_dirty = false;
inline poller g_model_read;
inline bool g_models_loaded = false;

inline void load_models(reshade::api::effect_runtime *rt) {
    g_models_loaded = true;
    char buf[2048] = {};
    size_t n = sizeof(buf) - 1;
    if (!reshade::get_config_value(rt, "VXTrainer", "VehicleModels", buf, &n))
        return;
    char *ctx = nullptr;
    for (char *t = strtok_s(buf, ";", &ctx); t; t = strtok_s(nullptr, ";", &ctx)) {
        saved_model m = {};
        char *eq = std::strchr(t, '=');
        if (eq) { *eq = 0; strncpy_s(m.name, t, sizeof(m.name) - 1); m.model = std::strtoull(eq + 1, nullptr, 16); }
        if (m.model) g_models.push_back(m);
    }
}
inline void save_models(reshade::api::effect_runtime *rt) {
    std::string s;
    char one[64];
    for (const auto &m : g_models) {
        sprintf_s(one, "%s=%llX;", m.name, (unsigned long long)m.model);
        s += one;
    }
    reshade::set_config_value(rt, "VXTrainer", "VehicleModels", s.c_str());
}

// Giving weapons (experimental): _0xF6B90B9A3B4F8493 sorts where GIVE_WEAPON_TO_PED sorts; ped (2 slots), a 48-byte
// request (6 slots), a context reference and a call-site number, like the create natives (231 script calls: weapon
// hash at +0x10, 1 at +0x18, ammo at +0x1C (-1 or 999), reason 0xE4DF46D5 at +0x24, equip at +0x28).
inline constexpr nat::native give_weapon_async = {"_GIVE_WEAPON (0xF6B90B9A3B4F8493)", 0xF6B90B9A3B4F8493ull, 0x04A87F20u, 10, 1, "scripts"};

inline std::vector<uint64_t> give_weapon_args(const uint64_t ped[2], uint32_t weapon, int32_t ammo, bool equip) {
    uint8_t b[48] = {};
    auto put32 = [&](int o, uint32_t v) { std::memcpy(b + o, &v, 4); };
    put32(0x10, weapon);
    put32(0x18, 1);
    put32(0x1C, static_cast<uint32_t>(ammo));
    put32(0x24, 0xE4DF46D5u);
    put32(0x28, equip ? 1u : 0u);
    std::vector<uint64_t> a = {ped[0], ped[1]};
    uint64_t w[6];
    std::memcpy(w, b, 48);
    a.insert(a.end(), w, w + 6);
    a.push_back(0);
    a.push_back(31726);
    return a;
}

// Calls waiting for a free slot (more than the channel's slots at once: "give all").
inline std::vector<std::pair<const nat::native *, std::vector<uint64_t>>> g_queue;
inline void drain_queue() {
    for (int n = 0; n < 8 && !g_queue.empty(); ++n) {
        if (!g_ch.fire(g_queue.front().first, g_queue.front().second))
            break;
        g_queue.erase(g_queue.begin());
    }
}

// ---------------------------------------------------------------- peds (persistent characters, experimental)

// The title makes its characters from definitions (joaat32 of the definition's lower-case name; 3,703 named in
// fork-review/natives2/peds.json): _CREATE_PERSISTENT_CHARACTER(def) -> perschar (2 slots), _FORCE_SPAWN_PERSCHAR
// (perschar), then _GET_PERSCHAR_PED_INDEX(perschar) -> the ped (2 slots), as the scripts do. The ped is then put
// next to the player (where the definition's schedule would put it is not known).
// Fallback ped creator keyed by a 32-bit hash (natives2: _0x2871A7B6560A108E, 12 slots: hash, position (2), heading,
// 3 bools, ref, u8, u64, CancellationToken, call site -> Task, ped at task+0x28). Low confidence: tried with the character
// definition hash when the persistent-character path gives no ped.
inline constexpr nat::native create_ped_by_hash_async = {"_0x2871A7B6560A108E", 0x2871A7B6560A108Eull, 0x04BC8E80u, 12, 1, "natives2 (low)"};

struct ped_spawner {
    int step = 0; // 0 idle, 1 creating, 2 spawning, 3 finding the ped, 4 fallback creator, 5 waiting for its task
    uint64_t task = 0;
    bool retried = false;
    DWORD spawn_at = 0;
    uint32_t def = 0;
    std::string name;
    uint64_t perschar[2] = {0, 0};
    uint64_t ped[2] = {0, 0};
    int slot = -1;
    DWORD deadline = 0, next = 0;
    std::string note;

    void start(uint32_t d, const char *n) {
        if (step || !d)
            return;
        def = d;
        name = n;
        step = 1;
        retried = false;
        deadline = GetTickCount() + 20000;
        slot = g_ch.post(find("_CREATE_PERSISTENT_CHARACTER"), {def});
        note = "creating " + name + "...";
    }
    void tick() {
        if (!step)
            return;
        const DWORD now = GetTickCount();
        if (now > deadline) {
            if (slot >= 0) g_ch.free(slot);
            slot = -1;
            if (step == 3) { fallback("the game made the character but would not place it"); return; }
            note = name + (step == 5 ? ": not made by either path" : ": timed out at step " + std::to_string(step));
            step = 0;
            return;
        }
        if (slot >= 0) {
            const uint32_t st = g_ch.state(slot);
            if (st != tr::DONE && st != tr::FAILED)
                return;
            const uint64_t r0 = g_ch.rets(slot)[0], r1 = g_ch.rets(slot)[1];
            g_ch.free(slot);
            slot = -1;
            if (st == tr::FAILED) {
                if (step <= 3) { fallback("the game refused the character"); return; }
                note = name + ": refused by the host"; step = 0; return;
            }
            if (step == 4) {
                task = r0;
                step = 5;
                note = "creating " + name + " (second way)...";
                return;
            }
            if (step == 1) {
                if (!(r0 | r1)) { fallback("no character made"); return; }
                perschar[0] = r0;
                perschar[1] = r1;
                slot = g_ch.post(find("_FORCE_SPAWN_PERSCHAR"), {perschar[0], perschar[1]});
                step = 2;
                note = "spawning " + name + "...";
                return;
            }
            if (step == 2 && (r0 | r1)) {
                place(r0, r1);
                return;
            }
            if (step == 2) {
                step = 3;
                spawn_at = now;
                next = now;
            } else if (step == 3 && (r0 | r1)) {
                place(r0, r1);
                return;
            }
        }
        if (step == 3 && now >= next && slot < 0) {
            next = now + 200;
            if (!retried && now - spawn_at > 6000) {
                // Asked again once: the first ask can come before the character's data is in.
                retried = true;
                slot = g_ch.post(find("_FORCE_SPAWN_PERSCHAR"), {perschar[0], perschar[1]});
                step = 2;
                return;
            }
            slot = g_ch.post(find("_GET_PERSCHAR_PED_INDEX"), {perschar[0], perschar[1]});
        }
        if (step == 5 && now >= next) {
            next = now + 100;
            uint64_t h[2];
            if (read16(task + 0x28, h) && (h[0] | h[1])) {
                ped[0] = h[0];
                ped[1] = h[1];
                note = name + " spawned (second way)";
                step = 0;
            }
        }
    }
    void place(uint64_t r0, uint64_t r1) {
        ped[0] = r0;
        ped[1] = r1;
        vec at = g_me.pos;
        at.x += 2.0f;
        std::vector<uint64_t> a = {ped[0], ped[1]};
        pack(a, at);
        a.push_back(0);
        a.push_back(1);
        a.push_back(1);
        a.push_back(0);
        a.push_back(f32(-1.0f));
        g_ch.fire(find("SET_ENTITY_COORDS"), a);
        note = name + " spawned";
        step = 0;
    }
    // The second way: the hash-keyed creator with the definition hash, at your side.
    void fallback(const char *why) {
        vec at = g_me.pos;
        at.x += 2.0f;
        std::vector<uint64_t> a = {def};
        pack(a, at);
        for (uint64_t b : {f32(0.0f), 0ull, 1ull, 1ull, 0ull, 0ull, 0ull, 0ull, 1303ull})
            a.push_back(b);
        slot = g_ch.post(&create_ped_by_hash_async, a);
        step = 4;
        deadline = GetTickCount() + 10000;
        note = name + ": " + why + ", trying a second way...";
    }
};

inline ped_spawner g_peds;
inline char g_ped_filter[48] = "";
inline int g_ped_last = -1;

// First-person camera candidates (experimental): no setter is named in the scripts; these two sit where
// SET_FOLLOW_PED_CAM_VIEW_MODE / SET_FOLLOW_VEHICLE_CAM_VIEW_MODE sort (just before SET_GAMEPLAY_CAM_SHAKE_AMPLITUDE),
// one taking an int the scripts pass as 0, 1 or 2, the other a bool.
inline constexpr nat::native cam_view_mode_a = {"_0x45F06CF45EEF51DA (view mode?)", 0x45F06CF45EEF51DAull, 0x03CD7460u, 1, 0, "placement"};
inline constexpr nat::native cam_view_mode_b = {"_0x71172154609F503F (first person flag?)", 0x71172154609F503Full, 0x03CD7410u, 1, 0, "placement"};
inline int g_view_mode = 4;
inline bool g_view_flag = false;

// ---------------------------------------------------------------- more actions (most experimental)

inline void heal() {
    const auto me = g_me.me();
    const uint64_t hp = static_cast<uint64_t>(g_me.max_health > 0 ? g_me.max_health : 200);
    // SET_ENTITY_HEALTH(entity, health, killer (2 slots, none), bool, bool).
    g_ch.fire(find("SET_ENTITY_HEALTH"), {me[0], me[1], hp, 0, 0, 0, 0});
}

inline void clean_player() {
    const auto me = g_me.me();
    g_ch.fire(find("CLEAR_PED_BLOOD_DAMAGE"), me);
    g_ch.fire(find("CLEAR_PED_WETNESS"), me);
    g_ch.fire(find("CLEAR_PED_ENV_DIRT"), me);
}

inline vec ahead(float metres) {
    const float r = g_me.heading * 3.14159265f / 180.0f;
    return {g_me.pos.x - std::sin(r) * metres, g_me.pos.y + std::cos(r) * metres, g_me.pos.z};
}

inline void doors(bool open) {
    const auto car = g_me.car();
    if (open)
        for (uint64_t door = 0; door < 6; ++door)
            g_ch.fire(find("SET_VEHICLE_DOOR_CONTROL"), {car[0], car[1], door, 1, f32(1.0f)});
    else
        g_ch.fire(find("SET_VEHICLE_DOORS_SHUT"), {car[0], car[1], 0});
}

// The model of what the player aims at (a vehicle, ped or object), saved like a vehicle's.
inline uint64_t g_aim_out[4] = {0, 0, 0, 0};
struct aim_saver {
    int step = 0, slot = -1;
    std::string note;
    void start() {
        if (step) return;
        g_aim_out[0] = g_aim_out[1] = 0;
        slot = g_ch.post(find("GET_ENTITY_PLAYER_IS_FREE_AIMING_AT"), {g_me.player, reinterpret_cast<uint64_t>(g_aim_out)});
        step = 1;
    }
    void tick() {
        if (!step || slot < 0) return;
        const uint32_t st = g_ch.state(slot);
        if (st != tr::DONE && st != tr::FAILED) return;
        const uint64_t r0 = g_ch.rets(slot)[0];
        g_ch.free(slot);
        slot = -1;
        if (st == tr::FAILED) { note = "refused"; step = 0; return; }
        if (step == 1) {
            if (!static_cast<uint32_t>(r0) || !(g_aim_out[0] | g_aim_out[1])) { note = "not aiming at anything"; step = 0; return; }
            slot = g_ch.post(find("GET_ENTITY_MODEL"), {g_aim_out[0], g_aim_out[1]});
            step = 2;
        } else {
            if (r0) {
                saved_model m = {};
                m.model = r0;
                sprintf_s(m.name, "aimed %zu", g_models.size() + 1);
                g_models.push_back(m);
                g_models_dirty = true;
                note = "saved the model of what you aim at";
            } else {
                note = "no model";
            }
            step = 0;
        }
    }
};
inline aim_saver g_aim;

inline int g_bodyguard_step = 0;
inline int g_bodyguard_slot = -1;
inline void bodyguard_last() {
    if (!(g_peds.ped[0] | g_peds.ped[1])) return;
    // Joins the player's group (GET_PED_GROUP_INDEX of the player ped -> SET_PED_AS_GROUP_MEMBER(ped, group)).
    g_bodyguard_step = 1;
}

inline void bodyguard_tick() {
    if (!g_bodyguard_step) return;
    if (g_bodyguard_slot < 0) {
        g_bodyguard_slot = g_ch.post(find("GET_PED_GROUP_INDEX"), g_me.me());
        return;
    }
    const uint32_t st = g_ch.state(g_bodyguard_slot);
    if (st != tr::DONE && st != tr::FAILED) return;
    const uint64_t g0 = g_ch.rets(g_bodyguard_slot)[0], g1 = g_ch.rets(g_bodyguard_slot)[1];
    g_ch.free(g_bodyguard_slot);
    g_bodyguard_slot = -1;
    g_bodyguard_step = 0;
    if (st == tr::DONE && (g0 | g1))
        g_ch.fire(find("SET_PED_AS_GROUP_MEMBER"), {g_peds.ped[0], g_peds.ped[1], g0, g1});
}

// Noclip: the player (or the vehicle they sit in, when turned on) frozen and without collision, moved each frame along
// the gameplay camera's direction (GET_GAMEPLAY_CAM_ROT, rotation order 2: x pitch, z yaw in degrees). Keys: W/S, A/D,
// Space up, Ctrl down, Shift faster. A pad (larp API version 4): left stick moves, the right stick turns the camera as
// ever, right trigger up, left trigger down, A held faster.
struct noclip_pad {
    float lt = 0, rt = 0, lx = 0, ly = 0;
    bool fast = false;
};
struct noclip_state {
    bool on = false;
    uint64_t what[2] = {0, 0}; // the entity flying: the player, or their vehicle
    uint64_t who[2] = {0, 0};  // the player's ped when turned on (another one later: turned off)
    vec at;
    poller cam;
    vec rot;
    DWORD last = 0;
    void freeze(const uint64_t *e, bool fly) {
        g_ch.fire(find("FREEZE_ENTITY_POSITION"), {e[0], e[1], fly ? 1ull : 0ull});
        g_ch.fire(find("SET_ENTITY_COLLISION"), {e[0], e[1], fly ? 0ull : 1ull, 1, 0});
    }
    void set(bool want) {
        if (want == on || (want && !g_me.have)) return;
        on = want;
        if (on) {
            const auto e = g_me.in_vehicle ? g_me.car() : g_me.me();
            what[0] = e[0]; what[1] = e[1];
            who[0] = g_me.ped[0]; who[1] = g_me.ped[1];
            at = g_me.pos;
        }
        freeze(what, on);
        last = GetTickCount();
    }
    // `down(vk)`: whether a key is held; `pad`: the controller's sticks, triggers and A.
    template <class Down> void tick(Down down, const noclip_pad &pad = {}) {
        if (!on) return;
        // Became someone else (or the player was remade): the old one lets go; flying stops.
        if (g_me.have && (g_me.ped[0] != who[0] || g_me.ped[1] != who[1])) { set(false); return; }
        if (cam.step(find("GET_GAMEPLAY_CAM_ROT"), {2}, 50))
            rot = unpack(cam.r);
        const DWORD now = GetTickCount();
        const float dt = std::min(0.25f, (now - last) / 1000.0f);
        last = now;
        const float speed = down(VK_SHIFT) || pad.fast ? 40.0f : 10.0f;
        const float yaw = rot.z * 3.14159265f / 180.0f, pitch = rot.x * 3.14159265f / 180.0f;
        const vec fwd = {-std::sin(yaw) * std::cos(pitch), std::cos(yaw) * std::cos(pitch), std::sin(pitch)};
        const vec right = {std::cos(yaw), std::sin(yaw), 0};
        auto dead = [](float v) { return std::fabs(v) < 0.15f ? 0.0f : v; };
        float f = dead(pad.ly), r = dead(pad.lx), u = dead(pad.rt) - dead(pad.lt);
        if (down('W')) f += 1;
        if (down('S')) f -= 1;
        if (down('D')) r += 1;
        if (down('A')) r -= 1;
        if (down(VK_SPACE)) u += 1;
        if (down(VK_CONTROL)) u -= 1;
        f = std::clamp(f, -1.0f, 1.0f);
        r = std::clamp(r, -1.0f, 1.0f);
        u = std::clamp(u, -1.0f, 1.0f);
        if (f == 0 && r == 0 && u == 0) return;
        const vec d = {fwd.x * f + right.x * r, fwd.y * f + right.y * r, fwd.z * f + u};
        at.x += d.x * speed * dt;
        at.y += d.y * speed * dt;
        at.z += d.z * speed * dt;
        std::vector<uint64_t> a = {what[0], what[1]};
        pack(a, at);
        // The tail the title's scripts pass: 0, 1, 1, 0, -1.0.
        a.push_back(0);
        a.push_back(1);
        a.push_back(1);
        a.push_back(0);
        a.push_back(f32(-1.0f));
        g_ch.fire(find("SET_ENTITY_COORDS"), a);
    }
};
inline noclip_state g_noclip;

// The nearest vehicle (experimental), then the driver seat.
struct nearest_car {
    int slot = -1;
    std::string note;
    void start() {
        if (slot >= 0 || !g_me.have) return;
        // GET_CLOSEST_VEHICLE(position (2 slots), radius, model (0: any), flags) (natives2: from its handler).
        std::vector<uint64_t> a;
        pack(a, g_me.pos);
        a.push_back(f32(50.0f));
        a.push_back(0);
        a.push_back(70);
        slot = g_ch.post(find("GET_CLOSEST_VEHICLE"), a);
    }
    void tick() {
        if (slot < 0) return;
        const uint32_t st = g_ch.state(slot);
        if (st != tr::DONE && st != tr::FAILED) return;
        const uint64_t r0 = g_ch.rets(slot)[0], r1 = g_ch.rets(slot)[1];
        g_ch.free(slot);
        slot = -1;
        if (st == tr::DONE && (r0 | r1)) {
            g_ch.fire(find("SET_PED_INTO_VEHICLE"), {g_me.ped[0], g_me.ped[1], r0, r1, static_cast<uint64_t>(-1)});
            note = "in the nearest vehicle";
        } else {
            note = "no vehicle within 50 m";
        }
    }
};
inline nearest_car g_nearest;

inline uint64_t g_become_model = 0;
inline DWORD g_become_until = 0;
inline poller g_become_loaded;
// Becomes the model (SET_PLAYER_MODEL(player index, model, bool), synchronous: natives2 from its handler).
inline void become(uint64_t model) {
    g_ch.fire(find("REQUEST_MODEL"), {model, 0});
    g_become_model = model;
    g_become_until = GetTickCount() + 5000;
}
inline void become_tick() {
    if (!g_become_model) return;
    if (GetTickCount() > g_become_until) { g_become_model = 0; return; }
    if (g_become_loaded.step(find("HAS_MODEL_LOADED"), {g_become_model}, 100) && static_cast<uint32_t>(g_become_loaded.r[0])) {
        g_ch.fire(find("SET_PLAYER_MODEL"), {g_me.player, g_become_model, 0});
        g_ch.fire(find("SET_MODEL_AS_NO_LONGER_NEEDED"), {g_become_model});
        g_become_model = 0;
    }
}

// Outfits: the scripts dress characters with _SET_PERSCHAR_OUTFIT(definition, outfit) (natives2 outfits.md).
inline char g_outfit_hex[16] = "";

// Outfit presets: the (character definition, outfit) pairs the game's scripts use with literal values (natives2 outfits.md).
// The outfit names are not known (no string hashes to them), so they are numbered.
struct outfit_preset { const char *label; const char *perschar; uint32_t def; uint32_t outfit; };
inline constexpr outfit_preset outfit_presets[] = {
    {"Cal - Outfit 1", "Cal", 0xF7550E55u, 0xEEC80DEDu},
    {"Cal - Outfit 2", "Cal", 0xF7550E55u, 0x12582396u},
    {"Drequan - Outfit 1", "drequan", 0x1FEF187Bu, 0x42DDCBA6u},
    {"Tattoo Store Clerk 2 - Outfit 1", "nm_04_tattoo_store_clerk_2", 0xF501E06Fu, 0x6F814B27u},
    {"Tattoo Store Clerk 2 - Outfit 2", "nm_04_tattoo_store_clerk_2", 0xF501E06Fu, 0xDC7E739Bu},
    {"Tattoo Store Clerk 3 - Outfit 1", "nm_04_tattoo_store_clerk_3", 0xB9846975u, 0x88E6CA21u},
    {"Tattoo Store Clerk 3 - Outfit 2", "nm_04_tattoo_store_clerk_3", 0xB9846975u, 0xDC7E739Bu},
    {"Miss Mojo (Dog) - Outfit 1", "NB_15B_Y_Hotel_Miss_Mojo_dog_1", 0x6EA916DAu, 0x99CD8A1Fu},
};
inline constexpr uint32_t perschar_jason = 0x072B3FF4u, perschar_lucia = 0xD058819Fu;

// The player characters' current outfits (_GET_PERSCHAR_OUTFIT(definition)), read only while the Outfits page is open.
struct outfit_state {
    poller jason, lucia;
    uint32_t now_jason = 0, now_lucia = 0;
    uint32_t saved_jason[3] = {}, saved_lucia[3] = {};
    DWORD watch_until = 0;
    void tick() {
        const bool on = GetTickCount() < watch_until;
        if (jason.step(find("_GET_PERSCHAR_OUTFIT"), {perschar_jason}, 1000, on)) now_jason = static_cast<uint32_t>(jason.r[0]);
        if (lucia.step(find("_GET_PERSCHAR_OUTFIT"), {perschar_lucia}, 1000, on)) now_lucia = static_cast<uint32_t>(lucia.r[0]);
    }
};
inline outfit_state g_outfits;
inline void set_outfit(uint32_t def, uint32_t outfit) {
    if (outfit) g_ch.fire(find("_SET_PERSCHAR_OUTFIT"), {def, outfit});
}
// Numbered outfits (fork-review/clothes): outfit hash = joaat("outfit_NN"), outfit_00 the default; a model has only some.
inline uint32_t outfit_hash(int n) {
    char b[16];
    sprintf_s(b, "outfit_%02d", n);
    return joaat(b);
}
// The ped outfit request (clothes.md: _0x0D705C30D6E46F42(ped (2), outfit, CancellationToken, call site) -> Task; the
// library's "set ped outfit" (native.ysc.cs func_00E5A3) on live peds). Experimental.
inline constexpr nat::native ped_outfit_async = {"_0x0D705C30D6E46F42 (ped outfit)", 0x0D705C30D6E46F42ull, 0x03E8F640u, 5, 1, "clothes.md"};
inline void ped_outfit(const uint64_t ped[2], uint32_t outfit) {
    if (ped[0] | ped[1]) g_ch.fire(&ped_outfit_async, {ped[0], ped[1], outfit, 0, 2811});
}
inline int g_outfit_jason = 0, g_outfit_lucia = 0, g_outfit_ped = 0, g_outfit_me = 0;

// Outfit scanner: which outfits Jason's and Lucia's definitions accept. Each candidate is set with
// _SET_PERSCHAR_OUTFIT and read back with _GET_PERSCHAR_OUTFIT (the setter leaves an outfit the model does not have
// alone: clothes.md); the original is put back at the end. Candidates: outfit_00..outfit_99 and named guesses
// (shower, towel, nude, underwear, swim...), none of them known to exist.
struct outfit_candidate { const char *name; uint32_t hash; };
inline std::vector<outfit_candidate> outfit_candidates() {
    static const char *named[] = {"outfit_shower", "outfit_towel", "outfit_nude", "outfit_naked", "outfit_underwear", "outfit_bathroom",
                                  "outfit_swim", "outfit_swimwear", "outfit_bikini", "outfit_sleep", "outfit_bed", "outfit_intimacy",
                                  "shower", "towel", "nude", "naked", "underwear", "bathroom", "swimwear", "bikini", "outfit_default"};
    static char numbered[100][12];
    std::vector<outfit_candidate> v;
    for (int n = 0; n < 100; ++n) {
        sprintf_s(numbered[n], "outfit_%02d", n);
        v.push_back({numbered[n], joaat(numbered[n])});
    }
    for (const char *n : named) v.push_back({n, joaat(n)});
    return v;
}
struct outfit_found { uint32_t def; const char *who; const char *name; uint32_t hash; };
struct outfit_scanner {
    int step = -1;        // index into the work list; -1 idle
    bool reading = false;
    int slot = -1;
    DWORD next = 0;
    std::vector<outfit_candidate> cand;
    uint32_t original[2] = {0, 0};
    std::vector<outfit_found> found;
    std::string note;
    static constexpr uint32_t defs[2] = {perschar_jason, perschar_lucia};
    void start() {
        if (step >= 0) return;
        cand = outfit_candidates();
        found.clear();
        original[0] = g_outfits.now_jason;
        original[1] = g_outfits.now_lucia;
        step = 0;
        reading = false;
        next = GetTickCount();
        note = "scanning...";
    }
    void tick() {
        if (step < 0) return;
        const int total = static_cast<int>(cand.size()) * 2;
        if (step >= total) {
            for (int w = 0; w < 2; ++w) set_outfit(defs[w], original[w]);
            char b[64];
            sprintf_s(b, "done: %zu accepted", found.size());
            note = b;
            step = -1;
            return;
        }
        const int who = step / static_cast<int>(cand.size());
        const auto &c = cand[step % cand.size()];
        if (slot >= 0) {
            const uint32_t st = g_ch.state(slot);
            if (st != tr::DONE && st != tr::FAILED) return;
            const uint32_t got = static_cast<uint32_t>(g_ch.rets(slot)[0]);
            g_ch.free(slot);
            slot = -1;
            if (st == tr::DONE && got == c.hash)
                found.push_back({defs[who], who ? "Lucia" : "Jason", c.name, c.hash});
            ++step;
            reading = false;
            return;
        }
        if (GetTickCount() < next) return;
        if (!reading) {
            set_outfit(defs[who], c.hash);
            reading = true;
            next = GetTickCount() + 120;
            return;
        }
        slot = g_ch.post(find("_GET_PERSCHAR_OUTFIT"), {defs[who]});
    }
};
inline outfit_scanner g_outfit_scan;

// From the live capture (fork-review/clothes2): the shower's look without the scene (script 0x1479ADC58CAF229C:
// SET_PED_WETNESS_HEIGHT(ped, 1.0) and _0xFD9C071918446FC4(ped, 1.0); off: CLEAR_PED_WETNESS), and the characters'
// remembered head slots (hats/glasses: _0xABA6395F01117A29 get, _0x43B461B03BE025BF clear, _0x0FE70805F79483CA set;
// Player_Jason / Player_Lucia only; slot 0 = the hat slot the store used).
inline constexpr nat::native ped_wet_amount = {"_0xFD9C071918446FC4 (wetness amount)", 0xFD9C071918446FC4ull, 0x04BDABB0u, 3, 0, "clothes2"};
inline constexpr nat::native head_slot_clear = {"_0x43B461B03BE025BF (head slot clear)", 0x43B461B03BE025BFull, 0x03E83310u, 2, 0, "clothes2"};
inline constexpr nat::native head_slot_set = {"_0x0FE70805F79483CA (head slot set)", 0x0FE70805F79483CAull, 0x03E8ED30u, 3, 1, "clothes2"};
inline void wet_look(bool on) {
    if (!g_me.have) return;
    if (on) {
        g_ch.fire(find("SET_PED_WETNESS_HEIGHT"), {g_me.ped[0], g_me.ped[1], f32(1.0f)});
        g_ch.fire(&ped_wet_amount, {g_me.ped[0], g_me.ped[1], f32(1.0f)});
    } else {
        g_ch.fire(find("CLEAR_PED_WETNESS"), {g_me.ped[0], g_me.ped[1]});
    }
}
inline bool g_wet = false;
// Items the store put on in the capture (fork-review/clothes2 items_seen): only the hat goes through a native.
struct seen_item { const char *label; uint32_t key; };
inline constexpr seen_item seen_hats[] = {{"Store Hat (bought in the capture)", 0x507530EDu}};

// Plays a cheat code of the game's own: with the phone out, LB+RB held, the D-pad sequence (natives3 cheats.md: presses
// under 3 s apart, from an empty history). The host presses the buttons (VICTORY_TRAINER_PAD=1). Optionally D-pad up first
// to take the phone out (a guess: GTA's phone button).
struct cheat_player {
    std::string seq;
    std::string note;
    bool phone_first = false;
    int step = -1;      // -1 idle
    DWORD next = 0;
    void start(const char *s, const char *label) {
        if (step >= 0 || !s || !*s) return;
        seq = s;
        step = 0;
        next = GetTickCount() + 400; // the menu closes first
        note = std::string("entering ") + label + "...";
    }
    static uint32_t dir(char c) {
        switch (c) {
        case 'U': return 0x40; case 'D': return 0x80; case 'L': return 0x100; case 'R': return 0x200;
        }
        return 0;
    }
    // Steps: [phone: up 150 ms, wait 1200 ms], hold LB+RB 300 ms, then per direction: pressed 120 ms, released 150 ms.
    void tick() {
        if (step < 0) return;
        const DWORD now = GetTickCount();
        if (now < next) return;
        constexpr uint32_t shoulders = 0x400 | 0x800;
        const int phone = phone_first ? 2 : 0;
        if (step < phone) {
            g_ch.set_pad_press(step == 0 ? 0x40u : 0u);
            next = now + (step == 0 ? 150 : 1200);
            ++step;
            return;
        }
        const int k = step - phone;
        if (k == 0) {
            g_ch.set_pad_press(shoulders);
            next = now + 300;
        } else if (k <= static_cast<int>(seq.size()) * 2) {
            const int i = (k - 1) / 2;
            const bool down = (k - 1) % 2 == 0;
            g_ch.set_pad_press(shoulders | (down ? dir(seq[i]) : 0u));
            next = now + (down ? 120 : 150);
        } else {
            g_ch.set_pad_press(0);
            note = "code entered";
            step = -1;
            return;
        }
        ++step;
    }
};
inline cheat_player g_cheat;
// The host presses the cheat codes' buttons (larp 3's pad_press, or a host with VICTORY_TRAINER_PAD=1): set by the host.
inline bool g_can_press_pad = false;

// Reads what decides whether money can be had: the unlock the cheat script checks before it applies a cheat
// (UNLOCK_IS_UNLOCKED(0xCA39875F, 0), c3607fd5 at 0x9b318), the money cheat's own unlock (unlock_cheat_playercash
// 0x7F287FC1, func_09C10E checks it per cheat: natives3/cheats.md 1.6) and the cash your ped carries (GET_PED_MONEY:
// compare with the HUD; chiev-vi found it to be a ped's loot cash, not the balance).
struct money_check {
    int unlock = -1, cash = -1, cash_cheat = -1;
    std::string note;
    void start() {
        if (unlock >= 0 || cash >= 0 || cash_cheat >= 0 || !g_me.have) return;
        unlock = g_ch.post(find("UNLOCK_IS_UNLOCKED"), {0xCA39875Full, 0});
        cash_cheat = g_ch.post(find("UNLOCK_IS_UNLOCKED"), {0x7F287FC1ull, 0});
        cash = g_ch.post(find("GET_PED_MONEY"), {g_me.ped[0], g_me.ped[1]});
        note = "reading...";
    }
    void tick() {
        if (unlock < 0 && cash < 0 && cash_cheat < 0) return;
        for (int s : {unlock, cash, cash_cheat}) {
            const uint32_t st = g_ch.state(s);
            if (s >= 0 && st != tr::DONE && st != tr::FAILED) return;
        }
        auto read = [](int &s, const char *what) -> std::string {
            if (s < 0) return std::string(what) + " not read";
            const bool ok = g_ch.state(s) == tr::DONE;
            const uint64_t r = g_ch.rets(s)[0];
            g_ch.free(s);
            s = -1;
            if (!ok) return std::string(what) + " refused";
            return std::string(what) + " " + std::to_string(static_cast<int32_t>(r));
        };
        std::string a = read(unlock, "cheat unlock");
        std::string c = read(cash_cheat, "money cheat unlock");
        std::string b = read(cash, "ped cash $");
        if (a == "cheat unlock 1") a = "cheats unlocked: yes";
        else if (a == "cheat unlock 0") a = "cheats unlocked: no (codes may do nothing)";
        if (c == "money cheat unlock 1") c = "money cheat unlocked: yes";
        else if (c == "money cheat unlock 0") c = "money cheat unlocked: no (its code does nothing)";
        note = a + ", " + c + ", " + b;
    }
};
inline money_check g_money;
// Max loot cash on your own ped (SET_PED_MONEY takes a u16: 65,535 at most).
inline void max_ped_money() {
    if (!g_me.have) return;
    g_ch.fire(find("SET_PED_MONEY"), {g_me.ped[0], g_me.ped[1], 65535});
    g_money.note = "ped cash set to $65,535: see whether the HUD changed";
}

inline void delete_last_ped() {
    if (!(g_peds.ped[0] | g_peds.ped[1])) return;
    static uint64_t handle[2];
    handle[0] = g_peds.ped[0];
    handle[1] = g_peds.ped[1];
    g_ch.fire(find("DELETE_ENTITY"), {reinterpret_cast<uint64_t>(handle)});
    g_peds.ped[0] = g_peds.ped[1] = 0;
}

// ---------------------------------------------------------------- dev: call any native

// Arguments: space separated; "ped", "veh", "pos" (2 slots each), "f:1.5", "i:3" or a plain integer, "h:name"
// (joaat), "0x..." raw, "s:text" (pointer to the slot's text; one per call).
inline void dev_call() {
    const nat::native *n = find(g_m.dev_name);
    if (!n) {
        g_m.dev_result = "no native of that name in the table";
        return;
    }
    std::vector<uint64_t> a;
    std::string text;
    int text_arg = -1;
    char buf[sizeof(g_m.dev_args)];
    strcpy_s(buf, g_m.dev_args);
    char *ctx = nullptr;
    for (char *t = strtok_s(buf, " ", &ctx); t; t = strtok_s(nullptr, " ", &ctx)) {
        if (!std::strcmp(t, "ped")) { a.push_back(g_me.ped[0]); a.push_back(g_me.ped[1]); }
        else if (!std::strcmp(t, "veh")) { a.push_back(g_me.veh[0]); a.push_back(g_me.veh[1]); }
        else if (!std::strcmp(t, "pos")) pack(a, g_me.pos);
        else if (!std::strncmp(t, "f:", 2)) a.push_back(f32(static_cast<float>(std::atof(t + 2))));
        else if (!std::strncmp(t, "i:", 2)) a.push_back(static_cast<uint64_t>(std::strtoll(t + 2, nullptr, 0)));
        else if (!std::strncmp(t, "h:", 2)) a.push_back(joaat(t + 2));
        else if (!std::strncmp(t, "s:", 2)) { text = t + 2; text_arg = static_cast<int>(a.size()); a.push_back(0); }
        else a.push_back(static_cast<uint64_t>(std::strtoll(t, nullptr, 0)));
    }
    if (n->argc && a.size() != n->argc) {
        char m[96];
        sprintf_s(m, "%s takes %u slots, %zu given", n->name, n->argc, a.size());
        g_m.dev_result = m;
        return;
    }
    if (g_m.dev_slot >= 0)
        g_ch.free(g_m.dev_slot);
    g_m.dev_slot = g_ch.post(n, a, text.empty() ? nullptr : text.c_str(), text_arg);
    g_m.dev_result = g_m.dev_slot < 0 ? "not posted (no channel or no free slot)" : "posted...";
}

inline void dev_poll() {
    if (g_m.dev_slot < 0)
        return;
    const uint32_t st = g_ch.state(g_m.dev_slot);
    if (st != tr::DONE && st != tr::FAILED)
        return;
    char m[512];
    if (st == tr::FAILED) {
        sprintf_s(m, "refused by the host (error %u: 1 = not a native at that offset)", g_ch.b->s[g_m.dev_slot].error);
    } else {
        const uint64_t *r = g_ch.rets(g_m.dev_slot);
        sprintf_s(m, "ret: %llx %llx %llx %llx | as floats %.3f %.3f %.3f | as int %d",
                  (unsigned long long)r[0], (unsigned long long)r[1], (unsigned long long)r[2], (unsigned long long)r[3],
                  as_f32(r[0]), as_f32(r[0] >> 32), as_f32(r[1]), static_cast<int32_t>(r[0]));
    }
    g_m.dev_result = m;
    g_ch.free(g_m.dev_slot);
    g_m.dev_slot = -1;
}

// ---------------------------------------------------------------- per frame (from the overlay event)

inline void frame() {
    if (!g_ch.get())
        return;
    g_ch.reap();
    g_me.poll();
    dev_poll();
    waypoint_step();
    g_spawn.tick();
    g_peds.tick();
    g_aim.tick();
    bodyguard_tick();
    g_nearest.tick();
    become_tick();
    g_outfits.tick();
    g_cheat.tick();
    g_money.tick();
    g_outfit_scan.tick();
    drain_queue();
    const auto me = g_me.me();
    const auto car = g_me.car();
    const bool p = g_me.have, v = g_me.have && g_me.in_vehicle, x = g_m.experimental;
    // Held states (called again every few hundred ms, or each tick for the per-frame density setters).
    // God Mode: the damage flag (SET_ENTITY_CAN_BE_DAMAGED(ped, 0)), set back once when it goes off. SET_ENTITY_INVINCIBLE
    // on a ped is kept per calling script and stayed on after its off (vi_self.hpp protected_now, 2026-12-07).
    g_m.h_god.set(find("SET_ENTITY_CAN_BE_DAMAGED"), g_m.god && p, {me[0], me[1], 0}, 500);
    {
        static bool was_god = false;
        if (was_god && !g_m.god && p) g_ch.fire(find("SET_ENTITY_CAN_BE_DAMAGED"), {me[0], me[1], 1});
        if (p) was_god = g_m.god;
    }
    g_m.h_never.set(find("SET_MAX_WANTED_LEVEL"), g_m.never_wanted, {0}, 1000);
    g_m.h_never_clear.set(find("CLEAR_PLAYER_WANTED_LEVEL"), g_m.never_wanted && p, me, 1000);
    g_m.h_stamina.set(find("_RESTORE_PED_STAMINA"), g_m.stamina && p && x, {me[0], me[1], f32(100.0f)}, 1000);
    g_m.h_proofs.set(find("SET_ENTITY_PROOFS"), g_m.proofs && p && x,
                     {me[0], me[1], static_cast<uint64_t>(g_m.proof_bits), 0}, 1000);
    g_m.h_clip.set(find("_SET_PED_INFINITE_AMMO_CLIP"), g_m.infinite_clip && p && x, {me[0], me[1], 1}, 1000);
    g_m.h_car_god.set(find("SET_ENTITY_INVINCIBLE"), g_m.car_god && v, {car[0], car[1], 1}, 500);
    g_m.h_car_dmg.set(find("SET_VEHICLE_CAN_BE_VISIBLY_DAMAGED"), g_m.car_god && v, {car[0], car[1], 0}, 1000);
    g_m.h_car_tyres.set(find("SET_VEHICLE_TYRES_CAN_BURST"), g_m.car_god && v, {car[0], car[1], 0}, 1000);
    g_m.h_auto_heal.set(find("SET_ENTITY_HEALTH"), g_m.auto_heal && p && x,
                        {me[0], me[1], static_cast<uint64_t>(g_me.max_health > 0 ? g_me.max_health : 200), 0, 0, 0, 0}, 1000);
    g_m.h_no_drain.set(find("_SET_STAMINA_DEPLETION_MULTIPLIER"), g_m.no_drain && p && x, {me[0], me[1], f32(0.0f)}, 1000);
    g_m.h_auto_repair.set(find("SET_VEHICLE_FIXED"), g_m.auto_repair && v, car, 2000);
    g_m.h_stay_on_bike.set(find("SET_PED_CAN_BE_KNOCKED_OFF_VEHICLE"), g_m.stay_on_bike && p && x, {me[0], me[1], 1}, 2000);
    const bool d = g_m.density;
    g_m.h_peds_a.set(find("_SET_AMBIENT_PED_DENSITY_MULTIPLIER_THIS_FRAME"), d, {f32(g_m.peds)}, 1);
    g_m.h_peds_s.set(find("SET_SCENARIO_PED_DENSITY_MULTIPLIER_THIS_FRAME"), d, {f32(g_m.peds)}, 1);
    g_m.h_veh.set(find("SET_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME"), d, {f32(g_m.vehicles)}, 1);
    g_m.h_veh_r.set(find("SET_RANDOM_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME"), d, {f32(g_m.vehicles)}, 1);
    g_m.h_veh_p.set(find("SET_PARKED_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME"), d, {f32(g_m.vehicles)}, 1);
}

// ---------------------------------------------------------------- the tab

inline void draw(reshade::api::effect_runtime *rt) {
    if (!g_models_loaded)
        load_models(rt);
    if (g_models_dirty) {
        save_models(rt);
        g_models_dirty = false;
    }
    tr::block *b = g_ch.get();
    if (!b) {
        ImGui::TextColored(ImVec4(1, .75f, .35f, 1), "Trainer channel not found: start the host with VICTORY_TRAINER=1.");
        return;
    }
    ImGui::Text("Channel %s | %llu calls, %llu refused | player %s at %.1f %.1f %.1f | %s | wanted %d",
                b->ready.load() ? "ready" : "waiting", (unsigned long long)b->calls, (unsigned long long)b->refused,
                g_me.have ? "found" : "not found yet", g_me.pos.x, g_me.pos.y, g_me.pos.z,
                g_me.in_vehicle ? "in a vehicle" : "on foot", g_me.wanted);
    ImGui::Checkbox("Experimental (natives not confirmed yet: may crash the game)", &g_m.experimental);
    const auto me = g_me.me();
    const auto car = g_me.car();

    if (ImGui::CollapsingHeader("Player options", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::Checkbox("God mode", &g_m.god);
        ImGui::SameLine(0, -1);
        ImGui::Checkbox("Never wanted", &g_m.never_wanted);
        ImGui::SameLine(0, -1);
        if (action("Clear wanted level", find("CLEAR_PLAYER_WANTED_LEVEL")))
            g_ch.fire(find("CLEAR_PLAYER_WANTED_LEVEL"), me);
        if (ImGui::Checkbox("Invisible", &g_m.invisible))
            g_ch.fire(find("SET_ENTITY_VISIBLE"), {me[0], me[1], g_m.invisible ? 0ull : 1ull});
        ImGui::SameLine(0, -1);
        if (ImGui::Checkbox("Frozen", &g_m.frozen))
            g_ch.fire(find("FREEZE_ENTITY_POSITION"), {me[0], me[1], g_m.frozen ? 1ull : 0ull});
        ImGui::SameLine(0, -1);
        if (ImGui::Checkbox("No ragdoll", &g_m.no_ragdoll))
            g_ch.fire(find("SET_PED_CAN_RAGDOLL"), {me[0], me[1], g_m.no_ragdoll ? 0ull : 1ull});
        ImGui::BeginDisabled(!g_m.experimental);
        ImGui::Checkbox("Unlimited stamina (exp.)", &g_m.stamina);
        ImGui::SameLine(0, -1);
        ImGui::Checkbox("Proofs (exp.)", &g_m.proofs);
        ImGui::SameLine(0, -1);
        ImGui::SliderInt("bits", &g_m.proof_bits, 0, 255, "0x%02X", 0);
        ImGui::EndDisabled();
    }

    if (ImGui::CollapsingHeader("Teleport", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::BeginDisabled(g_m.wp_step != 0);
        if (action("Teleport to waypoint", find("_GET_WAYPOINT_COORDS"), false))
            g_m.wp_step = 1;
        ImGui::EndDisabled();
        ImGui::SameLine(0, -1);
        ImGui::TextDisabled(g_m.wp_step ? "(going...)" : "(needs Experimental; places a waypoint on the map first)");
        ImGui::InputFloat3("X Y Z", g_m.tp, "%.1f", 0);
        if (action("Teleport to X Y Z", find("SET_ENTITY_COORDS")))
            teleport({g_m.tp[0], g_m.tp[1], g_m.tp[2]});
        ImGui::SameLine(0, -1);
        if (ImGui::Button("Use my position", ImVec2(0, 0))) {
            g_m.tp[0] = g_me.pos.x; g_m.tp[1] = g_me.pos.y; g_m.tp[2] = g_me.pos.z;
        }
        ImGui::SameLine(0, -1);
        if (ImGui::Button("Save position", ImVec2(0, 0)) && g_me.have)
            g_m.saved.push_back(g_me.pos);
        for (size_t i = 0; i < g_m.saved.size(); ++i) {
            char l[96];
            sprintf_s(l, "%zu: %.1f %.1f %.1f##saved", i + 1, g_m.saved[i].x, g_m.saved[i].y, g_m.saved[i].z);
            if (ImGui::Selectable(l, false, 0, ImVec2(0, 0))) {
                g_m.tp[0] = g_m.saved[i].x; g_m.tp[1] = g_m.saved[i].y; g_m.tp[2] = g_m.saved[i].z;
            }
        }
    }

    if (ImGui::CollapsingHeader("Vehicle options")) {
        if (!g_me.in_vehicle)
            ImGui::TextDisabled("Get into a vehicle for these.");
        ImGui::Checkbox("Vehicle god mode", &g_m.car_god);
        if (action("Repair", find("SET_VEHICLE_FIXED"), true, true))
            g_ch.fire(find("SET_VEHICLE_FIXED"), car);
        ImGui::SameLine(0, -1);
        if (action("Wash", find("SET_VEHICLE_DIRT_LEVEL"), true, true))
            g_ch.fire(find("SET_VEHICLE_DIRT_LEVEL"), {car[0], car[1], f32(0.0f)});
        ImGui::SameLine(0, -1);
        if (action("Engine on", find("SET_VEHICLE_ENGINE_ON"), true, true))
            g_ch.fire(find("SET_VEHICLE_ENGINE_ON"), {car[0], car[1], 1, 1, 0});
        ImGui::SameLine(0, -1);
        if (action("Lock", find("SET_VEHICLE_DOORS_LOCKED"), true, true))
            g_ch.fire(find("SET_VEHICLE_DOORS_LOCKED"), {car[0], car[1], 2});
        ImGui::SameLine(0, -1);
        if (action("Unlock", find("SET_VEHICLE_DOORS_LOCKED"), true, true))
            g_ch.fire(find("SET_VEHICLE_DOORS_LOCKED"), {car[0], car[1], 1});
        ImGui::SliderFloat("Boost speed (m/s)", &g_m.boost, 5.0f, 120.0f, "%.0f", 0);
        if (action("Boost", find("SET_VEHICLE_FORWARD_SPEED"), true, true))
            g_ch.fire(find("SET_VEHICLE_FORWARD_SPEED"), {car[0], car[1], f32(g_m.boost), 0});
        ImGui::SameLine(0, -1);
        if (action("Stop", find("SET_VEHICLE_FORWARD_SPEED"), true, true))
            g_ch.fire(find("SET_VEHICLE_FORWARD_SPEED"), {car[0], car[1], f32(0.0f), 0});
        if (ImGui::SliderFloat("Top speed modifier", &g_m.top_speed, 1.0f, 5.0f, "%.1f", 0) && g_me.in_vehicle)
            g_ch.fire(find("MODIFY_VEHICLE_TOP_SPEED"), {car[0], car[1], f32(g_m.top_speed)});
        if (action("Delete vehicle", find("DELETE_VEHICLE"), false, true)) {
            g_handle_copy[0] = car[0];
            g_handle_copy[1] = car[1];
            g_ch.fire(find("DELETE_VEHICLE"), {reinterpret_cast<uint64_t>(g_handle_copy)});
        }
        ImGui::Separator();
        ImGui::TextUnformatted("Spawn (experimental: the title's async create native; models taken from vehicles you sit in)");
        if (action("Save this vehicle's model", find("GET_ENTITY_MODEL"), true, true))
            g_model_read.next = 0, g_model_read.step(find("GET_ENTITY_MODEL"), car, 0);
        // (The model read is collected in frame(), saved here on the next draw.)
        ImGui::Checkbox("Put me in it", &g_spawn.warp);
        for (size_t i = 0; i < g_models.size(); ++i) {
            ImGui::PushID(static_cast<int>(i));
            if (ImGui::InputText("##name", g_models[i].name, sizeof(g_models[i].name), 0, nullptr, nullptr))
                save_models(rt);
            ImGui::SameLine(0, -1);
            ImGui::Text("%016llX", (unsigned long long)g_models[i].model);
            ImGui::SameLine(0, -1);
            ImGui::BeginDisabled(!g_m.experimental || !g_me.have || g_spawn.step != 0);
            if (ImGui::Button("Spawn", ImVec2(0, 0)))
                g_spawn.start(g_models[i].model);
            ImGui::EndDisabled();
            ImGui::SameLine(0, -1);
            if (ImGui::Button("Forget", ImVec2(0, 0))) {
                g_models.erase(g_models.begin() + static_cast<long>(i));
                save_models(rt);
                ImGui::PopID();
                break;
            }
            ImGui::PopID();
        }
        if (!g_spawn.note.empty())
            ImGui::TextDisabled("spawn: %s", g_spawn.note.c_str());
        static char by_name[48] = "";
        ImGui::InputText("Model name", by_name, sizeof(by_name), 0, nullptr, nullptr);
        ImGui::SameLine(0, -1);
        ImGui::BeginDisabled(!g_m.experimental || !g_me.have || g_spawn.step != 0 || !by_name[0]);
        if (ImGui::Button("Spawn by name", ImVec2(0, 0)))
            g_spawn.start(model_id(by_name));
        ImGui::SameLine(0, -1);
        if (ImGui::Button("Become", ImVec2(0, 0)))
            become(model_id(by_name));
        ImGui::SameLine(0, -1);
        if (ImGui::Button("Spawn object", ImVec2(0, 0)))
            g_spawn.start(model_id(by_name), true);
        ImGui::EndDisabled();
        if (by_name[0])
            ImGui::TextDisabled("id %016llX (vehicle names known: %zu)", (unsigned long long)model_id(by_name), sizeof(vehicle_models) / sizeof(vehicle_models[0]));
    }

    if (ImGui::CollapsingHeader("Ped spawner")) {
        ImGui::TextDisabled("Spawns a character (3,703 known, by category; the ones the game's scripts use come first). Experimental.");
        static int ped_cat = 0;
        constexpr int ncat = static_cast<int>(sizeof(perschar_categories) / sizeof(perschar_categories[0]));
        for (int c = 0; c < ncat; ++c) {
            if (c % 5) ImGui::SameLine(0, -1);
            if (ImGui::RadioButton(perschar_categories[c], ped_cat == c)) ped_cat = c;
        }
        ImGui::InputText("Search (all categories)", g_ped_filter, sizeof(g_ped_filter), 0, nullptr, nullptr);
        std::string f = g_ped_filter;
        for (auto &c : f) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
        int shown = 0;
        for (int i = 0; i < static_cast<int>(sizeof(perschars) / sizeof(perschars[0])) && shown < 200; ++i) {
            if (f.empty() && std::strcmp(perschars[i].category, perschar_categories[ped_cat]) != 0) continue;
            std::string low = std::string(perschars[i].name) + " " + perschars[i].label;
            for (auto &c : low) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
            if (!f.empty() && low.find(f) == std::string::npos) continue;
            ++shown;
            ImGui::PushID(i);
            ImGui::BeginDisabled(!g_m.experimental || !g_me.have || g_peds.step != 0);
            if (ImGui::Button("Spawn", ImVec2(0, 0))) { g_ped_last = i; g_peds.start(perschars[i].hash, perschars[i].name); }
            ImGui::EndDisabled();
            ImGui::SameLine(0, -1);
            ImGui::Text("%s", perschars[i].label);
            ImGui::SameLine(0, -1);
            ImGui::TextDisabled("%s%s%s", f.empty() ? "" : perschars[i].category, f.empty() ? "" : "  ", perschars[i].name);
            ImGui::PopID();
        }
        if (!g_peds.note.empty())
            ImGui::TextDisabled("ped: %s", g_peds.note.c_str());
    }

    if (ImGui::CollapsingHeader("Outfits (experimental)")) {
        ImGui::TextDisabled("_SET_PERSCHAR_OUTFIT(character, outfit): pick a character in the Ped spawner search, give an outfit hash.");
        ImGui::InputText("Outfit hash (hex)", g_outfit_hex, sizeof(g_outfit_hex), 0, nullptr, nullptr);
        ImGui::BeginDisabled(!g_m.experimental || g_ped_last < 0);
        if (ImGui::Button("Apply to the last chosen character", ImVec2(0, 0)))
            g_ch.fire(find("_SET_PERSCHAR_OUTFIT"), {perschars[g_ped_last].hash, std::strtoull(g_outfit_hex, nullptr, 16)});
        ImGui::EndDisabled();
        if (g_ped_last >= 0)
            ImGui::Text("Character: %s", perschars[g_ped_last].name);
    }

    if (ImGui::CollapsingHeader("Camera (experimental)")) {
        ImGui::TextDisabled("First person: candidates found by where they sit among the camera natives; may do nothing or something else.");
        ImGui::BeginDisabled(!g_m.experimental);
        ImGui::SliderInt("View mode (A)", &g_view_mode, 0, 4, "%d", 0);
        ImGui::SameLine(0, -1);
        if (ImGui::Button("Set (A)", ImVec2(0, 0)))
            g_ch.fire(&cam_view_mode_a, {static_cast<uint64_t>(g_view_mode)});
        if (ImGui::Checkbox("First person flag (B)", &g_view_flag))
            g_ch.fire(&cam_view_mode_b, {g_view_flag ? 1ull : 0ull});
        ImGui::EndDisabled();
    }

    if (ImGui::CollapsingHeader("Weapon options")) {
        ImGui::BeginDisabled(!g_m.experimental);
        ImGui::Checkbox("Infinite clip (exp.)", &g_m.infinite_clip);
        ImGui::EndDisabled();
        ImGui::SliderInt("Ammo", &g_m.ammo_amount, 1, 9999, "%d", 0);
        if (action("Refill all ammo types", find("SET_PED_AMMO_BY_TYPE"))) {
            for (const auto &t : ammo_types)
                g_ch.fire(find("SET_PED_AMMO_BY_TYPE"),
                          {me[0], me[1], t.hash, static_cast<uint64_t>(g_m.ammo_amount), ammo_reason});
        }
        for (const auto &t : ammo_types) {
            ImGui::SameLine(0, -1);
            if (action(t.name, find("SET_PED_AMMO_BY_TYPE")))
                g_ch.fire(find("SET_PED_AMMO_BY_TYPE"), {me[0], me[1], t.hash, static_cast<uint64_t>(g_m.ammo_amount), ammo_reason});
        }
        ImGui::Separator();
        ImGui::TextUnformatted("Give weapons (experimental; names unknown: the hashes the scripts use, most used first)");
        static int weapon_ammo = 999;
        ImGui::SliderInt("Ammo with it", &weapon_ammo, -1, 9999, "%d", 0);
        ImGui::BeginDisabled(!g_m.experimental || !g_me.have);
        if (ImGui::Button("Give all", ImVec2(0, 0)))
            for (const auto &w : weapon_hashes)
                if (w.uses > 0)
                    g_queue.push_back({&give_weapon_async, give_weapon_args(g_me.ped, w.hash, weapon_ammo, false)});
        for (const char *cat : weapon_categories) {
            ImGui::SeparatorText(cat);
            int col = 0;
            for (const auto &w : weapon_hashes) {
                if (std::strcmp(w.category, cat) != 0) continue;
                char l[64];
                sprintf_s(l, "%s##w%08X", w.name, w.hash);
                if (col++ % 3)
                    ImGui::SameLine(0, -1);
                if (ImGui::Button(l, ImVec2(0, 0)))
                    g_ch.fire(&give_weapon_async, give_weapon_args(g_me.ped, w.hash, weapon_ammo, true));
            }
        }
        ImGui::EndDisabled();
    }

    if (ImGui::CollapsingHeader("World options", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::SliderInt("Hour", &g_m.hour, 0, 23, "%d", 0);
        ImGui::SliderInt("Minute", &g_m.minute, 0, 59, "%d", 0);
        if (action("Set time", find("SET_CLOCK_TIME")))
            g_ch.fire(find("SET_CLOCK_TIME"), {static_cast<uint64_t>(g_m.hour), static_cast<uint64_t>(g_m.minute), 0, 0});
        ImGui::SameLine(0, -1);
        if (ImGui::Checkbox("Pause clock", &g_m.clock_paused))
            g_ch.fire(find("PAUSE_CLOCK"), {g_m.clock_paused ? 1ull : 0ull, 0});
        if (ImGui::SliderFloat("Time scale", &g_m.time_scale, 0.1f, 1.0f, "%.2f", 0))
            g_ch.fire(find("SET_TIME_SCALE"), {f32(g_m.time_scale)});
        ImGui::Separator();
        if (ImGui::BeginCombo("Weather", weathers[g_m.weather].name, 0)) {
            for (int i = 0; i < static_cast<int>(sizeof(weathers) / sizeof(weathers[0])); ++i)
                if (ImGui::Selectable(weathers[i].name, i == g_m.weather, 0, ImVec2(0, 0)))
                    g_m.weather = i;
            ImGui::EndCombo();
        }
        ImGui::SliderFloat("Blend (s)", &g_m.weather_secs, 0.0f, 60.0f, "%.0f", 0);
        if (action("Set weather", find("SET_WEATHER_TYPE")))
            g_ch.fire(find("SET_WEATHER_TYPE"), {weathers[g_m.weather].hash, 1, 1, 1, f32(g_m.weather_secs), 0, 1});
        ImGui::SameLine(0, -1);
        if (action("Clear weather override", find("CLEAR_OVERRIDE_WEATHER"))) {
            g_ch.fire(find("CLEAR_OVERRIDE_WEATHER"), {});
            g_ch.fire(find("CLEAR_WEATHER_TYPE_PERSIST"), {});
        }
        ImGui::BeginDisabled(!g_m.experimental);
        if (ImGui::Checkbox("Freeze weather (exp.)", &g_m.weather_frozen))
            g_ch.fire(find("_SET_WEATHER_TYPE_FROZEN"), {g_m.weather_frozen ? 1ull : 0ull});
        ImGui::EndDisabled();
        ImGui::Separator();
        ImGui::Checkbox("Population density override", &g_m.density);
        ImGui::SliderFloat("Peds", &g_m.peds, 0.0f, 1.0f, "%.2f", 0);
        ImGui::SliderFloat("Vehicles", &g_m.vehicles, 0.0f, 1.0f, "%.2f", 0);
        ImGui::SliderFloat("Clear radius (m)", &g_m.clear_radius, 10.0f, 500.0f, "%.0f", 0);
        if (action("Clear area around me", find("CLEAR_AREA"))) {
            std::vector<uint64_t> a;
            pack(a, g_me.pos);
            a.push_back(f32(g_m.clear_radius));
            a.push_back(0x100001);
            g_ch.fire(find("CLEAR_AREA"), a);
        }
    }

    if (ImGui::CollapsingHeader("Developer: call a native")) {
        ImGui::InputText("Native", g_m.dev_name, sizeof(g_m.dev_name), 0, nullptr, nullptr);
        ImGui::InputText("Arguments", g_m.dev_args, sizeof(g_m.dev_args), 0, nullptr, nullptr);
        ImGui::TextDisabled("ped, veh, pos (2 slots each), f:1.5, i:3, h:name (joaat), s:text, 0x...");
        if (const nat::native *n = find(g_m.dev_name))
            ImGui::Text("%s: hash %016llX, rva %08X, %u slots, %u returned (%s)", n->name, (unsigned long long)n->hash, n->rva,
                        n->argc, n->ret, n->source);
        ImGui::BeginDisabled(!g_m.experimental);
        if (ImGui::Button("Call", ImVec2(0, 0)))
            dev_call();
        ImGui::EndDisabled();
        ImGui::TextWrapped("%s", g_m.dev_result.c_str());
    }
}

} // namespace vx::trainer
