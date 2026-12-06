// VI Menu as a Script Hook VI plugin (vimenu.asi): what the menu's sources use of ReShade's add-on API, without ReShade.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// - Settings ReShade kept in ReShade.ini are kept in vimenu.ini beside the plugin (vx_asi::ini_path), same sections
//   and keys.
// - effect_runtime is the keyboard as this plugin reads it once a tick (vx_asi::keys, filled by vimenu_asi.cpp, only
//   while the game's window is in front); block_input_next_frame asks the host to hold the title's input.
#pragma once
#include <windows.h>
#include <charconv>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <system_error>
#include <type_traits>
#include <vector>

namespace vx_asi {
inline std::string &ini_path() {
    static std::string p;
    return p;
}
struct key_state {
    bool down[256] = {};
    bool pressed[256] = {};
};
inline key_state &keys() {
    static key_state k;
    return k;
}
inline bool &block_asked() {
    static bool b = false;
    return b;
}
} // namespace vx_asi

namespace reshade {
namespace api {
struct effect_runtime {
    bool is_key_down(uint32_t vk) const { return vk < 256 && vx_asi::keys().down[vk]; }
    bool is_key_pressed(uint32_t vk) const { return vk < 256 && vx_asi::keys().pressed[vk]; }
    void block_input_next_frame() { vx_asi::block_asked() = true; }
};
} // namespace api

// The value of `key` in `section` (false if there is none); with `value` null, only its size (with the NUL).
inline bool get_config_value(api::effect_runtime *, const char *section, const char *key, char *value, size_t *size) {
    const std::string &ini = vx_asi::ini_path();
    if (ini.empty() || !section || !key || !size)
        return false;
    std::vector<char> buf(1 << 16);
    const DWORD n = GetPrivateProfileStringA(section, key, "\x01", buf.data(), static_cast<DWORD>(buf.size()), ini.c_str());
    if (n == 1 && buf[0] == '\x01')
        return false;
    if (!value) {
        *size = static_cast<size_t>(n) + 1;
        return true;
    }
    if (*size == 0)
        return true;
    const size_t k = (std::min)(static_cast<size_t>(n), *size - 1);
    std::memcpy(value, buf.data(), k);
    value[k] = '\0';
    *size = k;
    return true;
}

template <typename T> inline bool get_config_value(api::effect_runtime *rt, const char *section, const char *key, T &value) {
    char s[64] = {};
    size_t n = sizeof(s) - 1;
    if (!get_config_value(rt, section, key, s, &n))
        return false;
    if constexpr (std::is_same_v<T, bool>) {
        int v = 0;
        if (std::from_chars(s, s + n, v).ec != std::errc{})
            return false;
        value = v != 0;
        return true;
    } else if constexpr (std::is_floating_point_v<T>) {
        char *e = nullptr;
        const double v = std::strtod(s, &e);
        if (e == s)
            return false;
        value = static_cast<T>(v);
        return true;
    } else {
        const char *b = s;
        int base = 10;
        if (n > 2 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) {
            b = s + 2;
            base = 16;
        }
        return std::from_chars(b, s + n, value, base).ec == std::errc{};
    }
}

inline void set_config_value(api::effect_runtime *, const char *section, const char *key, const char *value) {
    const std::string &ini = vx_asi::ini_path();
    if (!ini.empty() && section && key)
        WritePrivateProfileStringA(section, key, value ? value : "", ini.c_str());
}
inline void set_config_value(api::effect_runtime *rt, const char *section, const char *key, char *value) {
    set_config_value(rt, section, key, static_cast<const char *>(value));
}
inline void set_config_value(api::effect_runtime *rt, const char *section, const char *key, const std::string &value) {
    set_config_value(rt, section, key, value.c_str());
}
template <typename T> inline void set_config_value(api::effect_runtime *rt, const char *section, const char *key, const T &value) {
    char s[64] = {};
    if constexpr (std::is_same_v<T, bool>)
        std::snprintf(s, sizeof(s), "%d", value ? 1 : 0);
    else if constexpr (std::is_floating_point_v<T>)
        std::snprintf(s, sizeof(s), "%g", static_cast<double>(value));
    else if constexpr (std::is_signed_v<T>)
        std::snprintf(s, sizeof(s), "%lld", static_cast<long long>(value));
    else
        std::snprintf(s, sizeof(s), "%llu", static_cast<unsigned long long>(value));
    set_config_value(rt, section, key, static_cast<const char *>(s));
}
} // namespace reshade
