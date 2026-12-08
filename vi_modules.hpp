// VI Menu: the module list. Each vi_*.hpp registers its pages with vmenu::register_page / register_main /
// register_tick from inline static initialisers (see vmenu.hpp "VI Menu modules" for the id ranges).
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "vmenu.hpp"
#include "natives_any.hpp"
#if __has_include("vi_self.hpp")
#include "vi_self.hpp"
#endif
#if __has_include("vi_self.hpp") && __has_include("vi_clothes.hpp")
#include "vi_clothes.hpp"
#endif
#if __has_include("vi_vehicle.hpp")
#include "vi_vehicle.hpp"
#endif
#if __has_include("vi_world.hpp")
#include "vi_world.hpp"
#endif
#if __has_include("vi_emotes.hpp")
#include "vi_emotes.hpp"
#endif
#if __has_include("vi_money.hpp")
#include "vi_money.hpp"
#endif
#if __has_include("vi_features.hpp") && __has_include("vi_self.hpp") && __has_include("vi_vehicle.hpp") && __has_include("vi_world.hpp")
#include "vi_features.hpp"
#endif
#if __has_include("vi_menu_ux.hpp")
#include "vi_menu_ux.hpp"
#endif
