// What larp gives a Script Hook VI plugin that exports larp_set_host (larp-hle src/shvi.rs LarpApi, version 4).
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstddef>
#include <cstdint>

namespace vx_asi {

// A panel's text form (larp-hle shvi.rs panel_of): a row a line, its first character the band (H head, T title,
// S selected, P plain, R rule), then its spans, each \x1f column \x1e tone \x1e text. Tones: h heading, t text, d dim,
// v value, f fixed, n now, l later, or #rrggbb. A Head row's first span is drawn at twice the size.
struct larp_api {
    uint32_t version; // 1
    uint32_t size;
    void (*menu_show)(const char *rows, uint32_t columns, int32_t right); // at a side, as larp's settings menu
    void (*menu_hide)();
    void (*hud_show)(const char *rows, uint32_t columns); // bottom right corner (clear of the map)
    void (*hud_hide)();
    void (*hold_input)(int32_t on); // 1 each tick while open: the title gets no input
    uint32_t (*pad_buttons)();      // the host pads' buttons, GameInput bits
    // Version 2 (larp-hle shvi/script.rs): one of the title's own script wrappers in its "native" program
    // (0x48391B87): the ped (0x18247, 13 cells), object (0x1BE38, 10 cells) or vehicle (0xFFFFFF01, 13 cells)
    // creation, run on a script thread under script heap 2; the calling script waits a tick or more. With `pin`
    // non-null the returned Task is held (its pin id put there, 0 if it could not be) until script_unpin.
    int32_t (*script_call)(uint32_t program, uint32_t offset, const uint64_t *args, uint32_t argc, uint64_t *ret,
                           uint32_t retc, uint64_t *pin);
    int32_t (*script_unpin)(uint64_t pin);
    // Version 3 (larp-hle modules/gameinput.rs script_menu::press): GameInput button bits added to every pad the
    // title reads, as if held, until the next call (0 lets go); a press not said again within a second ends.
    void (*pad_press)(uint32_t buttons);
    // Version 4 (script_menu::axes, ::hold): the host pads' triggers and sticks into six floats (left trigger, right
    // trigger 0..1; left x, left y, right x, right y -1..1, up positive), read even while held; and what of the host
    // pads the title does not get: GameInput button bits, and axes bits (larp_hold_*), said again each tick (a second
    // without it ends the hold; 0, 0 at once).
    void (*pad_axes)(float *out);
    void (*pad_hold)(uint32_t buttons, uint32_t axes);
    // Version 5 (script_menu::set_keys_held): 1 each tick: the title gets no keyboard while the pads still reach it
    // (a second without it ends the hold; 0 at once).
    void (*hold_keys)(int32_t on);
};

constexpr uint32_t larp_api_version = 5;
// pad_hold's axes bits.
constexpr uint32_t larp_hold_left_trigger = 1, larp_hold_right_trigger = 2, larp_hold_left_stick = 4,
                   larp_hold_right_stick = 8;
// script_call's status.
constexpr int32_t larp_ok = 0, larp_not_ready = -1, larp_unsupported = -2, larp_invalid = -3, larp_failed = -4;
// Whether `api` has the version 2 functions.
inline bool larp_has_script_call(const larp_api *api) {
    return api && api->size >= offsetof(larp_api, script_unpin) + sizeof(api->script_unpin) && api->script_call &&
           api->script_unpin;
}
// Whether `api` has the version 3 pad_press.
inline bool larp_has_pad_press(const larp_api *api) {
    return api && api->size >= offsetof(larp_api, pad_press) + sizeof(api->pad_press) && api->pad_press;
}
// Whether `api` has the version 5 hold_keys.
inline bool larp_has_hold_keys(const larp_api *api) {
    return api && api->size >= offsetof(larp_api, hold_keys) + sizeof(api->hold_keys) && api->hold_keys;
}
// Whether `api` has the version 4 pad_axes and pad_hold.
inline bool larp_has_pad_axes(const larp_api *api) {
    return api && api->size >= offsetof(larp_api, pad_hold) + sizeof(api->pad_hold) && api->pad_axes && api->pad_hold;
}

} // namespace vx_asi
