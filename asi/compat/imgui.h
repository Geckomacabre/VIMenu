// VI Menu as a Script Hook VI plugin (vimenu.asi): what the menu's sources use of Dear ImGui, without ImGui.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The menu is drawn by the host (larp's overlay, asi/vimenu_asi.cpp), so the ReShade tab's widgets are never shown:
// they are stand-ins that draw nothing and report nothing clicked. Text that a page draws on the screen (vi_world.hpp's
// HUD: speedometer, clock, developer lines) is kept (vx_asi::hud) and shown by the host as a small panel instead.
#pragma once
#include <cstddef>
#include <cstring>
#include <string>
#include <vector>

struct ImVec2 {
    float x, y;
    constexpr ImVec2() : x(0), y(0) {}
    constexpr ImVec2(float a, float b) : x(a), y(b) {}
};
struct ImVec4 {
    float x, y, z, w;
    constexpr ImVec4() : x(0), y(0), z(0), w(0) {}
    constexpr ImVec4(float a, float b, float c, float d) : x(a), y(b), z(c), w(d) {}
};
typedef unsigned int ImU32;
typedef int ImGuiCond;
typedef int ImGuiWindowFlags;
typedef int ImGuiTreeNodeFlags;
#define IM_COL32(R, G, B, A) (((ImU32)(A) << 24) | ((ImU32)(B) << 16) | ((ImU32)(G) << 8) | ((ImU32)(R)))
enum {
    ImGuiCond_FirstUseEver = 4,
    ImGuiTreeNodeFlags_DefaultOpen = 32,
    ImGuiWindowFlags_NoCollapse = 32,
    ImGuiWindowFlags_AlwaysAutoResize = 64,
};

struct ImFont {};
// The size the pages lay their HUD out for (their positions are not used: the host places the panel).
struct ImGuiIO {
    ImVec2 DisplaySize{1920.0f, 1080.0f};
};

namespace vx_asi {
// Text a page drew this tick, in the order drawn.
struct hud_text {
    float x, y;
    std::string text;
};
inline std::vector<hud_text> &hud() {
    static std::vector<hud_text> v;
    return v;
}
// Whether this tick's HUD text is wanted: the host sends the HUD four times a second, so text is kept (and the pages'
// HUD drawn) only on those ticks.
inline bool &hud_due() {
    static bool d = true;
    return d;
}
inline int &frame_count() {
    static int f = 0;
    return f;
}
} // namespace vx_asi

struct ImDrawList {
    template <class... A> void AddLine(A &&...) {}
    template <class... A> void AddRect(A &&...) {}
    template <class... A> void AddRectFilled(A &&...) {}
    template <class... A> void AddRectFilledMultiColor(A &&...) {}
    template <class... A> void AddTriangleFilled(A &&...) {}
    void AddText(ImFont *, float, const ImVec2 &at, ImU32, const char *text, const char *end = nullptr, float = 0.0f,
                 const ImVec4 * = nullptr) {
        if (text && vx_asi::hud_due())
            vx_asi::hud().push_back({at.x, at.y, end ? std::string(text, end) : std::string(text)});
    }
    void AddText(const ImVec2 &at, ImU32 c, const char *text, const char *end = nullptr) {
        AddText(nullptr, 18.0f, at, c, text, end);
    }
};

namespace ImGui {
inline ImGuiIO &GetIO() {
    static ImGuiIO io;
    return io;
}
inline float GetFontSize() { return 18.0f; }
inline ImFont *GetFont() {
    static ImFont f;
    return &f;
}
inline ImDrawList *GetForegroundDrawList(void * = nullptr) {
    static ImDrawList d;
    return &d;
}
inline int GetFrameCount() { return vx_asi::frame_count(); }
// Half the font size a character: only the HUD's layout reads it, and the host lays the HUD out itself.
inline ImVec2 CalcTextSize(const char *t, const char *end = nullptr, bool = false, float = -1.0f) {
    const size_t n = t ? (end ? static_cast<size_t>(end - t) : std::strlen(t)) : 0;
    return ImVec2(static_cast<float>(n) * 9.0f, 18.0f);
}

// The ReShade tab's widgets: not shown in this build.
template <class... A> bool Begin(A &&...) { return false; }
template <class... A> void End(A &&...) {}
template <class... A> bool BeginCombo(A &&...) { return false; }
template <class... A> void EndCombo(A &&...) {}
template <class... A> void BeginDisabled(A &&...) {}
template <class... A> void EndDisabled(A &&...) {}
template <class... A> bool BeginTabBar(A &&...) { return false; }
template <class... A> void EndTabBar(A &&...) {}
template <class... A> bool BeginTabItem(A &&...) { return false; }
template <class... A> void EndTabItem(A &&...) {}
template <class... A> bool Button(A &&...) { return false; }
template <class... A> bool Checkbox(A &&...) { return false; }
template <class... A> bool CollapsingHeader(A &&...) { return false; }
template <class... A> bool InputFloat3(A &&...) { return false; }
template <class... A> bool InputText(A &&...) { return false; }
template <class... A> void PushID(A &&...) {}
template <class... A> void PopID(A &&...) {}
template <class... A> bool RadioButton(A &&...) { return false; }
template <class... A> void SameLine(A &&...) {}
template <class... A> bool Selectable(A &&...) { return false; }
template <class... A> void Separator(A &&...) {}
template <class... A> void SeparatorText(A &&...) {}
template <class... A> void SetNextWindowBgAlpha(A &&...) {}
template <class... A> void SetNextWindowPos(A &&...) {}
template <class... A> void SetNextWindowSize(A &&...) {}
template <class... A> bool SliderFloat(A &&...) { return false; }
template <class... A> bool SliderInt(A &&...) { return false; }
template <class... A> void Text(A &&...) {}
template <class... A> void TextColored(A &&...) {}
template <class... A> void TextDisabled(A &&...) {}
template <class... A> void TextUnformatted(A &&...) {}
template <class... A> void TextWrapped(A &&...) {}
} // namespace ImGui
