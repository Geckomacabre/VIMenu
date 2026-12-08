// VI Menu: checked access to the game's own image for the few rows that read or write its memory directly (Snow On
// The Ground, Set Cash To). Under larp the title is the DLL larp-image-b99f876b74d4a77f.dll (larp-loader prepare.rs:
// the title's PE, made a DLL, same timestamp and size), mapped at a random base: an RVA is added to that module's
// handle, never to 0x140000000. Nothing here runs until a row asks; then each use checks again that the image is this
// build (PE timestamp 0x6AF783D4, SizeOfImage 0x0B06D000: Xbox 1.0.2.1, b99f876b) and that the game code it relies on
// starts with the bytes recorded for it. A read or write is under SEH and checked against the page's protection.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Ported from Kerosene (github.com/ACDevkit/Kerosene, MIT; src/weather.cpp snowOk, src/wallet.cpp check/peek/
// writable): the same build checks, re-made around larp's module.
#pragma once
#include <windows.h>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace vx::vi::title {

constexpr const wchar_t *image_name = L"larp-image-b99f876b74d4a77f.dll";
constexpr uint32_t build_stamp = 0x6AF783D4u; // game_scarlett_master.exe 1.0.2.1
constexpr uint32_t image_size = 0x0B06D000u;

// Every page of [p, p + n) committed and readable (writable: and writable).
inline bool pages_ok(uint64_t p, size_t n, bool write) {
    if (p < 0x10000 || p + n < p) return false;
    MEMORY_BASIC_INFORMATION mi;
    for (uint64_t q = p & ~0xFFFull; q < p + n; q += 0x1000) {
        if (!VirtualQuery(reinterpret_cast<void *>(q), &mi, sizeof(mi)) || mi.State != MEM_COMMIT ||
            (mi.Protect & (PAGE_GUARD | PAGE_NOACCESS)))
            return false;
        const DWORD want = write ? (PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)
                                 : (PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READ |
                                    PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY);
        if (!(mi.Protect & want)) return false;
    }
    return true;
}
// SEH-guarded copies (no C++ objects in them: SEH and unwinding do not mix).
inline bool seh_copy(void *dst, const void *src, size_t n) {
    __try {
        std::memcpy(dst, src, n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
inline bool peek(uint64_t p, void *out, size_t n) { return pages_ok(p, n, false) && seh_copy(out, reinterpret_cast<const void *>(p), n); }
inline bool poke(uint64_t p, const void *in, size_t n) { return pages_ok(p, n, true) && seh_copy(reinterpret_cast<void *>(p), in, n); }

// The image's base, or 0 with `why` saying what is wrong (not under larp, another build, headers unreadable).
inline uint64_t base(const char **why = nullptr) {
    const char *dummy = nullptr;
    const char *&w = why ? *why : dummy;
    const uint64_t b = reinterpret_cast<uint64_t>(GetModuleHandleW(image_name));
    if (!b) { w = "the game image (larp-image-b99f876b74d4a77f.dll) is not loaded: not larp, or another game build"; return 0; }
    uint32_t pe = 0, stamp = 0, size = 0;
    if (!peek(b + 0x3C, &pe, 4) || pe < 0x40 || pe > 0x1000 || !peek(b + pe + 8, &stamp, 4) || !peek(b + pe + 0x18 + 0x38, &size, 4)) {
        w = "the game image's headers cannot be read";
        return 0;
    }
    if (stamp != build_stamp || size != image_size) { w = "the game image is not build 1.0.2.1 (b99f876b)"; return 0; }
    return b;
}

// The game's code at `rva` starts with `n` bytes `want` (signatures with RIP-relative offsets only: the same at any base).
inline bool code_is(uint64_t b, uint32_t rva, const uint8_t *want, size_t n) {
    uint8_t now[32] = {};
    return n <= sizeof(now) && peek(b + rva, now, n) && std::memcmp(now, want, n) == 0;
}

} // namespace vx::vi::title
