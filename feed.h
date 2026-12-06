// VX Overlay: the host's shared block (victory-gpu src/overlay_feed.rs, VICTORY_OVERLAY_FEED=1).
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Named file mapping "Local\VictoryOverlay.<pid>", opened read-only. Every field is a 32-bit value the host writes
// atomically on its own (floats as their bits); no consistency across fields. Fields are only added at the end,
// with `version` raised: check magic, version and size before use.
#pragma once
#include <cstddef>
#include <cstdint>

namespace vx {

constexpr uint32_t feed_magic = 0x564f5856; // 'VXOV'
constexpr uint32_t feed_version = 1;
constexpr int feed_history = 240;
constexpr int feed_cores = 64;

enum pad_button : uint32_t {
    pad_menu = 0x1, pad_view = 0x2, pad_a = 0x4, pad_b = 0x8, pad_x = 0x10, pad_y = 0x20,
    pad_up = 0x40, pad_down = 0x80, pad_left = 0x100, pad_right = 0x200,
    pad_lb = 0x400, pad_rb = 0x800, pad_ls = 0x1000, pad_rs = 0x2000,
};

struct feed {
    uint32_t magic, version, size, pid;
    uint32_t frame_lo, frame_hi;
    uint32_t beat; // bumped once a second by the host
    uint32_t reserved0;
    float fps, frame_ms, p99_ms, stddev_ms;
    float prep_ms, gpu_ms; // preparing submissions, waiting for the GPU (ms a frame)
    float draws, dropped;
    uint32_t making; // pipelines being made
    uint32_t vram_used_mb, vram_budget_mb, shared_used_mb;
    uint32_t game_ram_mb, game_commit_mb, sys_ram_used_mb, sys_ram_total_mb;
    float cpu_pct;
    uint32_t cores;
    uint32_t stream_reads; // a second
    float stream_mbps;
    uint32_t width, height;
    float player[3], camera[3], fov, speed; // 0 for now
    uint32_t pop[4];                        // peds, vehicles, objects, animals; 0 for now
    uint32_t pad_buttons;
    float pad_axes[6]; // lt, rt (0..1), lx, ly, rx, ry (-1..1)
    uint32_t pad_reads;
    uint32_t history_at;
    float history[feed_history]; // frame ms, a ring; history_at is the next slot
    float core_pct[feed_cores];
    char build[64];
};

static_assert(offsetof(feed, pad_buttons) == (8 + 9 + 7 + 2 + 2 + 2 + 8 + 4) * 4, "layout");
static_assert(sizeof(feed) == (8 + 9 + 7 + 2 + 2 + 2 + 8 + 4 + 8 + 1 + feed_history + feed_cores + 16) * 4, "layout");

} // namespace vx
