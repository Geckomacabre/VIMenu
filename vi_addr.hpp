// VI Menu: vehicle and body changes made through the game's own functions, for the rows no native reaches: Licence
// Plate (set the text, or a random plate as the game makes one) and Body Scale (the player's scale override).
// Run by vimenu.asi on the game's script thread (asi/vimenu_asi.cpp run_addr); the pages only post the request, the
// made-up hash 0x56494D4E41444452 ("VIMNADDR"), which is never passed to the game as a native.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Every request checks first, each time: the image is build 1.0.2.1 (vi_title.hpp: PE stamp and size), every function
// used starts with the bytes 1.0.2.1 has there, the game's Random Plate function and the plate native body that calls
// it match byte for byte (their relative calls name the functions the text path uses, so those addresses are checked
// too), and the player exists (the local player's info at image+0xAB56E38 and its ped, as Set Cash To finds it).
// Nothing in the game is called before that. The calls are under SEH; a fault turns this path off until a restart.
//
// What the game does (1.0.2.1):
// - The plate native body (image+0x4AA4AB0) takes the script's 2-cell vehicle reference, finds the vehicle
//   (image+0xD35050, the lookup every vehicle native uses), its mod record (image+0x4E681D0 on the vehicle's handle at
//   +0x9C) and runs Random Plate (image+0x3D45840) on the record.
// - Random Plate: the record's owner (+0x08, image+0x4ECE580) -> its look record (image+0x4EC8C40 on the owner's
//   handle) -> the plate (image+0x37D880 on the look record's +0x08). It sets the plate's text (a 16-byte game string
//   made by image+0x1BD1F0 from a pointer and a length, assigned by image+0x38A34B0 at plate+0x90, freed by
//   image+0x3C9020) to "", rebuilds the plate with a new seed (image+0x14F3860; each character comes from the text,
//   and from the seed where the text has none), hands the plate to the look record (image+0x3D3B2B0), copies the
//   plate's 8 characters (image+0x12941F0) into the mod record at +0x508, then takes a plate part off the record if
//   one is fitted (a query made by image+0x5509850, found by image+0x4E68240, removed by image+0x3D1E200) or marks
//   the record changed (+0x510 bit 0).
// - Set Plate Text does the same steps with the text given instead of "", and reads the record's 8 characters back.
// - Body Scale: the ped's body record (image+0x4E726B0 on the ped's handle) holds the base scale at +0x30 and an
//   override at +0x34 (in use while +0x10 bit 0 is set). image+0x2968BA0(record, scale, blend seconds) sets the
//   override (it returns at once when the same override is already set); image+0x2968D40(record, blend) puts the
//   base scale back. Height (the game's height native) sets the base scale; the override is on top of it. Both
//   setters end in image+0x2968910(record), which works out the scale in use and applies it to the ped (its matrix and
//   two deferred updates); Keep (SCALE_APPLY) calls it again, so a scale the game dropped from the ped comes back.
// These bodies are called as the wallet calls its functions: on the script thread, without the script-command lock the
// native handlers take around their bodies (image+0xAAD44E0).
#pragma once
#include <windows.h>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include "vi_title.hpp"

namespace vx::vi::addr {

constexpr uint64_t request_hash = 0x56494D4E41444452ull; // "VIMNADDR"
// Cells: [0] op, [1] [2] the vehicle's 2 cells (plates), [3] the scale's float bits (Body Scale). Plate text: the slot's text.
// SCALE_APPLY: the override set again first when the scale cell is not 0, then the scale in use applied to the ped again.
enum op : uint32_t { PLATE_SET = 1, PLATE_RANDOM = 2, PLATE_READ = 3, SCALE_SET = 4, SCALE_CLEAR = 5, SCALE_READ = 6, SCALE_APPLY = 7 };
// ret[0]: the result; ret[1] / ret[2]: the plate's 8 characters before / after (plates), the override before / after
// as float bits with bit 32 set while it is in use (Body Scale).
enum result : uint32_t { OK = 0, UNSUPPORTED = 1, NO_PLAYER = 2, NO_VEHICLE = 3, NO_RECORD = 4, FAULTED = 5, BAD_REQUEST = 6,
                         NOT_KEPT = 7 };
inline const char *text(uint32_t r) {
    switch (r) {
    case OK: return "ok";
    case UNSUPPORTED: return "not available on this game image";
    case NO_PLAYER: return "no player character right now";
    case NO_VEHICLE: return "the game has no such vehicle";
    case NO_RECORD: return "the game keeps no plate (or body record) for it";
    case FAULTED: return "the game code faulted; this is off until the game restarts";
    case BAD_REQUEST: return "bad request";
    case NOT_KEPT: return "the game did not keep the change";
    }
    return "?";
}

constexpr uint32_t info_rva = 0x0AB56E38u, ped_handle_off = 0x9C; // the local player's info, as Set Cash To uses it
constexpr uint32_t entity_rva = 0x050AB0D0u;                      // handle -> entity
constexpr uint32_t vehicle_rva = 0x00D35050u;                     // 2-cell reference -> vehicle
constexpr uint32_t mod_record_rva = 0x04E681D0u;                  // handle -> mod record
constexpr uint32_t plate_native_rva = 0x04AA4AB0u;                // the plate native body (checked whole, not called)
constexpr uint32_t random_plate_rva = 0x03D45840u;                // Random Plate (record)
constexpr uint32_t owner_rva = 0x04ECE580u, look_rva = 0x04EC8C40u, plate_rva = 0x0037D880u;
constexpr uint32_t string_rva = 0x001BD1F0u, assign_rva = 0x038A34B0u, string_free_rva = 0x003C9020u;
constexpr uint32_t rebuild_rva = 0x014F3860u, hand_over_rva = 0x03D3B2B0u, plate_text_rva = 0x012941F0u;
constexpr uint32_t query_rva = 0x05509850u, find_rva = 0x04E68240u, remove_rva = 0x03D1E200u;
constexpr uint32_t body_rva = 0x04E726B0u, scale_rva = 0x02968BA0u, scale_clear_rva = 0x02968D40u, scale_apply_rva = 0x02968910u;
constexpr uint32_t handle_off = 0x9C, record_owner_off = 0x08, look_plate_off = 0x08, record_text_off = 0x508, record_dirty_off = 0x510;
constexpr uint32_t body_flags_off = 0x10, body_base_off = 0x30, body_override_off = 0x34;
constexpr size_t plate_chars = 8;

struct sig { uint32_t rva; uint8_t b[12]; };
inline constexpr sig sigs[] = {
    {entity_rva, {0x48, 0x83, 0xEC, 0x28, 0xE8, 0x17, 0x00, 0x00, 0x00, 0x48, 0x85, 0xC0}},
    {vehicle_rva, {0x56, 0x48, 0x83, 0xEC, 0x20, 0xE8, 0x76, 0x22, 0x70, 0xFF, 0x48, 0x85}},
    {mod_record_rva, {0xB8, 0x11, 0x05, 0x00, 0x00, 0x48, 0x8D, 0x15, 0xD4, 0x71, 0xD5, 0x05}},
    {owner_rva, {0x48, 0x83, 0xE1, 0xF0, 0x31, 0xC0, 0x80, 0x79, 0x30, 0x02, 0x48, 0x0F}},
    {look_rva, {0x89, 0xC8, 0x25, 0x00, 0x00, 0x3E, 0x00, 0x3D, 0x00, 0x00, 0x04, 0x00}},
    {plate_rva, {0x48, 0x83, 0xE1, 0xF0, 0x48, 0x8B, 0x41, 0x28, 0x48, 0x85, 0xC0, 0x74}},
    {string_rva, {0x41, 0x57, 0x41, 0x56, 0x41, 0x54, 0x56, 0x57, 0x53, 0x48, 0x83, 0xEC}},
    {assign_rva, {0x48, 0x81, 0xC1, 0x90, 0x00, 0x00, 0x00, 0xE9, 0x44, 0xB6, 0xBD, 0xFC}},
    {string_free_rva, {0x56, 0x48, 0x83, 0xEC, 0x20, 0x80, 0x79, 0x0F, 0x00, 0x48, 0x89, 0xCE}},
    {rebuild_rva, {0x56, 0x57, 0x53, 0x48, 0x81, 0xEC, 0x90, 0x00, 0x00, 0x00, 0x48, 0xC7}},
    {hand_over_rva, {0x48, 0x83, 0xE1, 0xF0, 0x48, 0x8B, 0x41, 0x28, 0x48, 0x85, 0xC0, 0x74}},
    {plate_text_rva, {0x48, 0x8B, 0x81, 0x88, 0x00, 0x00, 0x00, 0x48, 0x8D, 0x91, 0x80, 0x00}},
    {query_rva, {0x48, 0x89, 0xC8, 0x31, 0xC9, 0xC5, 0xF8, 0x57, 0xC0, 0x48, 0x8D, 0x15}},
    {find_rva, {0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x28, 0x48, 0x89, 0xD6}},
    {remove_rva, {0x41, 0x57, 0x41, 0x56, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x68}},
    {body_rva, {0x89, 0xC8, 0x25, 0x00, 0x00, 0x3E, 0x00, 0x3D, 0x00, 0x00, 0x06, 0x00}},
    {scale_rva, {0x56, 0x57, 0x48, 0x83, 0xEC, 0x48, 0xC5, 0xF8, 0x29, 0x7C, 0x24, 0x30}},
    {scale_clear_rva, {0x56, 0x48, 0x83, 0xEC, 0x30, 0xC5, 0xF8, 0x29, 0x74, 0x24, 0x20, 0x8B}},
    {scale_apply_rva, {0x56, 0x57, 0x53, 0x48, 0x81, 0xEC, 0xF0, 0x00, 0x00, 0x00, 0xC5, 0xF8}},
};
// Random Plate, whole (264 bytes): its calls (relative, the same at any base) are the text path's functions.
inline constexpr uint8_t random_plate_code[264] = {
    0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x58, 0x48, 0x89, 0xCE, 0x48, 0x8B, 0x49, 0x08,
    0xE8, 0x2B, 0x8D, 0x18, 0x01, 0x8B, 0x88, 0x9C, 0x00, 0x00, 0x00, 0xE8, 0xE0, 0x33, 0x18, 0x01,
    0x48, 0x85, 0xC0, 0x0F, 0x84, 0xD5, 0x00, 0x00, 0x00, 0x48, 0x8B, 0x48, 0x08, 0x48, 0x89, 0xC7,
    0xE8, 0x0B, 0x80, 0x63, 0xFC, 0x48, 0x85, 0xC0, 0x0F, 0x84, 0xC0, 0x00, 0x00, 0x00, 0x4C, 0x8D,
    0x74, 0x24, 0x20, 0x48, 0x8D, 0x15, 0x31, 0x79, 0xA4, 0x02, 0x45, 0x31, 0xC0, 0x48, 0x89, 0xC3,
    0x4C, 0x89, 0xF1, 0xE8, 0x58, 0x79, 0x47, 0xFC, 0x48, 0x89, 0xD9, 0x4C, 0x89, 0xF2, 0xE8, 0x0D,
    0xDC, 0xB5, 0xFF, 0x4C, 0x89, 0xF1, 0xE8, 0x75, 0x37, 0x68, 0xFC, 0x4C, 0x8D, 0x74, 0x24, 0x20,
    0x4C, 0x89, 0xF1, 0xFF, 0x15, 0x97, 0xDC, 0xA4, 0x02, 0x41, 0x8B, 0x16, 0x48, 0x89, 0xD9, 0xE8,
    0x9C, 0xDF, 0x7A, 0xFD, 0x48, 0x8B, 0x4F, 0x08, 0x48, 0x89, 0xDA, 0xE8, 0xE0, 0x59, 0xFF, 0xFF,
    0x48, 0x89, 0xD9, 0xE8, 0x18, 0xE9, 0x54, 0xFD, 0x48, 0x85, 0xC0, 0x74, 0x0C, 0x48, 0x8B, 0x00,
    0x48, 0x89, 0x86, 0x08, 0x05, 0x00, 0x00, 0xEB, 0x1D, 0x48, 0xC7, 0x86, 0x08, 0x05, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0xFF, 0x15, 0xCE, 0xEB, 0xA4, 0x02, 0xC7, 0x00, 0x16, 0x00, 0x00, 0x00,
    0xFF, 0x15, 0x02, 0xEC, 0xA4, 0x02, 0x48, 0x8D, 0x7C, 0x24, 0x20, 0x48, 0x89, 0xF9, 0xE8, 0x3D,
    0x3F, 0x7C, 0x01, 0x48, 0x89, 0xF1, 0x48, 0x89, 0xFA, 0xE8, 0x22, 0x29, 0x12, 0x01, 0x84, 0xC0,
    0x74, 0x15, 0x48, 0x8B, 0x44, 0x24, 0x38, 0x48, 0x89, 0xF1, 0x45, 0x31, 0xC0, 0x8B, 0x50, 0x20,
    0xE8, 0xCB, 0x88, 0xFD, 0xFF, 0xEB, 0x07, 0x80, 0x8E, 0x10, 0x05, 0x00, 0x00, 0x01, 0x48, 0x83,
    0xC4, 0x58, 0x5B, 0x5F, 0x5E, 0x41, 0x5E, 0xC3,
};
// The plate native body, whole (75 bytes): reference -> vehicle -> mod record -> Random Plate.
inline constexpr uint8_t plate_native_code[75] = {
    0x48, 0x83, 0xEC, 0x38, 0x48, 0x8B, 0x01, 0x48, 0x8B, 0x49, 0x08, 0x48, 0x89, 0x44, 0x24, 0x28,
    0x48, 0x89, 0x4C, 0x24, 0x30, 0x48, 0x85, 0xC0, 0x74, 0x2B, 0x48, 0x8D, 0x4C, 0x24, 0x28, 0xE8,
    0x7C, 0x05, 0x29, 0xFC, 0x48, 0x85, 0xC0, 0x74, 0x1C, 0x8B, 0x88, 0x9C, 0x00, 0x00, 0x00, 0xE8,
    0xEC, 0x36, 0x3C, 0x00, 0x48, 0x85, 0xC0, 0x74, 0x0C, 0x48, 0x89, 0xC1, 0x48, 0x83, 0xC4, 0x38,
    0xE9, 0x4B, 0x0D, 0x2A, 0xFF, 0x90, 0x48, 0x83, 0xC4, 0x38, 0xC3,
};

inline bool code_matches(uint64_t b, uint32_t rva, const uint8_t *want, size_t n) {
    uint8_t now[512];
    return n <= sizeof(now) && title::peek(b + rva, now, n) && std::memcmp(now, want, n) == 0;
}

// The image's base when every function used has its recorded bytes; else 0 with `why` (and `bad` the RVA).
inline uint64_t check(const char **why, uint32_t *bad) {
    const uint64_t b = title::base(why);
    if (!b) return 0;
    for (const sig &s : sigs)
        if (!title::code_is(b, s.rva, s.b, sizeof(s.b))) {
            *bad = s.rva;
            *why = "the game's code at an RVA this path uses is not the bytes 1.0.2.1 has there";
            return 0;
        }
    if (!code_matches(b, random_plate_rva, random_plate_code, sizeof(random_plate_code))) {
        *bad = random_plate_rva;
        *why = "the game's Random Plate function is not the one 1.0.2.1 has";
        return 0;
    }
    if (!code_matches(b, plate_native_rva, plate_native_code, sizeof(plate_native_code))) {
        *bad = plate_native_rva;
        *why = "the game's plate native body is not the one 1.0.2.1 has";
        return 0;
    }
    return b;
}

inline bool g_faulted = false;

// The plate's text as one number (8 characters, the first in the low byte), and back to text.
inline uint64_t pack(const char *s) {
    uint64_t v = 0;
    for (size_t i = 0; i < plate_chars && s[i]; ++i) v |= static_cast<uint64_t>(static_cast<uint8_t>(s[i])) << (8 * i);
    return v;
}
inline void unpack(uint64_t v, char out[plate_chars + 1]) {
    for (size_t i = 0; i < plate_chars; ++i) {
        const char c = static_cast<char>((v >> (8 * i)) & 0xFF);
        out[i] = c >= 0x20 && c < 0x7F ? c : (c ? '?' : ' ');
    }
    out[plate_chars] = '\0';
    for (int i = static_cast<int>(plate_chars) - 1; i >= 0 && out[i] == ' '; --i) out[i] = '\0';
}
// What a plate can show: A-Z, 0-9 and spaces, at most 8 (letters made upper case, the rest dropped). Padded with spaces
// to 8, so no character is left to the seed.
inline size_t plate_text(const char *in, char out[plate_chars + 1]) {
    size_t n = 0;
    for (size_t i = 0; in && in[i] && n < plate_chars; ++i) {
        char c = in[i];
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
        if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == ' ') out[n++] = c;
    }
    const size_t kept = n;
    while (n < plate_chars) out[n++] = ' ';
    out[plate_chars] = '\0';
    return kept;
}

// ---- guarded calls into the game: plain data only in these (SEH rules).
using entity_fn = uint64_t(__fastcall *)(uint32_t handle);
using vehicle_fn = uint64_t(__fastcall *)(const uint64_t *ref);
using ptr_fn = uint64_t(__fastcall *)(uint64_t p);
using string_fn = void(__fastcall *)(void *str, const char *text, uint64_t length);
using assign_fn = void(__fastcall *)(uint64_t plate, void *str);
using free_fn = void(__fastcall *)(void *str);
using rebuild_fn = void(__fastcall *)(uint64_t plate, uint32_t seed);
using hand_over_fn = void(__fastcall *)(uint64_t look, uint64_t plate);
using text_fn = const uint64_t *(__fastcall *)(uint64_t plate);
using query_fn = void(__fastcall *)(void *query);
using find_fn = bool(__fastcall *)(uint64_t record, void *query);
using remove_fn = void(__fastcall *)(uint64_t record, uint32_t part, uint32_t flags);
using record_fn = void(__fastcall *)(uint64_t record);
using scale_fn = void(__fastcall *)(uint64_t body, float scale, float blend);
using scale_clear_fn = void(__fastcall *)(uint64_t body, float blend);
using scale_apply_fn = void(__fastcall *)(uint64_t body);

// 1 the player's ped, 0 none, -1 fault.
inline int guarded_player(uint64_t b, uint64_t *ped) {
    *ped = 0;
    __try {
        const uint64_t info = *reinterpret_cast<const uint64_t *>(b + info_rva);
        if (!info) return 0;
        const uint32_t handle = *reinterpret_cast<const uint32_t *>(info + ped_handle_off);
        if (!handle) return 0;
        *ped = reinterpret_cast<entity_fn>(b + entity_rva)(handle);
        return *ped ? 1 : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        *ped = 0;
        return -1;
    }
}
// 1 the vehicle's mod record, 0 no vehicle, 2 no record, -1 fault.
inline int guarded_record(uint64_t b, uint64_t a, uint64_t c, uint64_t *record) {
    *record = 0;
    __try {
        if (!a) return 0;
        alignas(16) uint64_t ref[2] = {a, c};
        const uint64_t veh = reinterpret_cast<vehicle_fn>(b + vehicle_rva)(ref);
        if (!veh) return 0;
        const uint32_t handle = *reinterpret_cast<const uint32_t *>(veh + handle_off);
        *record = reinterpret_cast<entity_fn>(b + mod_record_rva)(handle);
        return *record ? 1 : 2;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        *record = 0;
        return -1;
    }
}
// 0 read, -1 fault.
inline int guarded_read(uint64_t at, uint64_t *v) {
    __try {
        *v = *reinterpret_cast<const uint64_t *>(at);
        return 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}
// The game's Random Plate steps with `text` (8 characters) in place of "". 0 done, 2 no plate, -1 fault.
inline int guarded_plate_set(uint64_t b, uint64_t record, const char *text) {
    __try {
        const uint64_t owner = reinterpret_cast<ptr_fn>(b + owner_rva)(*reinterpret_cast<const uint64_t *>(record + record_owner_off));
        const uint64_t look = reinterpret_cast<entity_fn>(b + look_rva)(*reinterpret_cast<const uint32_t *>(owner + handle_off));
        if (!look) return 2;
        const uint64_t plate = reinterpret_cast<ptr_fn>(b + plate_rva)(*reinterpret_cast<const uint64_t *>(look + look_plate_off));
        if (!plate) return 2;
        alignas(16) uint8_t str[0x40] = {};
        reinterpret_cast<string_fn>(b + string_rva)(str, text, plate_chars);
        reinterpret_cast<assign_fn>(b + assign_rva)(plate, str);
        reinterpret_cast<free_fn>(b + string_free_rva)(str);
        LARGE_INTEGER seed = {};
        QueryPerformanceCounter(&seed);
        reinterpret_cast<rebuild_fn>(b + rebuild_rva)(plate, seed.LowPart);
        reinterpret_cast<hand_over_fn>(b + hand_over_rva)(*reinterpret_cast<const uint64_t *>(look + look_plate_off), plate);
        const uint64_t *chars = reinterpret_cast<text_fn>(b + plate_text_rva)(plate);
        *reinterpret_cast<uint64_t *>(record + record_text_off) = chars ? *chars : 0;
        alignas(16) uint8_t query[0x40] = {};
        reinterpret_cast<query_fn>(b + query_rva)(query);
        if (reinterpret_cast<find_fn>(b + find_rva)(record, query)) {
            const uint64_t part = *reinterpret_cast<const uint64_t *>(query + 0x18);
            reinterpret_cast<remove_fn>(b + remove_rva)(record, *reinterpret_cast<const uint32_t *>(part + 0x20), 0);
        } else {
            *reinterpret_cast<uint8_t *>(record + record_dirty_off) |= 1;
        }
        return 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}
inline int guarded_plate_random(uint64_t b, uint64_t record) {
    __try {
        reinterpret_cast<record_fn>(b + random_plate_rva)(record);
        return 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}
// The player's body record: 1 found, 2 none, -1 fault.
inline int guarded_body(uint64_t b, uint64_t ped, uint64_t *body) {
    *body = 0;
    __try {
        *body = reinterpret_cast<entity_fn>(b + body_rva)(*reinterpret_cast<const uint32_t *>(ped + handle_off));
        return *body ? 1 : 2;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        *body = 0;
        return -1;
    }
}
// The override as ret wants it: float bits, bit 32 while in use. -1 fault.
inline int guarded_scale_state(uint64_t body, uint64_t *out) {
    __try {
        uint32_t bits = 0;
        std::memcpy(&bits, reinterpret_cast<const void *>(body + body_override_off), 4);
        const bool on = (*reinterpret_cast<const uint32_t *>(body + body_flags_off) & 1) != 0;
        *out = bits | (on ? (1ull << 32) : 0ull);
        return 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}
// what: 0 clear, 1 set, 2 apply again (set first when scale > 0).
inline int guarded_scale(uint64_t b, uint64_t body, int what, float scale) {
    __try {
        if (what == 1 || (what == 2 && scale > 0.0f)) reinterpret_cast<scale_fn>(b + scale_rva)(body, scale, 0.0f);
        if (what == 0) reinterpret_cast<scale_clear_fn>(b + scale_clear_rva)(body, 0.0f);
        if (what == 2) reinterpret_cast<scale_apply_fn>(b + scale_apply_rva)(body);
        return 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

struct outcome {
    uint32_t result = UNSUPPORTED;
    uint64_t before = 0, after = 0;
    char line[300] = {};
};
inline float scale_of(uint64_t v) { float f = 0.0f; const uint32_t u = static_cast<uint32_t>(v); std::memcpy(&f, &u, 4); return f; }

// One request: `o` the op, (a, c) the vehicle's cells, `scale_bits` the scale, `txt` the plate text.
inline outcome apply(uint32_t o, uint64_t a, uint64_t c, uint64_t scale_bits, const char *txt) {
    outcome r;
    auto say = [&](uint32_t res, const char *fmt, auto... v) {
        r.result = res;
        std::snprintf(r.line, sizeof(r.line), fmt, v...);
        return r;
    };
    if (o < PLATE_SET || o > SCALE_APPLY) return say(BAD_REQUEST, "bad request (op %u)", o);
    if (g_faulted) return say(FAULTED, "%s", text(FAULTED));
    const char *why = nullptr;
    uint32_t bad = 0;
    const uint64_t b = check(&why, &bad);
    if (!b) {
        if (bad) return say(UNSUPPORTED, "not available: %s (image+0x%08X)", why, bad);
        return say(UNSUPPORTED, "not available: %s", why);
    }
    uint64_t ped = 0;
    const int found = guarded_player(b, &ped);
    if (found < 0) { g_faulted = true; return say(FAULTED, "the player lookup faulted; off for this session"); }
    if (!found) return say(NO_PLAYER, "%s", text(NO_PLAYER));

    if (o >= SCALE_SET) {
        const float want = scale_of(scale_bits);
        if ((o == SCALE_SET || (o == SCALE_APPLY && scale_bits)) && !(want >= 0.1f && want <= 10.0f))
            return say(BAD_REQUEST, "bad request (scale %.3f)", want);
        uint64_t body = 0;
        const int got = guarded_body(b, ped, &body);
        if (got < 0) { g_faulted = true; return say(FAULTED, "the body record lookup faulted; off for this session"); }
        if (got != 1) return say(NO_RECORD, "body scale: %s", text(NO_RECORD));
        if (guarded_scale_state(body, &r.before) < 0) { g_faulted = true; return say(FAULTED, "the body record cannot be read; off for this session"); }
        if (o != SCALE_READ && guarded_scale(b, body, o == SCALE_SET ? 1 : o == SCALE_APPLY ? 2 : 0, scale_bits ? want : 0.0f) < 0) {
            g_faulted = true;
            return say(FAULTED, "the scale call faulted; off for this session");
        }
        if (guarded_scale_state(body, &r.after) < 0) { g_faulted = true; return say(FAULTED, "the body record cannot be read; off for this session"); }
        const bool on = (r.after >> 32) != 0;
        const bool kept = o == SCALE_READ || (o == SCALE_APPLY && !scale_bits) ||
                          ((o == SCALE_SET || o == SCALE_APPLY) ? on && scale_of(r.after) == want : !on);
        r.result = kept ? OK : NOT_KEPT;
        std::snprintf(r.line, sizeof(r.line), "body scale %s: override %.2f%s -> %.2f%s%s",
                      o == SCALE_SET ? "set" : o == SCALE_CLEAR ? "back to normal" : o == SCALE_APPLY ? "applied again" : "read", scale_of(r.before),
                      (r.before >> 32) ? " (on)" : " (off)", scale_of(r.after), on ? " (on)" : " (off)",
                      kept ? "" : " (the game did not keep it)");
        return r;
    }

    uint64_t record = 0;
    const int rec = guarded_record(b, a, c, &record);
    if (rec < 0) { g_faulted = true; return say(FAULTED, "the vehicle lookup faulted; off for this session"); }
    if (rec == 0) return say(NO_VEHICLE, "plate: %s", text(NO_VEHICLE));
    if (rec == 2) return say(NO_RECORD, "plate: %s", text(NO_RECORD));
    if (guarded_read(record + record_text_off, &r.before) < 0) { g_faulted = true; return say(FAULTED, "the plate cannot be read; off for this session"); }
    char was[plate_chars + 1], now[plate_chars + 1];
    unpack(r.before, was);
    if (o == PLATE_READ) {
        r.after = r.before;
        return say(OK, "plate read: \"%s\"", was);
    }
    char want[plate_chars + 1] = {};
    if (o == PLATE_SET && plate_text(txt, want) == 0) return say(BAD_REQUEST, "plate: no letters or digits in \"%.20s\"", txt ? txt : "");
    const int done = o == PLATE_SET ? guarded_plate_set(b, record, want) : guarded_plate_random(b, record);
    if (done < 0) { g_faulted = true; return say(FAULTED, "the plate code faulted; off for this session"); }
    if (done == 2) return say(NO_RECORD, "plate: %s", text(NO_RECORD));
    if (guarded_read(record + record_text_off, &r.after) < 0) { g_faulted = true; return say(FAULTED, "the plate cannot be read; off for this session"); }
    unpack(r.after, now);
    // The game's text is its glyphs made letters again (an unknown glyph a space, the end a 0): compared as text.
    char asked[plate_chars + 1];
    unpack(pack(want), asked);
    const bool kept = o == PLATE_RANDOM ? r.after != 0 : std::strcmp(now, asked) == 0;
    r.result = kept ? OK : NOT_KEPT;
    std::snprintf(r.line, sizeof(r.line), "plate %s: \"%s\" -> \"%s\"%s", o == PLATE_SET ? "set" : "random", was, now,
                  kept ? "" : " (the game did not keep it)");
    return r;
}

} // namespace vx::vi::addr
