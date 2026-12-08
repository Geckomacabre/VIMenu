// VI Menu: the criminal profile (the game's files call it temperament), read and set in the game's own record.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Found 2026-12-07 (build b99f876b, 1.0.2.1) from a native trace of a rampage and the decompiled executable:
// - Every crime calls native 0x708516B9C4A33070(character, event, victim ped) with character joaat("jason") or
//   joaat("lucia"); its handler (0x44FC1C0) passes them to 0x451CE00 -> 0x28493D0, which moves the value.
// - 0x1B36C20(character) returns the character's temperament record. Its float at +0x144 is the profile value
//   (crimes push it down); its int at +0x148 is a state, and at 3 the value no longer changes (Irredeemable,
//   which the game calls permanent). Every reader of the tier (the natives at 0x4515460-0x4515500, the HUD) goes
//   through 0x51CCC70(value) -> tier, whose limits come from the "temperament" tuning (hash 0xB3D8D3F0).
// The value is written here directly (no event): the game reads it the next time it looks, so the change face on
// the HUD does not play.
#pragma once
#include <windows.h>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace vx::vi::temper {

constexpr uint32_t rva_record = 0x01B36C20u;  // record of a character (character hash) -> record or 0
constexpr uint32_t rva_tier = 0x051CCC70u;    // tier of a value
constexpr uint32_t rva_system = 0x0A94B7A8u;  // the global the record lookup reads first (null before the world)
constexpr uint32_t rva_check = 0x044FC1C0u;   // native 0x708516B9C4A33070's handler names its hash in its first KiB
constexpr uint64_t check_hash = 0x708516B9C4A33070ull;
constexpr uint32_t off_value = 0x144, off_state = 0x148, off_id = 0x140;
constexpr int state_locked = 3;
constexpr uint32_t jason = 0x257E5BACu, lucia = 0x2FE5AF54u; // joaat("jason"), joaat("lucia")

inline bool can(uint64_t addr, size_t n, bool write) {
    MEMORY_BASIC_INFORMATION mbi = {};
    if (!addr || !VirtualQuery(reinterpret_cast<void *>(addr), &mbi, sizeof(mbi)) || mbi.State != MEM_COMMIT ||
        (mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD)))
        return false;
    const DWORD rd = PAGE_READONLY | PAGE_READWRITE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_WRITECOPY |
                     PAGE_EXECUTE_WRITECOPY;
    const DWORD wr = PAGE_READWRITE | PAGE_EXECUTE_READWRITE;
    if (!(mbi.Protect & (write ? wr : rd)))
        return false;
    return addr + n <= reinterpret_cast<uint64_t>(mbi.BaseAddress) + mbi.RegionSize;
}

// Whether the game's image is mapped at `base` (this build: the handler holds its native's hash).
inline bool is_image(uint64_t base) {
    if (!can(base + rva_check, 1024, false))
        return false;
    const auto *code = reinterpret_cast<const uint8_t *>(base + rva_check);
    for (size_t i = 0; i + 8 <= 1024; ++i)
        if (std::memcmp(code + i, &check_hash, 8) == 0)
            return true;
    return false;
}

// The game's image base (larp maps it where it can; the log's "mapped at"). 0 if not found (another build).
inline uint64_t g_base = 0;
inline bool g_scanned = false;
inline uint64_t base() {
    if (g_scanned)
        return g_base;
    g_scanned = true;
    const DWORD exec = PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
    MEMORY_BASIC_INFORMATION mbi = {};
    uint64_t at = 0x10000, last = 0;
    while (at < 0x7FFFFFFF0000ull && VirtualQuery(reinterpret_cast<void *>(at), &mbi, sizeof(mbi))) {
        const uint64_t region = reinterpret_cast<uint64_t>(mbi.BaseAddress);
        const uint64_t alloc = reinterpret_cast<uint64_t>(mbi.AllocationBase);
        if (mbi.State == MEM_COMMIT && (mbi.Protect & exec) && mbi.RegionSize >= 0x100000) {
            if (alloc && alloc != last) {
                last = alloc;
                if (is_image(alloc)) { g_base = alloc; break; }
            }
            if (region >= 0x1000 && is_image(region - 0x1000)) { g_base = region - 0x1000; break; } // .text at 0x1000
        }
        const uint64_t next = region + mbi.RegionSize;
        if (next <= at)
            break;
        at = next;
    }
    return g_base;
}

// The character's record, or 0 (no world yet, another build).
inline uint64_t record(uint32_t who) {
    const uint64_t b = base();
    if (!b || !can(b + rva_system, 8, false) || *reinterpret_cast<const uint64_t *>(b + rva_system) == 0)
        return 0;
    using fn = uint64_t (*)(uint32_t);
    const uint64_t r = reinterpret_cast<fn>(b + rva_record)(who);
    return can(r + off_id, 12, false) ? r : 0;
}
inline int tier_of(float v) {
    const uint64_t b = base();
    if (!b)
        return -1;
    using fn = uint32_t (*)(float);
    return static_cast<int>(reinterpret_cast<fn>(b + rva_tier)(v));
}

struct reading {
    bool ok = false;
    float value = 0.0f;
    int state = 0, tier = -1;
    uint32_t id = 0;
};
inline reading read(uint32_t who) {
    reading r;
    const uint64_t rec = record(who);
    if (!rec)
        return r;
    r.ok = true;
    r.value = *reinterpret_cast<const float *>(rec + off_value);
    r.state = *reinterpret_cast<const int *>(rec + off_state);
    r.id = *reinterpret_cast<const uint32_t *>(rec + off_id);
    r.tier = tier_of(r.value);
    return r;
}
inline bool write_value(uint32_t who, float v) {
    const uint64_t rec = record(who);
    if (!rec || !can(rec + off_value, 4, true))
        return false;
    *reinterpret_cast<float *>(rec + off_value) = v;
    return true;
}
inline bool write_state(uint32_t who, int s) {
    const uint64_t rec = record(who);
    if (!rec || !can(rec + off_state, 4, true))
        return false;
    *reinterpret_cast<int *>(rec + off_state) = s;
    return true;
}

// The tiers' value bands, best (highest) first, found by asking the game's tier function (once, when the world is up).
struct band {
    int tier;
    float lo, hi; // hi of the best band and lo of the worst are the probe's ends
};
inline std::vector<band> g_bands;
constexpr float probe_lo = -1000.0f, probe_hi = 1000.0f;
inline const std::vector<band> &bands() {
    if (!g_bands.empty() || !record(jason))
        return g_bands;
    int cur = tier_of(probe_hi);
    float hi = probe_hi;
    for (float v = probe_hi - 0.5f; v >= probe_lo; v -= 0.5f) {
        const int t = tier_of(v);
        if (t != cur) {
            g_bands.push_back({cur, v + 0.5f, hi});
            cur = t;
            hi = v;
        }
    }
    g_bands.push_back({cur, probe_lo, hi});
    return g_bands;
}
// A value well inside a band (its middle; for the open ends, 25 past the limit).
inline float inside(const band &b) {
    if (b.hi >= probe_hi) return b.lo + 25.0f;
    if (b.lo <= probe_lo) return b.hi - 25.0f;
    return (b.lo + b.hi) * 0.5f;
}
// The Help pages' names, best to worst (Irredeemable is the lock, not a band).
inline std::string band_name(size_t i, size_t n) {
    static const char *four[] = {"Professional", "Hardened", "Violent", "Psycho"};
    static const char *five[] = {"Professional", "Hardened", "Violent", "Psycho", "Breaking Point"};
    if (n == 4 && i < 4) return four[i];
    if (n == 5 && i < 5) return five[i];
    return "Tier " + std::to_string(i + 1);
}
inline int band_index(int tier) {
    const auto &bs = bands();
    for (size_t i = 0; i < bs.size(); ++i)
        if (bs[i].tier == tier) return static_cast<int>(i);
    return -1;
}
inline std::string describe(const reading &r) {
    if (!r.ok) return "not available (load into the world first)";
    if (r.state == state_locked) return "Irredeemable (locked)";
    const int i = band_index(r.tier);
    return i < 0 ? "tier " + std::to_string(r.tier) : band_name(static_cast<size_t>(i), bands().size());
}
// For the log: the bands as the game's tier function gave them.
inline std::string bands_text() {
    std::string s;
    char buf[96];
    const auto &bs = bands();
    for (size_t i = 0; i < bs.size(); ++i) {
        std::snprintf(buf, sizeof(buf), "%s%s = tier %d [%.1f, %.1f]", i ? "; " : "", band_name(i, bs.size()).c_str(),
                      bs[i].tier, bs[i].lo, bs[i].hi);
        s += buf;
    }
    return s;
}

} // namespace vx::vi::temper
