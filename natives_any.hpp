// The natives the menu finds by name: natives.hpp, then natives_more.hpp when it is there (it is not in the public
// source: game-derived). Without it, natives only natives_more names are not found, and the rows that use them stay off.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#if __has_include("natives_more.hpp")
#include "natives_more.hpp"
#else
#include <cstring>
#include <string_view>
#include <unordered_map>
#include "natives.hpp"
namespace vx::nat {
inline const native *find_any(const char *name) {
    if (!name) return nullptr;
    static const std::unordered_map<std::string_view, const native *> index = [] {
        std::unordered_map<std::string_view, const native *> m;
        m.reserve(sizeof(all) / sizeof(all[0]));
        for (const auto &n : all) m.emplace(n.name, &n);
        return m;
    }();
    const auto it = index.find(std::string_view(name));
    return it == index.end() ? nullptr : it->second;
}
// natives_vise.hpp's names come with natives_more.hpp: none without it.
inline const char *vise_name(uint64_t) { return nullptr; }
} // namespace vx::nat
#endif
