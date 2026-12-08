// VX dev bar: a thin full-width strip at the bottom of the picture, in the game window itself (ReShade's ImGui
// foreground layer): 3 rows of dense monospace cells from the host's feed (feed.h), warning cells coloured, and a
// status strip under it (green: frames coming; yellow: working, shaders being made or textures due; red: stalled,
// the host's beat stopped, or draws dropped). Off by default; F9 or the ReShade tab turns it on (remembered).
#pragma once

#include <algorithm>
#include <cfloat>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <imgui.h>
#include <reshade.hpp>
#include <windows.h>

#include "feed.h"

namespace vx::devbar {

inline bool g_on = false; // off by default: the ReShade tab checkbox or F9 turns it on (remembered)
inline bool g_loaded = false;
constexpr int toggle_key = VK_F9;

// Feed version 2 appends one word after `build`: the textures due for upload.
struct feed2 : vx::feed {
    uint32_t tex_due;
};

inline ImU32 col(int r, int g, int b, int a = 255) { return IM_COL32(r, g, b, a); }

// Seconds since this process started (GetProcessTimes in-process).
inline double uptime_s() {
    FILETIME created, exited, kernel, user, now;
    if (!GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user))
        return 0;
    GetSystemTimeAsFileTime(&now);
    const auto u64 = [](FILETIME t) { return (static_cast<unsigned long long>(t.dwHighDateTime) << 32) | t.dwLowDateTime; };
    return (u64(now) - u64(created)) / 1e7;
}

// 1% low (fps of the slowest 1% of the frames kept) and the longest frame, from the feed's frame-time ring.
inline void lows(const vx::feed &f, float &low_fps, float &max_ms) {
    float t[vx::feed_history];
    int n = 0;
    for (int i = 0; i < vx::feed_history; i++)
        if (f.history[i] > 0)
            t[n++] = f.history[i];
    low_fps = 0;
    max_ms = 0;
    if (n == 0)
        return;
    std::sort(t, t + n, [](float a, float b) { return a > b; });
    max_ms = t[0];
    const int k = std::max(1, n / 100);
    float sum = 0;
    for (int i = 0; i < k; i++)
        sum += t[i];
    low_fps = 1000.0f / (sum / k);
}

// Stall: no new frame for more than a second (the frame counter stands still).
struct stall_watch {
    unsigned long long last_frame = 0;
    DWORD seen = 0;
    bool stalled(unsigned long long frame) {
        const DWORD now = GetTickCount();
        if (frame != last_frame || seen == 0) {
            last_frame = frame;
            seen = now;
        }
        return now - seen > 1000;
    }
};
inline stall_watch g_stall;

enum level { ok, info, warn, bad };

struct row {
    ImDrawList *dl;
    float x, y, h, size;
    void cell(level lv, const char *fmt, ...) {
        char text[96];
        va_list args;
        va_start(args, fmt);
        vsnprintf(text, sizeof(text), fmt, args);
        va_end(args);
        // (ImGui::CalcTextSize, scaled: ReShade's ImGui exports no ImFont methods to add-ons.)
        ImVec2 ts = ImGui::CalcTextSize(text, nullptr, false, -1.0f);
        const float k = size / ImGui::GetFontSize();
        ts.x *= k;
        ts.y *= k;
        const float pad = size * 0.35f;
        const ImU32 back = lv == bad ? col(170, 30, 25) : lv == warn ? col(185, 150, 20) : 0;
        const ImU32 fore = lv == bad || lv == warn ? col(0, 0, 0) : lv == info ? col(150, 200, 255) : col(210, 210, 210);
        if (back)
            dl->AddRectFilled(ImVec2(x, y), ImVec2(x + ts.x + 2 * pad, y + h), back);
        dl->AddText(ImGui::GetFont(), size, ImVec2(x + pad, y + (h - ts.y) * 0.5f), fore, text);
        x += ts.x + 2 * pad;
        dl->AddLine(ImVec2(x, y + 2), ImVec2(x, y + h - 2), col(60, 60, 60));
        x += 1;
    }
};

inline void load(reshade::api::effect_runtime *runtime, const char *section) {
    reshade::get_config_value(runtime, section, "DevBar", g_on);
    g_loaded = true;
}

// Draws the bar (when on); `live` is the host's block (or null), `snap` this frame's copy of it.
inline void frame(reshade::api::effect_runtime *runtime, const char *section, const vx::feed *live, const vx::feed *snap,
                  bool alive) {
    if (!g_loaded)
        load(runtime, section);
    if (runtime->is_key_pressed(toggle_key)) {
        g_on = !g_on;
        reshade::set_config_value(runtime, section, "DevBar", g_on);
    }
    if (!g_on)
        return;
    const ImGuiIO &io = ImGui::GetIO();
    ImDrawList *dl = ImGui::GetForegroundDrawList();
    const float size = std::max(11.0f, ImGui::GetFontSize() * 0.9f);
    const float h = size + 4;
    const float strip = 3;
    const int rows = 3;
    const float top = io.DisplaySize.y - rows * h - strip;
    dl->AddRectFilled(ImVec2(0, top), ImVec2(io.DisplaySize.x, io.DisplaySize.y), col(0, 0, 0, 225));
    row r[rows];
    for (int i = 0; i < rows; i++)
        r[i] = {dl, 4, top + i * h, h, size};
    if (!snap) {
        r[0].cell(bad, "VX  no host feed: start the host with VICTORY_OVERLAY_FEED=1");
        dl->AddRectFilled(ImVec2(0, io.DisplaySize.y - strip), io.DisplaySize, col(200, 40, 30));
        return;
    }
    const vx::feed &f = *snap;
    const unsigned long long frame = f.frame_lo | (static_cast<unsigned long long>(f.frame_hi) << 32);
    const bool stalled = g_stall.stalled(frame);
    float low_fps, max_ms;
    lows(f, low_fps, max_ms);
    char build[65] = {};
    memcpy(build, f.build, 64);
    const double up = uptime_s();
    const int hh = static_cast<int>(up / 3600), mm = static_cast<int>(up / 60) % 60, ss = static_cast<int>(up) % 60;
    const float gpu_busy = f.frame_ms > 0 ? std::min(100.0f, f.gpu_ms / f.frame_ms * 100.0f) : 0;
    const float cores_busy = f.cpu_pct / 100.0f * f.cores;
    float peak_core = 0;
    for (uint32_t i = 0; i < std::min<uint32_t>(f.cores, vx::feed_cores); i++)
        peak_core = std::max(peak_core, f.core_pct[i]);
    const float ram_pct = f.sys_ram_total_mb ? 100.0f * f.sys_ram_used_mb / f.sys_ram_total_mb : 0;
    const float vram_pct = f.vram_budget_mb ? 100.0f * f.vram_used_mb / f.vram_budget_mb : 0;
    const bool v2 = live && live->version >= 2 && live->size >= sizeof(feed2);
    const uint32_t tex_due = v2 ? static_cast<const feed2 *>(live)->tex_due : 0;

    // Row 1: build, time, frames.
    r[0].cell(info, "VX %s", build[0] ? build : "?");
    r[0].cell(ok, "UP %02d:%02d:%02d", hh, mm, ss);
    r[0].cell(f.fps < 20 ? bad : f.fps < 30 ? warn : ok, "FPS %5.1f", f.fps);
    r[0].cell(ok, "MS %6.1f", f.frame_ms);
    r[0].cell(low_fps < 10 ? bad : low_fps < 20 ? warn : ok, "1%%LOW %5.1f", low_fps);
    r[0].cell(max_ms > 200 ? bad : max_ms > 100 ? warn : ok, "MAX %6.1f MS", max_ms);
    r[0].cell(ok, "P99 %6.1f", f.p99_ms);
    r[0].cell(ok, "PREP %5.1f MS", f.prep_ms);
    r[0].cell(gpu_busy > 95 ? warn : ok, "GPU %5.1f MS %3.0f%%", f.gpu_ms, gpu_busy);
    r[0].cell(ok, "FRAME %llu", frame);
    // Row 2: CPU and memory.
    r[1].cell(ok, "CPU %4.1f/%u CORES %3.0f%%", cores_busy, f.cores, f.cpu_pct);
    r[1].cell(peak_core > 97 ? warn : ok, "PEAK CORE %3.0f%%", peak_core);
    r[1].cell(ram_pct > 95 ? bad : ram_pct > 90 ? warn : ok, "RAM %3.0f%% %.1f/%.1f GB", ram_pct, f.sys_ram_used_mb / 1024.0f,
              f.sys_ram_total_mb / 1024.0f);
    r[1].cell(ok, "WS %.1f GB", f.game_ram_mb / 1024.0f);
    r[1].cell(ok, "PRIV %.1f GB", f.game_commit_mb / 1024.0f);
    r[1].cell(vram_pct > 95 ? bad : vram_pct > 85 ? warn : ok, "VRAM %.1f/%.1f GB", f.vram_used_mb / 1024.0f,
              f.vram_budget_mb / 1024.0f);
    r[1].cell(ok, "SHARED %.1f GB", f.shared_used_mb / 1024.0f);
    // Row 3: work in flight.
    r[2].cell(ok, "DRAWS %6.0f", f.draws);
    r[2].cell(f.dropped > 0 ? bad : ok, "DROPPED %4.0f", f.dropped);
    r[2].cell(f.making > 0 ? warn : ok, "SHADERS %u", f.making);
    if (v2)
        r[2].cell(tex_due > 500 ? bad : tex_due > 100 ? warn : ok, "TEX DUE %u", tex_due);
    r[2].cell(ok, "STREAM %u/S %5.1f MB/S", f.stream_reads, f.stream_mbps);
    r[2].cell(ok, "%ux%u", f.width, f.height);
    if (!alive)
        r[2].cell(bad, "HOST FEED STOPPED");
    else if (stalled)
        r[2].cell(bad, "STALL");

    // The status strip.
    const ImU32 status = !alive || stalled || f.dropped > 0 ? col(210, 40, 30)
                         : f.making > 0 || tex_due > 100  ? col(230, 200, 40)
                                                          : col(40, 230, 90);
    dl->AddRectFilled(ImVec2(0, io.DisplaySize.y - strip), io.DisplaySize, status);
}

} // namespace vx::devbar
