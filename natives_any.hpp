// The natives the menu finds by name: natives.hpp, then natives_more.hpp when it is there (it is not in the public
// source: game-derived). Without it, natives only natives_more names are not found, and the rows that use them stay off.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#if __has_include("natives_more.hpp")
#include "natives_more.hpp"
#else
#include <cstring>
#include "natives.hpp"
namespace vx::nat {
inline const native *find_any(const char *name) {
    for (const auto &n : all)
        if (std::strcmp(n.name, name) == 0) return &n;
    return nullptr;
}
} // namespace vx::nat
#endif
