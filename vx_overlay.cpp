// VX Overlay: an in-game overlay (ReShade 6.8 add-on) drawing what the VIctory host publishes in its shared block
// (VICTORY_OVERLAY_FEED=1): the controller as the title sees it, a dev status bar and a performance panel.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Panels are always-on ImGui windows drawn from the reshade_overlay event. They take no input while the ReShade
// menu is closed; with the menu open they can be dragged, and their positions are saved in ReShade.ini
// ([VXOverlay]). A hotkey (F8 by default) shows or hides them all; the add-on's tab in the ReShade menu has the
// per-panel switches and sizes. Works next to other add-ons (own window names, own config section, no input hooks).
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#define ImTextureID ImU64
#include <imgui.h>
#include <reshade.hpp>
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include "feed.h"
#include "devbar.hpp"
#include "trainer_menu.hpp"
#include "police.hpp"
#include "vmenu.hpp"
// VI Menu modules: each registers its pages, main-menu entries and ticks (vmenu.hpp ext_*).
#include "vi_modules.hpp"

using reshade::addon_event;
using reshade::api::effect_runtime;

static constexpr char addon_name[] = "VI Menu";
static constexpr char section[] = "VXOverlay";

// ---------------------------------------------------------------- the feed

namespace {

struct feed_view {
    const vx::feed *block = nullptr;
    HANDLE mapping = nullptr;
    DWORD next_try = 0;
    uint32_t last_beat = 0;
    DWORD beat_seen = 0;

    // Opens the host's block (it is made on the host's first frame, after ReShade starts): tried once a second.
    const vx::feed *get() {
        if (block)
            return block;
        const DWORD now = GetTickCount();
        if (now < next_try)
            return nullptr;
        next_try = now + 1000;
        wchar_t name[64];
        swprintf_s(name, L"Local\\VictoryOverlay.%lu", GetCurrentProcessId());
        mapping = OpenFileMappingW(FILE_MAP_READ, FALSE, name);
        if (!mapping)
            return nullptr;
        void *view = MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, 0);
        if (!view) {
            CloseHandle(mapping);
            mapping = nullptr;
            return nullptr;
        }
        MEMORY_BASIC_INFORMATION info = {};
        VirtualQuery(view, &info, sizeof(info));
        const auto *b = static_cast<const vx::feed *>(view);
        if (info.RegionSize < sizeof(vx::feed) || b->magic != vx::feed_magic || b->version < vx::feed_version ||
            b->size < sizeof(vx::feed)) {
            UnmapViewOfFile(view);
            CloseHandle(mapping);
            mapping = nullptr;
            next_try = now + 5000;
            return nullptr;
        }
        block = b;
        return block;
    }

    // Whether the host's once-a-second beat moved in the last 3 s.
    bool alive() {
        if (!block)
            return false;
        const uint32_t beat = block->beat;
        const DWORD now = GetTickCount();
        if (beat != last_beat || beat_seen == 0) {
            last_beat = beat;
            beat_seen = now;
        }
        return now - beat_seen < 3000;
    }

    void close() {
        if (block)
            UnmapViewOfFile(block);
        if (mapping)
            CloseHandle(mapping);
        block = nullptr;
        mapping = nullptr;
    }
};

feed_view g_feed;

// A copy of the block, read once per frame (the fields are single 32-bit stores; a copy keeps one frame's view).
vx::feed g_snap;

// ---------------------------------------------------------------- settings

struct panel {
    const char *key;  // config key prefix and window name
    const char *label;
    bool visible;
    float x = -1, y = -1; // saved position, -1: default
    float size;           // controller: scale; performance: width in pixels; status: unused
};

panel g_controller = {"Controller", "Controller", true, -1, -1, 1.0f};
panel g_status = {"Status", "Dev status bar", false, -1, -1, 0.0f}; // off by default: vx-overlay.py shows the same line
panel g_perf = {"Performance", "Performance", false, -1, -1, 340.0f};
panel *const g_panels[] = {&g_controller, &g_status, &g_perf};

bool g_all = true;     // the hotkey's state
int g_toggle_key = VK_F8;
bool g_menu_open = false;
bool g_loaded = false;

void load(effect_runtime *runtime) {
    reshade::get_config_value(runtime, section, "Visible", g_all);
    reshade::get_config_value(runtime, section, "ToggleKey", g_toggle_key);
    if (g_toggle_key < VK_F1 || g_toggle_key > VK_F12)
        g_toggle_key = VK_F8;
    char key[64];
    for (panel *p : g_panels) {
        sprintf_s(key, "%sVisible", p->key);
        reshade::get_config_value(runtime, section, key, p->visible);
        sprintf_s(key, "%sX", p->key);
        reshade::get_config_value(runtime, section, key, p->x);
        sprintf_s(key, "%sY", p->key);
        reshade::get_config_value(runtime, section, key, p->y);
        sprintf_s(key, "%sSize", p->key);
        reshade::get_config_value(runtime, section, key, p->size);
    }
    g_controller.size = std::clamp(g_controller.size, 0.5f, 3.0f);
    g_perf.size = std::clamp(g_perf.size, 240.0f, 900.0f);
    g_loaded = true;
}

void save_panel(effect_runtime *runtime, const panel &p) {
    char key[64];
    sprintf_s(key, "%sVisible", p.key);
    reshade::set_config_value(runtime, section, key, p.visible);
    sprintf_s(key, "%sX", p.key);
    reshade::set_config_value(runtime, section, key, static_cast<int>(p.x));
    sprintf_s(key, "%sY", p.key);
    reshade::set_config_value(runtime, section, key, static_cast<int>(p.y));
    sprintf_s(key, "%sSize", p.key);
    char value[32];
    sprintf_s(value, "%g", p.size);
    reshade::set_config_value(runtime, section, key, value);
}

// ---------------------------------------------------------------- drawing helpers

ImU32 rgba(int r, int g, int b, int a = 255) { return IM_COL32(r, g, b, a); }

// Text size at a font size (ImFont::CalcTextSizeA is not in ReShade's ImGui table: scaled from the current size).
ImVec2 text_size(float font, const char *text) {
    const ImVec2 at = ImGui::CalcTextSize(text, nullptr, false, -1.0f);
    const float k = font / ImGui::GetFontSize();
    return ImVec2(at.x * k, at.y * k);
}

const ImU32 c_text = rgba(235, 235, 235, 255);

// Starts a panel window. With the menu closed it takes no input; with it open it can be dragged.
bool begin_panel(panel &p, ImVec2 fallback, ImVec2 pivot) {
    // Menu closed: a plain HUD that takes no input. Menu open (Home): like ReShade's own windows, with a title bar
    // to drag it by (the mouse wheel over it changes its size).
    ImGuiWindowFlags flags = ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings |
                             ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoDocking |
                             ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoScrollbar |
                             ImGuiWindowFlags_NoScrollWithMouse;
    if (!g_menu_open)
        flags |= ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs;
    if (p.x >= 0 && p.y >= 0)
        ImGui::SetNextWindowPos(ImVec2(p.x, p.y), ImGuiCond_Appearing, ImVec2(0, 0));
    else
        ImGui::SetNextWindowPos(fallback, ImGuiCond_Appearing, pivot);
    ImGui::SetNextWindowBgAlpha(0.72f);
    char name[64];
    sprintf_s(name, "VX %s##vxoverlay", p.label);
    return ImGui::Begin(name, nullptr, flags);
}

// Ends a panel; saves its position once a drag ends, and its size after a mouse-wheel turn over it.
void end_panel(effect_runtime *runtime, panel &p) {
    if (g_menu_open) {
        const float wheel = ImGui::GetIO().MouseWheel;
        if (wheel != 0 && ImGui::IsWindowHovered(0)) {
            if (&p == &g_controller)
                p.size = std::clamp(p.size + 0.1f * wheel, 0.5f, 3.0f);
            else if (&p == &g_perf)
                p.size = std::clamp(p.size + 20.0f * wheel, 240.0f, 900.0f);
            save_panel(runtime, p);
        }
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            const ImVec2 at = ImGui::GetWindowPos();
            if (std::fabs(at.x - p.x) >= 1 || std::fabs(at.y - p.y) >= 1) {
                p.x = std::floor(at.x);
                p.y = std::floor(at.y);
                save_panel(runtime, p);
            }
        }
    }
    ImGui::End();
}

// ---------------------------------------------------------------- controller panel
// Laid out like the reference (images\32.png): a narrow column; per stick "X:"/"Y:" whole-number values (-100..100)
// left of a filled grey circle with a small white dot; a row of face-button dots (X blue, Y yellow, A green, B red);
// at the bottom an L2/R2 over L1/R1 grid, the d-pad cross, and Menu (a triangle) over View (a bar).
// Base size 180 x 212 (scaled by the panel size). Released parts are dim; held parts light up.

const ImU32 c_well = rgba(150, 150, 150, 150);    // stick circle
const ImU32 c_part = rgba(70, 70, 70, 200);       // released button / box
const ImU32 c_held = rgba(225, 225, 225, 240);    // held button / box
const ImU32 c_label = rgba(150, 150, 150, 230);   // box labels
const ImU32 c_value = rgba(235, 235, 235, 255);   // X/Y text

void stick_row(ImDrawList *dl, ImVec2 o, float s, float x, float y, bool click) {
    x = std::clamp(x, -1.0f, 1.0f);
    y = std::clamp(y, -1.0f, 1.0f);
    const float font = ImGui::GetFontSize() * 1.05f * s;
    char text[16];
    const float vx = o.x + 64 * s; // right edge of the values
    dl->AddText(ImGui::GetFont(), font, ImVec2(o.x + 10 * s, o.y + 12 * s), c_value, "X:", nullptr, 0, nullptr);
    sprintf_s(text, "%d", static_cast<int>(std::lround(x * 100)));
    dl->AddText(ImGui::GetFont(), font, ImVec2(vx - text_size(font, text).x, o.y + 12 * s), c_value, text, nullptr, 0, nullptr);
    dl->AddText(ImGui::GetFont(), font, ImVec2(o.x + 10 * s, o.y + 12 * s + font), c_value, "Y:", nullptr, 0, nullptr);
    sprintf_s(text, "%d", static_cast<int>(std::lround(y * 100)));
    dl->AddText(ImGui::GetFont(), font, ImVec2(vx - text_size(font, text).x, o.y + 12 * s + font), c_value, text, nullptr, 0,
                nullptr);
    const ImVec2 c(o.x + 118 * s, o.y + 30 * s);
    const float r = 27 * s;
    dl->AddCircleFilled(c, r, click ? rgba(200, 200, 200, 200) : c_well, 40);
    dl->AddCircleFilled(ImVec2(c.x + x * r * 0.8f, c.y - y * r * 0.8f), 2.6f * s, rgba(255, 255, 255), 12);
}

void face_dot(ImDrawList *dl, ImVec2 c, float r, int red, int green, int blue, bool down) {
    dl->AddCircleFilled(c, r, down ? rgba(std::min(255, red + 70), std::min(255, green + 70), std::min(255, blue + 70))
                                   : rgba(red, green, blue, 200),
                        24);
    if (down)
        dl->AddCircle(c, r, rgba(255, 255, 255), 24, 1.5f);
}

void grid_box(ImDrawList *dl, ImVec2 a, ImVec2 b, float fill, const char *label, float s) {
    dl->AddRectFilled(a, b, c_part, 2 * s, 0);
    fill = std::clamp(fill, 0.0f, 1.0f);
    if (fill > 0.02f) // triggers fill from the bottom by how far they are pulled; bumpers all at once
        dl->AddRectFilled(ImVec2(a.x, b.y - (b.y - a.y) * fill), b, c_held, 2 * s, 0);
    const float font = ImGui::GetFontSize() * 0.95f * s;
    const ImVec2 size = text_size(font, label);
    dl->AddText(ImGui::GetFont(), font, ImVec2((a.x + b.x - size.x) * 0.5f, (a.y + b.y - size.y) * 0.5f),
                fill > 0.5f ? rgba(30, 30, 30) : c_label, label, nullptr, 0, nullptr);
}

void cross(ImDrawList *dl, ImVec2 c, uint32_t buttons, float s) {
    const float w = 5.5f * s, l = 10 * s;
    dl->AddRectFilled(ImVec2(c.x - w, c.y - w), ImVec2(c.x + w, c.y + w), c_part, 0, 0);
    const struct { uint32_t bit; ImVec2 a, b; } arms[] = {
        {vx::pad_up, {c.x - w, c.y - w - l}, {c.x + w, c.y - w}},
        {vx::pad_down, {c.x - w, c.y + w}, {c.x + w, c.y + w + l}},
        {vx::pad_left, {c.x - w - l, c.y - w}, {c.x - w, c.y + w}},
        {vx::pad_right, {c.x + w, c.y - w}, {c.x + w + l, c.y + w}},
    };
    for (const auto &arm : arms)
        dl->AddRectFilled(arm.a, arm.b, (buttons & arm.bit) ? c_held : c_part, 0, 0);
}

void draw_controller(effect_runtime *runtime, const vx::feed *f) {
    const ImGuiIO &io = ImGui::GetIO();
    const float s = g_controller.size;
    const float em = ImGui::GetFontSize();
    if (!begin_panel(g_controller, ImVec2(io.DisplaySize.x - em, io.DisplaySize.y - em * 3), ImVec2(1, 1))) {
        end_panel(runtime, g_controller);
        return;
    }
    const ImVec2 o = ImGui::GetCursorScreenPos();
    ImGui::Dummy(ImVec2(170 * s, 204 * s));
    ImDrawList *dl = ImGui::GetWindowDrawList();
    auto P = [&](float x, float y) { return ImVec2(o.x + x * s, o.y + y * s); };
    const uint32_t b = f ? f->pad_buttons : 0;
    const float *ax = f ? f->pad_axes : nullptr;
    const float lt = ax ? ax[0] : 0, rt = ax ? ax[1] : 0;
    const float lx = ax ? ax[2] : 0, ly = ax ? ax[3] : 0, rx = ax ? ax[4] : 0, ry = ax ? ax[5] : 0;

    stick_row(dl, P(0, 0), s, lx, ly, (b & vx::pad_ls) != 0);
    stick_row(dl, P(0, 62), s, rx, ry, (b & vx::pad_rs) != 0);

    const float dr = 11 * s, dy = 136;
    face_dot(dl, P(22, dy), dr, 25, 35, 190, (b & vx::pad_x) != 0);
    face_dot(dl, P(60, dy), dr, 185, 175, 30, (b & vx::pad_y) != 0);
    face_dot(dl, P(98, dy), dr, 25, 150, 50, (b & vx::pad_a) != 0);
    face_dot(dl, P(136, dy), dr, 175, 25, 25, (b & vx::pad_b) != 0);

    grid_box(dl, P(8, 158), P(38, 178), lt, "L2", s);
    grid_box(dl, P(42, 158), P(72, 178), rt, "R2", s);
    grid_box(dl, P(8, 182), P(38, 202), (b & vx::pad_lb) ? 1.0f : 0.0f, "L1", s);
    grid_box(dl, P(42, 182), P(72, 202), (b & vx::pad_rb) ? 1.0f : 0.0f, "R1", s);
    cross(dl, P(100, 180), b, s);
    dl->AddTriangleFilled(P(128, 160), P(128, 178), P(150, 169), (b & vx::pad_menu) ? c_held : c_part); // Menu
    dl->AddRectFilled(P(128, 186), P(150, 196), (b & vx::pad_view) ? c_held : c_part, 1 * s, 0);          // View

    if (!f)
        dl->AddText(ImGui::GetFont(), em * 0.75f, P(8, 0), rgba(255, 190, 90), "no host feed", nullptr, 0, nullptr);
    end_panel(runtime, g_controller);
}

// ---------------------------------------------------------------- status bar

void draw_status(effect_runtime *runtime, const vx::feed *f, bool alive) {
    const ImGuiIO &io = ImGui::GetIO();
    const float em = ImGui::GetFontSize();
    if (!begin_panel(g_status, ImVec2(em * 0.5f, io.DisplaySize.y - em * 0.5f), ImVec2(0, 1))) {
        end_panel(runtime, g_status);
        return;
    }
    if (!f) {
        ImGui::TextColored(ImVec4(1, .75f, .35f, 1), "VX: no host feed (set VICTORY_OVERLAY_FEED=1)");
    } else {
        char build[65] = {};
        memcpy(build, f->build, 64);
        ImGui::Text("%s | %ux%u | %.1f fps %.1f ms (p99 %.1f, sd %.1f) | SUB %.1f GPU %.1f | %.0f draws, %.0f dropped | "
                    "shaders %u | VRAM %u/%u MB (+%u shared) | RAM %u MB (commit %u) | sys %.1f/%.1f GB | CPU %.0f%% | "
                    "stream %u/s %.1f MB/s",
                    build, f->width, f->height, f->fps, f->frame_ms, f->p99_ms, f->stddev_ms, f->prep_ms, f->gpu_ms,
                    f->draws, f->dropped, f->making, f->vram_used_mb, f->vram_budget_mb, f->shared_used_mb,
                    f->game_ram_mb, f->game_commit_mb, f->sys_ram_used_mb / 1024.0, f->sys_ram_total_mb / 1024.0,
                    f->cpu_pct, f->stream_reads, f->stream_mbps);
        if (!alive) {
            ImGui::SameLine(0, -1);
            ImGui::TextColored(ImVec4(1, .4f, .3f, 1), " | feed stopped");
        }
    }
    end_panel(runtime, g_status);
}

// ---------------------------------------------------------------- performance panel

void draw_perf(effect_runtime *runtime, const vx::feed *f) {
    const float em = ImGui::GetFontSize();
    if (!begin_panel(g_perf, ImVec2(em, em), ImVec2(0, 0))) {
        end_panel(runtime, g_perf);
        return;
    }
    const float w = g_perf.size;
    if (!f) {
        ImGui::TextColored(ImVec4(1, .75f, .35f, 1), "no host feed");
        end_panel(runtime, g_perf);
        return;
    }
    ImDrawList *dl = ImGui::GetWindowDrawList();
    // fps, big.
    {
        char text[32];
        sprintf_s(text, "%.0f", f->fps);
        const ImVec2 o = ImGui::GetCursorScreenPos();
        const float big = em * 2.6f;
        const ImU32 color = f->fps >= 55 ? rgba(110, 230, 150) : f->fps >= 30 ? rgba(240, 210, 90) : rgba(240, 90, 80);
        dl->AddText(ImGui::GetFont(), big, o, color, text, nullptr, 0, nullptr);
        const ImVec2 size = text_size(big, text);
        char line[96];
        sprintf_s(line, "fps   %.1f ms   p99 %.1f   sd %.1f", f->frame_ms, f->p99_ms, f->stddev_ms);
        dl->AddText(ImVec2(o.x + size.x + em * 0.6f, o.y + big - em * 1.2f), c_text, line, nullptr);
        ImGui::Dummy(ImVec2(w, big));
    }
    // Frame times, oldest to newest.
    {
        float times[vx::feed_history];
        float top = 33.4f;
        for (int i = 0; i < vx::feed_history; ++i) {
            times[i] = f->history[(f->history_at + i) % vx::feed_history];
            top = std::max(top, times[i]);
        }
        ImGui::PlotLines("##frames", times, vx::feed_history, 0, nullptr, 0.0f, std::min(top * 1.1f, 100.0f),
                         ImVec2(w, em * 4), sizeof(float));
    }
    ImGui::Text("SUB %.1f ms   GPU %.1f ms   draws %.0f   dropped %.0f   shaders %u", f->prep_ms, f->gpu_ms, f->draws,
                f->dropped, f->making);
    // CPU per core.
    {
        ImGui::Text("CPU %.0f%% (this process, all cores)", f->cpu_pct);
        const int cores = std::clamp(static_cast<int>(f->cores), 1, vx::feed_cores);
        const ImVec2 o = ImGui::GetCursorScreenPos();
        const float h = em * 2.5f, gap = 2.0f;
        const float bw = std::max(2.0f, (w - gap * (cores - 1)) / cores);
        for (int i = 0; i < cores; ++i) {
            const float pct = std::clamp(f->core_pct[i], 0.0f, 100.0f);
            const float x = o.x + i * (bw + gap);
            dl->AddRectFilled(ImVec2(x, o.y), ImVec2(x + bw, o.y + h), rgba(60, 60, 60, 160), 0, 0);
            const ImU32 color = pct > 90 ? rgba(240, 90, 80) : pct > 60 ? rgba(240, 210, 90) : rgba(110, 200, 240);
            dl->AddRectFilled(ImVec2(x, o.y + h * (1 - pct / 100)), ImVec2(x + bw, o.y + h), color, 0, 0);
        }
        ImGui::Dummy(ImVec2(w, h));
    }
    char text[96];
    sprintf_s(text, "VRAM %u / %u MB (+%u shared)", f->vram_used_mb, f->vram_budget_mb, f->shared_used_mb);
    ImGui::ProgressBar(f->vram_budget_mb ? std::min(1.0f, float(f->vram_used_mb) / f->vram_budget_mb) : 0.0f,
                       ImVec2(w, 0), text);
    sprintf_s(text, "game RAM %u MB, commit %u MB", f->game_ram_mb, f->game_commit_mb);
    ImGui::ProgressBar(f->sys_ram_total_mb ? std::min(1.0f, float(f->game_commit_mb) / f->sys_ram_total_mb) : 0.0f,
                       ImVec2(w, 0), text);
    sprintf_s(text, "system RAM %.1f / %.1f GB", f->sys_ram_used_mb / 1024.0, f->sys_ram_total_mb / 1024.0);
    ImGui::ProgressBar(f->sys_ram_total_mb ? std::min(1.0f, float(f->sys_ram_used_mb) / f->sys_ram_total_mb) : 0.0f,
                       ImVec2(w, 0), text);
    ImGui::Text("streaming %u reads/s, %.1f MB/s", f->stream_reads, f->stream_mbps);
    end_panel(runtime, g_perf);
}

// ---------------------------------------------------------------- events

void on_overlay(effect_runtime *runtime) {
    if (!g_loaded)
        load(runtime);
    // The mod menu's channel (VICTORY_TRAINER=1): held calls and the player's state, every frame.
    vx::trainer::frame();
    // VI Menu modules (vi_*.hpp): their per-frame work, once the channel is up.
    if (vx::trainer::g_ch.get())
        for (auto &t : vx::vmenu::ext_ticks()) t();
    // VX Patrol (police role-play): nothing runs unless [VXPolice] Enabled=1.
    vx::police::frame(runtime);
    vx::police::draw(runtime);
    // The in-game menu (F5), whatever the panels: the pad as the title reads it, from the feed.
    {
        const vx::feed *pad_feed = g_feed.get();
        vx::vmenu::frame(runtime, pad_feed ? pad_feed->pad_buttons : 0);
    }
    if (runtime->is_key_pressed(g_toggle_key)) {
        g_all = !g_all;
        reshade::set_config_value(runtime, section, "Visible", g_all);
    }
    const vx::feed *live = g_feed.get();
    const bool alive = g_feed.alive();
    const vx::feed *f = nullptr;
    if (live) {
        memcpy(&g_snap, live, sizeof(g_snap));
        f = &g_snap;
    }
    // The dev bar (F9), whatever F8's panels.
    vx::devbar::frame(runtime, section, live, f, alive);
    if (!g_all)
        return;
    if (g_controller.visible)
        draw_controller(runtime, f);
    if (g_status.visible)
        draw_status(runtime, f, alive);
    if (g_perf.visible)
        draw_perf(runtime, f);
}

bool on_open_overlay(effect_runtime *, bool open, reshade::api::input_source) {
    g_menu_open = open;
    return false; // never keeps the menu from opening or closing
}

// The title's button prompt style (host VICTORY_PROMPTS): 0 Xbox, 1 keyboard and mouse, 2 PS5, 3 none (blank buttons),
// 4 auto (keyboard and mouse while they drive the game, else Xbox), 5 auto (else PS5).
// Given to the host as the title window's property VX.PromptStyle.1 (1 + style); the host reads it in the window
// procedure and the icons draw it from their next frame.
int g_prompt_style = 0;
// Blank buttons on top of whatever style is shown (host VICTORY_PROMPTS_BLANK=1): VX.PromptBlank.1, 1 off / 2 on.
bool g_prompt_blank = true; // on by default (the host's default too)
void apply_prompt_style(effect_runtime *runtime) {
    if (HWND hwnd = static_cast<HWND>(runtime->get_hwnd())) {
        SetPropW(hwnd, L"VX.PromptStyle.1", reinterpret_cast<HANDLE>(static_cast<INT_PTR>(g_prompt_style + 1)));
        SetPropW(hwnd, L"VX.PromptBlank.1", reinterpret_cast<HANDLE>(static_cast<INT_PTR>(g_prompt_blank ? 2 : 1)));
    }
}

void on_init(effect_runtime *runtime) {
    load(runtime);
    reshade::get_config_value(runtime, section, "PromptStyle", g_prompt_style);
    reshade::get_config_value(runtime, section, "PromptBlank", g_prompt_blank);
    if (g_prompt_style < 0 || g_prompt_style > 5)
        g_prompt_style = 0;
    apply_prompt_style(runtime);
}

// The add-on's tab in the ReShade menu.
void settings(effect_runtime *runtime) {
    const vx::feed *f = g_feed.get();
    if (f)
        ImGui::Text("Host feed: connected (version %u, frame %llu)%s", f->version,
                    (unsigned long long)f->frame_lo | ((unsigned long long)f->frame_hi << 32),
                    g_feed.alive() ? "" : ", stopped");
    else
        ImGui::TextColored(ImVec4(1, .75f, .35f, 1), "Host feed: not found (start the host with VICTORY_OVERLAY_FEED=1)");
    if (ImGui::Checkbox("Show panels", &g_all))
        reshade::set_config_value(runtime, section, "Visible", g_all);
    int fkey = g_toggle_key - VK_F1 + 1;
    if (ImGui::SliderInt("Toggle key (F1..F12)", &fkey, 1, 12, "F%d", 0)) {
        g_toggle_key = VK_F1 + fkey - 1;
        reshade::set_config_value(runtime, section, "ToggleKey", g_toggle_key);
    }
    if (ImGui::Checkbox("Dev bar at the bottom (F9)", &vx::devbar::g_on))
        reshade::set_config_value(runtime, section, "DevBar", vx::devbar::g_on);
    static const char *const prompt_styles[] = {"Xbox", "Keyboard and mouse", "PS5", "None (blank buttons)",
                                                "Auto (keyboard while mouse+keyboard play, else Xbox)",
                                                "Auto (keyboard while mouse+keyboard play, else PS5)"};
    if (ImGui::Combo("Button prompts", &g_prompt_style, prompt_styles, 6)) {
        reshade::set_config_value(runtime, section, "PromptStyle", g_prompt_style);
        apply_prompt_style(runtime);
    }
    if (ImGui::Checkbox("Blank buttons (no letters)", &g_prompt_blank)) {
        reshade::set_config_value(runtime, section, "PromptBlank", g_prompt_blank);
        apply_prompt_style(runtime);
    }
    ImGui::TextDisabled("Button prompts need the host started with VICTORY_PROMPTS (or VICTORY_PROMPTS_BLANK) set; then they change at once.");
    ImGui::Separator();
    for (panel *p : g_panels) {
        if (ImGui::Checkbox(p->label, &p->visible))
            save_panel(runtime, *p);
    }
    if (ImGui::SliderFloat("Controller size", &g_controller.size, 0.5f, 3.0f, "%.2f", 0))
        save_panel(runtime, g_controller);
    if (ImGui::SliderFloat("Performance width", &g_perf.size, 240.0f, 900.0f, "%.0f px", 0))
        save_panel(runtime, g_perf);
    if (ImGui::Button("Reset positions", ImVec2(0, 0))) {
        for (panel *p : g_panels) {
            p->x = p->y = -1;
            save_panel(runtime, *p);
        }
    }
    ImGui::TextDisabled("While this menu is open the panels have title bars: drag them to move, mouse wheel over one to size it.");
}

} // namespace

extern "C" __declspec(dllexport) const char *NAME = addon_name;
extern "C" __declspec(dllexport) const char *DESCRIPTION =
    "In-game overlay for VIctory hosts: controller as the title sees it, dev status bar, performance panel.";

BOOL APIENTRY DllMain(HMODULE module, DWORD why, LPVOID) {
    if (why == DLL_PROCESS_ATTACH) {
        if (!reshade::register_addon(module))
            return FALSE;
        reshade::register_event<addon_event::init_effect_runtime>(on_init);
        reshade::register_event<addon_event::reshade_open_overlay>(on_open_overlay);
        reshade::register_event<addon_event::reshade_overlay>(on_overlay);
        reshade::register_overlay(addon_name, settings);
        reshade::register_overlay("VX Trainer", vx::trainer::draw);
    } else if (why == DLL_PROCESS_DETACH) {
        reshade::unregister_addon(module);
        g_feed.close();
        vx::trainer::g_ch.close();
    }
    return TRUE;
}
