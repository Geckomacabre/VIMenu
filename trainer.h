// VX Overlay: the host's mod-menu channel (victory-loader src/trainer_channel.rs, VICTORY_TRAINER=1).
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Named file mapping "Local\VictoryTrainer.<pid>", opened read-write. Each slot has one writer at a time: the add-on
// fills a FREE slot and posts it (state POSTED, written last with release order); the host runs the native on the
// title's script thread and sets DONE (or FAILED with an error); the add-on reads the results and frees the slot.
// repeat_ms > 0: the host keeps the slot (REPEATING) and calls it again every repeat_ms until the add-on frees it.
#pragma once
#include <atomic>
#include <cstddef>
#include <cstdint>

namespace vx::tr {

constexpr uint32_t magic = 0x52545856; // 'VXTR'
constexpr uint32_t version = 1;
constexpr int slots = 64, args = 24, rets = 8, text = 64;
enum : uint32_t { FREE = 0, POSTED = 1, REPEATING = 2, DONE = 3, FAILED = 4, RUNNING = 5 };

struct slot {
    std::atomic<uint32_t> state;
    uint32_t seq;
    uint64_t hash;
    uint32_t rva, argc, text_arg, repeat_ms, error, calls;
    uint64_t arg[args];
    uint64_t ret[rets];
    char txt[text];
    uint64_t last_ms;
};

struct block {
    uint32_t magic_, version_, size, nslots;
    std::atomic<uint32_t> ready, beat;
    uint64_t base, calls, refused;
    slot s[slots];
    // Added at the end (hosts from vt-full 0fb4a29c on): set while the in-game menu is open, so the title gets no
    // pad or key input. Written only when the host's block is this big.
    std::atomic<uint32_t> menu_open;
    // Pad buttons the menu presses (GameInput bits; hosts with VICTORY_TRAINER_PAD=1 give them to the title on top of
    // the real pad). Was reserved: older hosts ignore it.
    std::atomic<uint32_t> pad_press;
};

static_assert(offsetof(slot, arg) == 40, "layout");
static_assert(sizeof(slot) == 40 + args * 8 + rets * 8 + text + 8, "layout");
static_assert(offsetof(block, s) == 48, "layout");

} // namespace vx::tr
