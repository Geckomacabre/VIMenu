// VX Overlay: the in-game mod menu, opened with F5, laid out like vMenu (header banner, subtitle bar with the item
// counter, rows with the selected one white, checkboxes / < lists > / sliders / submenu arrows, a description box),
// driven by the keyboard (arrows or numpad 8/2/4/6, Enter / numpad 5, Backspace / numpad 0) or the controller's d-pad,
// A and B. It runs the same actions as the "VX Trainer" tab (trainer_menu.hpp) through the host's channel.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Included once by vx_overlay.cpp after trainer_menu.hpp.
#pragma once
#include <algorithm>
#include <functional>
#include <map>
#include <string>
#include <vector>
#include "trainer_menu.hpp"

namespace vx::vmenu {

using namespace vx::trainer;

// Text size at a font size (scaled from ImGui::CalcTextSize; ReShade's table has no CalcTextSizeA).
inline ImVec2 menu_text_size(float font, const char *text) {
    const ImVec2 at = ImGui::CalcTextSize(text, nullptr, false, -1.0f);
    const float k = font / ImGui::GetFontSize();
    return ImVec2(at.x * k, at.y * k);
}

enum class kind { button, check, list, fslider, islider, sub };

struct item {
    std::string label;
    std::string desc;
    kind k = kind::button;
    std::function<void()> act;       // button; also called after a change (check / list / slider)
    bool *flag = nullptr;            // check
    int *index = nullptr;            // list, islider
    std::vector<std::string> options; // list
    float *value = nullptr;          // fslider
    float lo = 0, hi = 1, step = 0.1f;
    int sub = -1;                    // sub
    bool enabled = true;
    std::string right;               // a value shown on the right (buttons)
};

enum page_id { MAIN, PLAYER, VEHICLE, SPAWNER, WEAPONS, WORLD, TELEPORT, MISC, PEDS, CAMERA, ALL_VEHICLES, WEAPON_LIST, PED_LIST, CUTSCENE_PEDS, OUTFITS, VEH_LIST, OBJECTS, OBJ_LIST, CHEATS, POLICE, POLICE_PROBES, CLASSIC, PAGES };

struct state {
    bool open = false;
    bool right_side = false;
    std::vector<int> stack{MAIN};
    // Indexed by page id: the built-in pages (< PAGES) and the VI Menu modules' pages (ext_pages, ids 100..1999).
    int sel[2048] = {};
    int top[2048] = {};
    // Key repeat.
    DWORD held_since = 0, last_repeat = 0;
    int held_key = 0;
    uint32_t last_pad = 0;
    bool noclip_wanted = false;
    int weapon_cat = 0;
    int ped_cat = 0;
    int veh_cat = 0;
    int obj_cat = 0;
};

inline state g;
// The controller drives the open menu too (D-pad, A, B): vimenu.ini ControllerDrivesMenu=1. Off (default): the keyboard
// alone drives it and the controller keeps playing the game while it is open. Only the key (F5) opens it either way.
inline bool g_pad_menu = false;
inline void (*g_save_pad_menu)() = nullptr;
// Set by a page that reads the keyboard while it is built (the typing pages: vi_vehicle.hpp typer::poll): vimenu.asi
// keeps the open page's rows between ticks, but builds such a page again every tick.
inline bool g_build_live = false;

// ---------------------------------------------------------------- VI Menu modules (vi_*.hpp)
// Each module registers its pages here from a static initialiser, with ids in its own range:
// vi_self.hpp 100-399, vi_vehicle.hpp 400-699, vi_world.hpp 700-999, more modules 1000-1999.
// build(v, p, x): p = the player is known, x = Experimental is on (gate unconfirmed natives on x).
using page_builder = std::function<void(std::vector<item> &, bool, bool)>;
struct ext_page { std::string title; page_builder build; };
inline std::map<int, ext_page> &ext_pages() { static std::map<int, ext_page> m; return m; }
// Entries a module adds to the main menu (in registration order; usually one sub() into its top page).
inline std::vector<page_builder> &ext_main() { static std::vector<page_builder> m; return m; }
// Per-frame work of the modules (called from trainer::frame() after the channel is up).
inline std::vector<std::function<void()>> &ext_ticks() { static std::vector<std::function<void()>> m; return m; }
inline bool register_page(int id, std::string title, page_builder b) { ext_pages()[id] = {std::move(title), std::move(b)}; return true; }
inline bool register_main(page_builder b) { ext_main().push_back(std::move(b)); return true; }
inline bool register_tick(std::function<void()> f) { ext_ticks().push_back(std::move(f)); return true; }

inline item button(std::string label, std::string desc, std::function<void()> act, bool enabled = true) {
    item i; i.label = std::move(label); i.desc = std::move(desc); i.act = std::move(act); i.enabled = enabled; return i;
}
inline item check(std::string label, std::string desc, bool *flag, std::function<void()> on_change = {}, bool enabled = true) {
    item i; i.label = std::move(label); i.desc = std::move(desc); i.k = kind::check; i.flag = flag; i.act = std::move(on_change);
    i.enabled = enabled; return i;
}
inline item sub(std::string label, std::string desc, int page) {
    item i; i.label = std::move(label); i.desc = std::move(desc); i.k = kind::sub; i.sub = page; return i;
}
inline item fslider(std::string label, std::string desc, float *v, float lo, float hi, float step, std::function<void()> on_change = {}) {
    item i; i.label = std::move(label); i.desc = std::move(desc); i.k = kind::fslider; i.value = v; i.lo = lo; i.hi = hi; i.step = step;
    i.act = std::move(on_change); return i;
}
inline item islider(std::string label, std::string desc, int *v, int lo, int hi, int step, std::function<void()> on_change = {}) {
    item i; i.label = std::move(label); i.desc = std::move(desc); i.k = kind::islider; i.index = v; i.lo = float(lo); i.hi = float(hi);
    i.step = float(step); i.act = std::move(on_change); return i;
}
inline item list(std::string label, std::string desc, int *index, std::vector<std::string> options, std::function<void()> on_change = {}) {
    item i; i.label = std::move(label); i.desc = std::move(desc); i.k = kind::list; i.index = index; i.options = std::move(options);
    i.act = std::move(on_change); return i;
}

constexpr const char *exp_note = " (Experimental must be on in Misc Settings: may crash the game.)";
// Rows whose game call is an async native (vimenu.asi refuses them: they crash the game when a menu calls them).
constexpr const char *async_off = " OFF FOR NOW: the game call behind this crashes the game when a menu makes it.";

// ---------------------------------------------------------------- the pages

// VX Patrol (police.hpp): what can be done now depends on the incident's phase.
inline int g_cite = 0;
inline void police_page(std::vector<item> &v, bool p, bool x) {
    using namespace police;
    using ph = police::phase;
    v.push_back(button(std::string("Status: ") + phase_text(W.ph), W.note, {}, false));
    if (W.ph == ph::off) {
        v.push_back(button("Go On Duty", std::string("Wanted level off, cops friendly, calls start. With Experimental: service pistol, stun gun and a police car.") , [] { go_on_duty(); }, p));
    } else {
        v.push_back(button("Go Off Duty", "Ends any incident and your shift.", [] { go_off_duty(); }, p));
    }
    const bool busy = W.run.busy();
    switch (W.ph) {
    case ph::offered:
        v.push_back(button("Accept Call", "Respond to the reckless driver (the call key does the same).", [] { accept_call(); }, !busy));
        break;
    case ph::stopped:
    case ph::out_of_car: {
        v.push_back(button("Check ID", "Run the subject's name: licence, warrants, priors.", [] { run_id(); police::g_show_card = true; }));
        if (W.sveh.ok()) v.push_back(button("Run Plate", "Who the car is registered to.", [] { run_plate(); }));
        if (W.s_in_vehicle) v.push_back(button("Order Out Of The Vehicle", "", [] { order_out(); }, !busy));
        else {
            v.push_back(button("Frisk", "Pat down the subject.", [] { frisk(); }));
            v.push_back(button(police::g_following ? "Stop Following" : "Follow Me", "The subject walks with you (not cuffed).",
                               [] { follow_me(!police::g_following); }, !busy));
        }
        v.push_back(button("Breath Test", "", [] { breath_test(); }));
        v.push_back(button("Drug Test", "", [] { drug_test(); }));
        v.push_back(button("GSR Test", "Gunshot residue.", [] { gsr_test(); }));
        if (W.sveh.ok() && !W.s_in_vehicle) v.push_back(button("Impound Vehicle", "A tow takes the car away.", [] { impound(); }, !busy));
        std::vector<std::string> names;
        for (const auto &c : data::citations) names.push_back(std::string(c.name) + " ($" + std::to_string(c.fine) + ")");
        v.push_back(list("Citation", "Pick the offence, then Issue Citation.", &g_cite, names));
        v.push_back(button("Issue Citation", "Writes the ticket and lets them go.", [] { cite(g_cite); }, !busy));
        v.push_back(button("Warn And Release", "", [] { release_stop("released with a warning"); }, !busy));
        v.push_back(button("Hands Up (Arrest)", "Orders the subject out and to put their hands up.", [] { order_hands_up(); }, !busy));
        break;
    }
    case ph::hands_up:
        v.push_back(button("Cuff", "Walk up to them first (within 3 m).", [] { cuff(); }, !busy));
        v.push_back(button("Let Them Go", "", [] { free_subject(); }, !busy));
        v.push_back(button("Check ID", "", [] { run_id(); police::g_show_card = true; }));
        break;
    case ph::cuffed:
        v.push_back(button("Put In Your Car", "The prisoner walks to your car's back seat.", [] { put_in_car(); }, !busy));
        v.push_back(button("Frisk", "", [] { frisk(); }));
        v.push_back(button("Breath Test", "", [] { breath_test(); }));
        v.push_back(button("Drug Test", "", [] { drug_test(); }));
        v.push_back(button("GSR Test", "", [] { gsr_test(); }));
        v.push_back(button("Uncuff And Release", "A wrong arrest: lets them go.", [] { free_subject(); }, !busy));
        if (W.sveh.ok()) v.push_back(button("Impound Vehicle", "", [] { impound(); }, !busy));
        break;
    case ph::in_car:
        v.push_back(button("Book In", S.dropoff_set ? "At the drop-off point." : "Anywhere (no drop-off point set).", [] { book_in(); }, !busy));
        v.push_back(button("Take Out Of The Car", "", [] { take_out_of_car(); }, !busy));
        v.push_back(button("Uncuff And Release", "", [] { free_subject(); }, !busy));
        break;
    case ph::pursuit:
        v.push_back(button("Request Backup", "Text only in v0.1 (the game's own police response is a probe).", [] { radio(true, data::radio_backup); }));
        v.push_back(button("Break Off Pursuit", "", [] { radio(false, data::radio_lost, S.callsign.c_str()); end_incident(true); }));
        break;
    default: break;
    }
    if (W.ph != ph::off && W.ph != ph::patrol)
        v.push_back(button("End Incident", "Lets the subject go back to the game.", [] { end_incident(false); }));
    v.push_back(button("Set Drop-Off Point Here", "Prisoners are booked in within 40 m of it (saved in ReShade.ini).", [] {
        S.dropoff = g_me.pos; S.dropoff_set = true; W.note = "drop-off point set"; police::g_dropoff_dirty = true;
    }, p));
    v.push_back(button("Show Subject Card", "", [] { police::g_show_card = !police::g_show_card; }));
    v.push_back(button("Mobile Data Terminal", "People, vehicles and the shift report (MdtKey, F10 by default).", [] { police::g_mdt = !police::g_mdt; }));
    {
        std::vector<std::string> ranks(std::begin(data::ranks), std::end(data::ranks));
        v.push_back(list("Rank", "Shown on the HUD and the MDT.", &S.rank, ranks));
    }
    v.push_back(islider("Flee Chance (Calls) %", "", &S.flee_pct_call, 0, 100, 5));
    v.push_back(islider("Flee Chance (Random Stops) %", "", &S.flee_pct_random, 0, 100, 5));
    v.push_back(sub("Probes", "One-call tests of the natives this mod still needs to confirm (Experimental).", POLICE_PROBES));
    (void)x;
}

inline void police_probes(std::vector<item> &v, bool p, bool x) {
    using namespace police;
    v.push_back(button(std::string("Result: ") + (W.note.empty() ? "-" : W.note), "", {}, false));
    v.push_back(button("P2: Relationship Group Of Aimed Ped", std::string("Aim at a cop first; shows the group hash.") + exp_note,
                       [] { probe_group(); }, p && x));
    v.push_back(button("P7: Game Police Response To Me", std::string("The game's own law dispatch to your position.") + exp_note,
                       [] { probe_law_response(); }, p && x));
    v.push_back(button("P5: Halt The Car Ahead (BRING_VEHICLE_TO_HALT)", std::string("Only the halt call, no stop logic.") + exp_note,
                       [] { probe_halt(); }, p && x && g_me.in_vehicle));
    v.push_back(button("Radio Test", "Shows a line in the radio box.", [] { radio(true, "DISPATCH: Radio check, %s.", S.callsign.c_str()); }));
}

inline const char *title(int page) {
    switch (page) {
    case MAIN: return "Main Menu";
    case PLAYER: return "Player Options";
    case VEHICLE: return "Vehicle Options";
    case SPAWNER: return "Vehicle Spawner";
    case WEAPONS: return "Weapon Options";
    case WORLD: return "World Options";
    case TELEPORT: return "Teleport Options";
    case MISC: return "Misc Settings";
    case PEDS: return "Ped Spawner";
    case CAMERA: return "Camera";
    case ALL_VEHICLES: return "All Vehicles";
    case WEAPON_LIST: return weapon_categories[g.weapon_cat];
    case PED_LIST: return perschar_categories[g.ped_cat];
    case CUTSCENE_PEDS: return "Cutscene Models";
    case OUTFITS: return "Outfits";
    case VEH_LIST: return vehicle_categories[g.veh_cat];
    case OBJECTS: return "Object Spawner";
    case CHEATS: return "Cheat Codes";
    case OBJ_LIST: return object_categories[g.obj_cat];
    case POLICE: return "VX Patrol";
    case POLICE_PROBES: return "VX Patrol: Probes";
    case CLASSIC: return "Classic Pages";
    }
    if (auto it = ext_pages().find(page); it != ext_pages().end()) return it->second.title.c_str();
    return "";
}

// No Clip's help, where it is offered.
inline constexpr const char *noclip_help =
    "Fly through everything (close the menu to fly). Pad: left stick moves where the camera looks, right stick turns, "
    "RT up, LT down, hold A for fast. Keys: W/S A/D, Space up, Ctrl down, Shift fast. In a vehicle, the vehicle flies.";

inline std::vector<item> build(int page) {
    std::vector<item> v;
    const auto me = g_me.me();
    const auto car = g_me.car();
    const bool p = g_me.have, in_car = g_me.have && g_me.in_vehicle, x = g_m.experimental;
    switch (page) {
    case MAIN: {
        // Why nothing works, said where it is seen: no host channel, the host not taking requests yet, no player yet.
        tr::block *blk = g_ch.get();
        if (!blk)
            v.push_back(button("Status: no connection to the game (VICTORY_TRAINER=1 not set?)", "", {}, false));
        else if (blk->beat.load() == 0)
            v.push_back(button("Status: the game is not taking menu requests yet (still loading)", "", {}, false));
        else if (!p)
            v.push_back(button("Status: waiting for the player", "", {}, false));
        // Every main entry, the modules' and these, in one order: the most used first, the settings after, Classic
        // Pages last (Money & Cheats sorted after About before: it was not in the order).
        const size_t first = v.size();
        for (auto &m : ext_main()) m(v, p, x);
        g.noclip_wanted = g_noclip.on;
        v.push_back(check("No Clip", noclip_help, &g.noclip_wanted, [] { g_noclip.set(g.noclip_wanted); }, p));
        // Cheat codes have their own entry; money (Add/Remove Money) is the Money module's page (vi_money.hpp, 1100).
        v.push_back(sub("Cheat Codes", "The game's own cheat codes (weapons, health, wanted level...), entered for you.", CHEATS));
        v.push_back(check("Controller Controls The Menu", "On: once F5 opens the menu, the D-pad moves, A selects and B goes back "
                          "(the game gets no controller input while it is open). Off: only the keyboard drives it and the controller "
                          "keeps playing. Takes effect at once; saved in vimenu.ini.",
                          &g_pad_menu, [] { if (g_save_pad_menu) g_save_pad_menu(); }));
        if (police::S.enabled)
            v.push_back(sub("VX Patrol (Police)", "Go on duty: calls, traffic stops, arrests.", POLICE));
        v.push_back(sub("Classic Pages", "The first VX menu's pages. Most of what they do is in the pages above; some is only here "
                        "(outfit scanner, camera view modes, cutscene models, Clear Area).", CLASSIC));
        static const char *const order[] = {"Search", "Favourites", "Player Related Options", "Vehicle Related Options", "Teleport Options", "Money", "Cheat Codes",
                                            "No Clip", "Emotes", "World Related Options", "Prop Spawner", "Filmmaker",
                                            "VX Patrol (Police)", "Display Settings", "Misc Settings", "Controller Controls The Menu",
                                            "Developer Features", "About", "Classic Pages"};
        auto rank = [](const item &i) {
            for (size_t r = 0; r < std::size(order); ++r)
                if (i.label == order[r]) return r;
            return std::size(order);
        };
        std::stable_sort(v.begin() + static_cast<std::ptrdiff_t>(first), v.end(),
                         [&](const item &a, const item &b) { return rank(a) < rank(b); });
        break;
    }
    case CLASSIC:
        if (!ext_pages().count(1100))
            v.push_back(sub("Cheats & Money", "The game's own cheat codes, entered for you (Add Money among them).", CHEATS));
        v.push_back(sub("Outfits", "Save and restore Jason's and Lucia's outfits, spawn characters in their outfits.", OUTFITS));
        v.push_back(sub("Camera", "First person (experimental).", CAMERA));
        v.push_back(sub("Player Options (classic)", "God mode, wanted level, visibility and more.", PLAYER));
        v.push_back(sub("Vehicle Options (classic)", "Repair, god mode, boost and more for the vehicle you are in.", VEHICLE));
        v.push_back(sub("Vehicle Spawner (classic)", "Spawn vehicles whose model you saved.", SPAWNER));
        v.push_back(sub("Ped Spawner (classic)", "Spawn the game's characters.", PEDS));
        v.push_back(sub("Object Spawner (classic)", "Spawn props by category.", OBJECTS));
        v.push_back(sub("Weapon Options (classic)", "Ammo and weapons.", WEAPONS));
        v.push_back(sub("World Options (classic)", "Time, weather, population.", WORLD));
        v.push_back(sub("Teleport Options (classic)", "Waypoint and saved places.", TELEPORT));
        v.push_back(sub("Menu Settings (classic)", "Menu settings and experimental features.", MISC));
        break;
    case POLICE: police_page(v, p, x); break;
    case POLICE_PROBES: police_probes(v, p, x); break;
    case PLAYER:
        v.push_back(check("God Mode", "You take no damage.", &g_m.god));
        v.push_back(check("Never Wanted", "Police never chase you.", &g_m.never_wanted));
        v.push_back(button("Clear Wanted Level", "Removes your current wanted level.", [me] { g_ch.fire(find("CLEAR_PLAYER_WANTED_LEVEL"), me); }, p));
        v.push_back(check("Invisible", "Makes you invisible.", &g_m.invisible,
                          [me] { g_ch.fire(find("SET_ENTITY_VISIBLE"), {me[0], me[1], g_m.invisible ? 0ull : 1ull}); }, p));
        v.push_back(check("Freeze Position", "You cannot move.", &g_m.frozen,
                          [me] { g_ch.fire(find("FREEZE_ENTITY_POSITION"), {me[0], me[1], g_m.frozen ? 1ull : 0ull}); }, p));
        v.push_back(check("No Ragdoll", "You do not fall over.", &g_m.no_ragdoll,
                          [me] { g_ch.fire(find("SET_PED_CAN_RAGDOLL"), {me[0], me[1], g_m.no_ragdoll ? 0ull : 1ull}); }, p));
        v.push_back(check("Unlimited Stamina", std::string("Sprint without tiring.") + exp_note, &g_m.stamina, {}, x));
        v.push_back(check("No Stamina Drain", std::string("Stamina does not go down.") + exp_note, &g_m.no_drain, {}, x));
        v.push_back(button("Heal", std::string("Back to full health.") + exp_note, [] { heal(); }, p && x));
        v.push_back(check("Auto Heal", std::string("Keeps you at full health.") + exp_note, &g_m.auto_heal, {}, x));
        v.push_back(button("Clean Player", "Removes blood, wetness and dirt.", [] { clean_player(); }, p));
        v.push_back(check("Low Gravity", std::string("Jump and fall like on the moon.") + exp_note, &g_m.low_gravity,
                          [me] { g_ch.fire(find("SET_PED_GRAVITY"), {me[0], me[1], g_m.low_gravity ? 0ull : 1ull}); }, p && x));
        v.push_back(check("Never Fall Off Bikes", std::string("Stay on bikes and quads.") + exp_note, &g_m.stay_on_bike, {}, x));
        break;
    case VEHICLE:
        if (!in_car)
            v.push_back(button("(Get Into A Vehicle)", "These options act on the vehicle you are in.", {}, false));
        v.push_back(check("Vehicle God Mode", "No damage, no visible damage, tyres do not burst.", &g_m.car_god));
        v.push_back(button("Repair Vehicle", "Fixes all damage.", [car] { g_ch.fire(find("SET_VEHICLE_FIXED"), car); }, in_car));
        v.push_back(check("Auto Repair", "Repairs the vehicle every 2 seconds.", &g_m.auto_repair));
        v.push_back(button("Engine Health Full", "", [car] { g_ch.fire(find("SET_VEHICLE_ENGINE_HEALTH"), {car[0], car[1], f32(1000.0f)}); }, in_car));
        v.push_back(button("Flip Upright", std::string("Puts the vehicle back on its wheels.") + exp_note,
                           [car] { g_ch.fire(find("SET_VEHICLE_ON_GROUND_PROPERLY"), {car[0], car[1], f32(5.0f), 0, 0}); }, in_car && x));
        v.push_back(button("Open All Doors", std::string("") + exp_note, [] { doors(true); }, in_car && x));
        v.push_back(button("Close All Doors", "", [] { doors(false); }, in_car));
        v.push_back(button("Lights On", std::string("") + exp_note, [car] { g_ch.fire(find("SET_VEHICLE_LIGHTS"), {car[0], car[1], 2}); }, in_car && x));
        v.push_back(button("Lights Off", std::string("") + exp_note, [car] { g_ch.fire(find("SET_VEHICLE_LIGHTS"), {car[0], car[1], 1}); }, in_car && x));
        v.push_back(button("Lights Auto", std::string("") + exp_note, [car] { g_ch.fire(find("SET_VEHICLE_LIGHTS"), {car[0], car[1], 0}); }, in_car && x));
        v.push_back(button("Wash Vehicle", "Removes all dirt.", [car] { g_ch.fire(find("SET_VEHICLE_DIRT_LEVEL"), {car[0], car[1], f32(0.0f)}); }, in_car));
        v.push_back(button("Engine On", "Starts the engine.", [car] { g_ch.fire(find("SET_VEHICLE_ENGINE_ON"), {car[0], car[1], 1, 1, 0}); }, in_car));
        v.push_back(button("Lock Doors", "", [car] { g_ch.fire(find("SET_VEHICLE_DOORS_LOCKED"), {car[0], car[1], 2}); }, in_car));
        v.push_back(button("Unlock Doors", "", [car] { g_ch.fire(find("SET_VEHICLE_DOORS_LOCKED"), {car[0], car[1], 1}); }, in_car));
        v.push_back(fslider("Boost Speed", "The speed Boost sets, in m/s.", &g_m.boost, 5, 120, 5));
        v.push_back(button("Boost", "Launches the vehicle forward.", [car] { g_ch.fire(find("SET_VEHICLE_FORWARD_SPEED"), {car[0], car[1], f32(g_m.boost), 0}); }, in_car));
        v.push_back(button("Stop", "Stops the vehicle at once.", [car] { g_ch.fire(find("SET_VEHICLE_FORWARD_SPEED"), {car[0], car[1], f32(0.0f), 0}); }, in_car));
        v.push_back(fslider("Top Speed Modifier", "Raises the top speed.", &g_m.top_speed, 1, 5, 0.5f,
                            [car] { if (g_me.in_vehicle) g_ch.fire(find("MODIFY_VEHICLE_TOP_SPEED"), {car[0], car[1], f32(g_m.top_speed)}); }));
        v.push_back(button("Delete Vehicle", std::string("Deletes the vehicle you are in.") + exp_note, [car] {
            g_handle_copy[0] = car[0];
            g_handle_copy[1] = car[1];
            g_ch.fire(find("DELETE_VEHICLE"), {reinterpret_cast<uint64_t>(g_handle_copy)});
        }, in_car && x));
        break;
    case SPAWNER: {
        v.push_back(button("Save Current Vehicle Model", "Sit in a vehicle, then save its model here to spawn it later.", [car] {
            g_model_read.next = 0;
            g_model_read.step(find("GET_ENTITY_MODEL"), car, 0);
        }, in_car));
        v.push_back(button("Save Model Of What I Aim At", std::string("Aim at a vehicle (or anything), then press this.") + exp_note,
                           [] { g_aim.start(); }, p && x && g_aim.step == 0));
        if (!g_aim.note.empty())
            v.push_back(button("Aim: " + g_aim.note, "", {}, false));
        v.push_back(check("Spawn Inside", "Puts you in the driver seat of what you spawn.", &g_spawn.warp));
        v.push_back(sub("All Vehicles", "Every vehicle known by name, by class.", ALL_VEHICLES));
        for (const auto &m : g_models) {
            const uint64_t model = m.model;
            v.push_back(button(std::string("Spawn ") + m.name, std::string("Spawns this model next to you.") + exp_note,
                               [model] { g_spawn.start(model); }, p && x && g_spawn.step == 0));
            v.push_back(button(std::string("Become ") + m.name, std::string("Turns you into this model (for a ped model: aim at a ped and save it first).") + exp_note,
                               [model] { become(model); }, p && x));
        }
        if (!g_spawn.note.empty())
            v.push_back(button("Status: " + g_spawn.note, "", {}, false));
        break;
    }
    case WEAPONS:
        v.push_back(islider("Ammo Amount", "Ammo given by the options below.", &g_m.ammo_amount, 50, 9999, 50));
        v.push_back(button("Refill All Ammo", "Sets every ammo type to the amount above.", [me] {
            for (const auto &t : ammo_types)
                g_ch.fire(find("SET_PED_AMMO_BY_TYPE"), {me[0], me[1], t.hash, static_cast<uint64_t>(g_m.ammo_amount), ammo_reason});
        }, p));
        v.push_back(button("Give All Weapons", std::string("Gives every weapon the game's scripts use.") + exp_note, [] {
            for (const auto &w : weapon_hashes)
                g_queue.push_back({&give_weapon_async, give_weapon_args(g_me.ped, w.hash, g_m.ammo_amount, false)});
        }, p && x));
        v.push_back(check("Infinite Clip", std::string("Never reload.") + exp_note, &g_m.infinite_clip, {}, x));
        for (int c = 0; c < static_cast<int>(sizeof(weapon_categories) / sizeof(weapon_categories[0])); ++c) {
            item it = button(weapon_categories[c], "", [c] {
                g.weapon_cat = c;
                g.sel[WEAPON_LIST] = g.top[WEAPON_LIST] = 0;
                g.stack.push_back(WEAPON_LIST);
            });
            it.k = kind::button;
            it.right = "\xE2\x86\x92";
            v.push_back(it);
        }
        break;
    case WORLD: {
        v.push_back(islider("Hour", "", &g_m.hour, 0, 23, 1));
        v.push_back(islider("Minute", "", &g_m.minute, 0, 59, 5));
        v.push_back(button("Set Time", "Sets the clock to the hour and minute above.", [] {
            g_ch.fire(find("SET_CLOCK_TIME"), {static_cast<uint64_t>(g_m.hour), static_cast<uint64_t>(g_m.minute), 0, 0});
        }, p));
        v.push_back(check("Freeze Time", "Stops the clock.", &g_m.clock_paused,
                          [] { g_ch.fire(find("PAUSE_CLOCK"), {g_m.clock_paused ? 1ull : 0ull, 0}); }, p));
        v.push_back(fslider("Time Scale", "Slow motion below 1.", &g_m.time_scale, 0.1f, 1.0f, 0.1f,
                            [] { g_ch.fire(find("SET_TIME_SCALE"), {f32(g_m.time_scale)}); }));
        std::vector<std::string> w;
        for (const auto &t : weathers) w.push_back(t.name);
        v.push_back(list("Weather", "Choose, then Set Weather.", &g_m.weather, w));
        v.push_back(fslider("Weather Blend (s)", "0: at once.", &g_m.weather_secs, 0, 60, 5));
        v.push_back(button("Set Weather", "", [] {
            g_ch.fire(find("SET_WEATHER_TYPE"), {weathers[g_m.weather].hash, 1, 1, 1, f32(g_m.weather_secs), 0, 1});
        }, p));
        v.push_back(button("Clear Weather Override", "Gives the weather back to the game.", [] {
            g_ch.fire(find("CLEAR_OVERRIDE_WEATHER"), {});
            g_ch.fire(find("CLEAR_WEATHER_TYPE_PERSIST"), {});
        }, p));
        v.push_back(fslider("Wind Speed", "", &g_m.wind, 0, 12, 1, [] { g_ch.fire(find("SET_WIND_SPEED"), {f32(g_m.wind)}); }));
        v.push_back(islider("Explosion Type", "", &g_m.explosion_type, 0, 40, 1));
        v.push_back(button("Explosion Ahead", std::string("An explosion 10 m in front of you.") + exp_note, [] {
            std::vector<uint64_t> a;
            pack(a, ahead(10.0f));
            a.push_back(static_cast<uint64_t>(g_m.explosion_type));
            a.push_back(f32(1.0f));
            a.push_back(1);
            a.push_back(0);
            a.push_back(f32(1.0f));
            g_ch.fire(find("ADD_EXPLOSION"), a);
        }, p && x));
        v.push_back(check("Population Override", "Sets the ped and vehicle density below.", &g_m.density));
        v.push_back(fslider("Ped Density", "", &g_m.peds, 0, 1, 0.1f));
        v.push_back(fslider("Vehicle Density", "", &g_m.vehicles, 0, 1, 0.1f));
        v.push_back(fslider("Clear Radius (m)", "", &g_m.clear_radius, 10, 500, 10));
        v.push_back(button("Clear Area", "Removes peds and vehicles around you.", [] {
            std::vector<uint64_t> a;
            pack(a, g_me.pos);
            a.push_back(f32(g_m.clear_radius));
            a.push_back(0x100001);
            g_ch.fire(find("CLEAR_AREA"), a);
        }, p));
        break;
    }
    case TELEPORT:
        v.push_back(button("Teleport To Waypoint", std::string("Place a waypoint on the map first.") + exp_note, [] { g_m.wp_step = 1; },
                           p && x && g_m.wp_step == 0));
        g.noclip_wanted = g_noclip.on;
        v.push_back(check("No Clip", noclip_help, &g.noclip_wanted, [] { g_noclip.set(g.noclip_wanted); }, p));
        v.push_back(button("Into Nearest Vehicle", std::string("Puts you in the driver seat of the nearest vehicle.") + exp_note,
                           [] { g_nearest.start(); }, p && x));
        if (!g_nearest.note.empty())
            v.push_back(button("Status: " + g_nearest.note, "", {}, false));
        v.push_back(button("Teleport 5 m Forward", "", [] { teleport(ahead(5.0f)); }, p));
        v.push_back(button("Teleport 50 m Up", "", [] { teleport({g_me.pos.x, g_me.pos.y, g_me.pos.z + 50.0f}); }, p));
        v.push_back(button("Save Current Position", "Adds where you stand to the list below.", [] { g_m.saved.push_back(g_me.pos); }, p));
        for (size_t i = 0; i < g_m.saved.size(); ++i) {
            const vec at = g_m.saved[i];
            char l[64];
            sprintf_s(l, "Saved %zu", i + 1);
            char r[64];
            sprintf_s(r, "%.0f %.0f %.0f", at.x, at.y, at.z);
            item it = button(l, "Teleports you there.", [at] { teleport(at); }, p);
            it.right = r;
            v.push_back(it);
        }
        break;
    case PEDS: {
        if (g_ped_last >= 0) {
            const int i = g_ped_last;
            v.push_back(button(std::string("Spawn Again: ") + perschars[i].name, std::string("The last one chosen.") + exp_note,
                               [i] { g_peds.start(perschars[i].hash, perschars[i].name); }, p && x && g_peds.step == 0));
        }
        if (!g_peds.note.empty())
            v.push_back(button("Status: " + g_peds.note, "", {}, false));
        v.push_back(button("Make Last Ped A Bodyguard", std::string("The last spawned ped joins your group and follows you.") + exp_note,
                           [] { bodyguard_last(); }, p && x && (g_peds.ped[0] | g_peds.ped[1]) != 0));
        v.push_back(button("Delete Last Ped", std::string("") + exp_note, [] { delete_last_ped(); }, p && x && (g_peds.ped[0] | g_peds.ped[1]) != 0));
        for (int c = 0; c < static_cast<int>(sizeof(perschar_categories) / sizeof(perschar_categories[0])); ++c) {
            item it = button(perschar_categories[c], "", [c] {
                g.ped_cat = c;
                g.sel[PED_LIST] = g.top[PED_LIST] = 0;
                g.stack.push_back(PED_LIST);
            });
            it.right = "\xE2\x86\x92";
            v.push_back(it);
        }
        v.push_back(sub("Cutscene Models", "Become a cutscene character (model names of medium confidence).", CUTSCENE_PEDS));
        break;
    }
    case PED_LIST:
        if (!g_peds.note.empty())
            v.push_back(button("Status: " + g_peds.note, "", {}, false));
        for (int i = 0; i < static_cast<int>(sizeof(perschars) / sizeof(perschars[0])); ++i) {
            if (std::strcmp(perschars[i].category, perschar_categories[g.ped_cat]) != 0) continue;
            v.push_back(button(perschars[i].label, std::string("Spawns ") + perschars[i].name + " next to you." +
                               (perschars[i].uses ? "" : " Not used by the game's scripts.") + exp_note,
                               [i] { g_ped_last = i; g_peds.start(perschars[i].hash, perschars[i].name); }, p && x && g_peds.step == 0));
        }
        break;
    case OUTFITS: {
        g_outfits.watch_until = GetTickCount() + 1500;
        char r[32];
        // The scanner: which outfits (numbered and named guesses: shower, towel, nude...) the game accepts for Jason and
        // Lucia; each found one is a button that puts it on (persistent character + the ped you play now).
        v.push_back(check("Wet Look (After The Shower)", std::string("The wetness the shower scene leaves; off dries you.") + exp_note,
                          &g_wet, [] { wet_look(g_wet); }, p && x));
        for (int who = 0; who < 2; ++who) {
            const uint32_t def = who ? perschar_lucia : perschar_jason;
            const std::string name = who ? "Lucia" : "Jason";
            v.push_back(button("Take " + name + "'s Hat Off", std::string("Clears the remembered hat slot.") + exp_note,
                               [def] { g_ch.fire(&head_slot_clear, {def, 0}); }, p && x));
            for (const auto &h : seen_hats) {
                const uint32_t key = h.key;
                v.push_back(button(name + ": " + h.label, std::string("Puts it in the hat slot.") + exp_note,
                                   [def, key] { g_ch.fire(&head_slot_clear, {def, 0}); g_ch.fire(&head_slot_set, {def, key, 0}); }, p && x));
            }
        }
        v.push_back(button("Find Outfits The Game Has", std::string("Tries outfit_00-99 and names like shower, towel, nude on Jason and Lucia "
                           "and lists the ones the game accepts (about a minute; your outfit is put back after).") + exp_note,
                           [] { g_outfit_scan.start(); }, p && x && g_outfit_scan.step < 0));
        if (!g_outfit_scan.note.empty())
            v.push_back(button("Scan: " + g_outfit_scan.note, "", {}, false));
        for (const auto &f : g_outfit_scan.found) {
            const uint32_t def = f.def, h = f.hash;
            v.push_back(button(std::string(f.who) + ": " + f.name, "Puts this outfit on (the character, and the ped you play now)." + std::string(exp_note),
                               [def, h] { set_outfit(def, h); ped_outfit(g_me.ped, h); }, p && x));
        }
        // Numbered outfits: pick a number with left/right, it is put on at once. A model only has some numbers; the others do nothing.
        v.push_back(islider("Jason Outfit Number", std::string("outfit_00 is his default; changes on the next spawn or at once.") + exp_note,
                            &g_outfit_jason, 0, 40, 1, [] { set_outfit(perschar_jason, outfit_hash(g_outfit_jason)); }));
        v.push_back(islider("Lucia Outfit Number", std::string("outfit_00 is her default; changes on the next spawn or at once.") + exp_note,
                            &g_outfit_lucia, 0, 40, 1, [] { set_outfit(perschar_lucia, outfit_hash(g_outfit_lucia)); }));
        v.push_back(islider("Your Ped's Outfit Number", std::string("Asks the game to dress the ped you play now in this outfit.") + exp_note,
                            &g_outfit_me, 0, 40, 1, [] { ped_outfit(g_me.ped, outfit_hash(g_outfit_me)); }));
        v.push_back(islider("Last Spawned Ped's Outfit Number", std::string("Dresses the last ped you spawned.") + exp_note,
                            &g_outfit_ped, 0, 40, 1, [] { ped_outfit(g_peds.ped, outfit_hash(g_outfit_ped)); }));
        for (int who = 0; who < 2; ++who) {
            const bool j = who == 0;
            const uint32_t def = j ? perschar_jason : perschar_lucia;
            const uint32_t now = j ? g_outfits.now_jason : g_outfits.now_lucia;
            uint32_t *saved = j ? g_outfits.saved_jason : g_outfits.saved_lucia;
            const std::string name = j ? "Jason" : "Lucia";
            sprintf_s(r, "%08X", now);
            item cur = button(name + ": Current Outfit", "The outfit id the game has for " + name + " now.", {}, false);
            cur.right = now ? r : "...";
            v.push_back(cur);
            for (int s = 0; s < 3; ++s) {
                const std::string n = std::to_string(s + 1);
                v.push_back(button("Save " + name + "'s Outfit To Slot " + n, "Remembers the current outfit (until the game closes).",
                                   [saved, s, j] { saved[s] = j ? g_outfits.now_jason : g_outfits.now_lucia; }, now != 0));
                item w = button("Wear " + name + " Slot " + n, std::string("Puts the saved outfit back on.") + exp_note,
                                [def, saved, s] { set_outfit(def, saved[s]); }, p && x && saved[s] != 0);
                if (saved[s]) { sprintf_s(r, "%08X", saved[s]); w.right = r; }
                v.push_back(w);
            }
        }
        for (const auto &o : outfit_presets) {
            const uint32_t def = o.def, outfit = o.outfit;
            const char *pc = o.perschar;
            v.push_back(button(std::string("Spawn ") + o.label, std::string("Dresses the character in this outfit, then spawns them.") + exp_note,
                               [def, outfit, pc] { set_outfit(def, outfit); g_peds.start(def, pc); }, p && x && g_peds.step == 0));
        }
        break;
    }
    case CUTSCENE_PEDS:
        for (const auto &cm : cutscene_models) {
            const uint64_t id = cm.id;
            v.push_back(button(std::string("Become ") + cm.label, std::string(cm.name) + ": turns you into this model." + exp_note,
                               [id] { become(id); }, p && x));
        }
        break;
    case WEAPON_LIST:
        for (const auto &w : weapon_hashes) {
            if (std::strcmp(w.category, weapon_categories[g.weapon_cat]) != 0) continue;
            const uint32_t h = w.hash;
            v.push_back(button(w.name, std::string("Gives and equips it.") + exp_note,
                               [h] { g_ch.fire(&give_weapon_async, give_weapon_args(g_me.ped, h, g_m.ammo_amount, true)); }, p && x));
        }
        break;
    case ALL_VEHICLES:
        for (int c = 0; c < static_cast<int>(sizeof(vehicle_categories) / sizeof(vehicle_categories[0])); ++c) {
            item it = button(vehicle_categories[c], "", [c] {
                g.veh_cat = c;
                g.sel[VEH_LIST] = g.top[VEH_LIST] = 0;
                g.stack.push_back(VEH_LIST);
            });
            it.right = "\xE2\x86\x92";
            v.push_back(it);
        }
        break;
    case VEH_LIST:
        if (!g_spawn.note.empty())
            v.push_back(button("Status: " + g_spawn.note, "", {}, false));
        for (const auto &vm : vehicle_models) {
            if (std::strcmp(vm.category, vehicle_categories[g.veh_cat]) != 0) continue;
            const uint64_t id = vm.id;
            v.push_back(button(vm.label, std::string("Spawns it next to you (") + vm.name + (vm.high ? ")." : ", name not confirmed).") + exp_note,
                               [id] { g_spawn.start(id); }, p && x && g_spawn.step == 0));
        }
        break;
    case CHEATS: {
        // Cheat codes: larp (version 3) or a host with VICTORY_TRAINER_PAD=1 presses them; elsewhere they need Experimental.
        const bool press_ok = g_can_press_pad || x;
        v.push_back(button("How It Works", "Take your phone out first (or turn on the option below), then pick a cheat: the menu closes and the "
                           "code is pressed for you (LB+RB held, then the D-pad), on a controller or the keyboard. A cheat works "
                           "once the game has unlocked cheats in your save: Check Cheats Unlocked says whether it has.", {}, false));
        if (!g_cheat.note.empty())
            v.push_back(button("Status: " + g_cheat.note, "", {}, false));
        if (!g_money.note.empty())
            v.push_back(button("Check: " + g_money.note, "", {}, false));
        // Money (Add/Remove Money, the balance) is on its own Money page (vi_money.hpp).
        v.push_back(button("Check Cheats Unlocked", "Reads whether cheats are unlocked in your save (the unlock the game's cheat "
                           "script checks).", [] { g_money.start(); }, p));
        v.push_back(check("Take The Phone Out First", "Presses D-pad up before the code (a guess: it may not be the phone button).",
                          &g_cheat.phone_first));
        for (const auto &c : cheats) {
            const char *seq = c.seq;
            const char *label = c.label;
            v.push_back(button(c.label, std::string("Code: LB+RB + ") + c.seq + (c.exact ? "" : " (code not fully known)") +
                                            (g_can_press_pad ? "" : exp_note),
                               [seq, label] { g.open = false; g_cheat.start(seq, label); }, press_ok && c.exact && g_cheat.step < 0));
        }
        break;
    }
    case OBJECTS:
        if (!g_spawn.note.empty())
            v.push_back(button("Status: " + g_spawn.note, "", {}, false));
        for (int c = 0; c < static_cast<int>(sizeof(object_categories) / sizeof(object_categories[0])); ++c) {
            item it = button(object_categories[c], "", [c] {
                g.obj_cat = c;
                g.sel[OBJ_LIST] = g.top[OBJ_LIST] = 0;
                g.stack.push_back(OBJ_LIST);
            });
            it.right = "\xE2\x86\x92";
            v.push_back(it);
        }
        break;
    case OBJ_LIST:
        if (!g_spawn.note.empty())
            v.push_back(button("Status: " + g_spawn.note, "", {}, false));
        for (const auto &om : object_models) {
            if (std::strcmp(om.category, object_categories[g.obj_cat]) != 0) continue;
            const uint64_t id = om.id;
            v.push_back(button(om.label, std::string("Spawns it next to you (") + om.name + ")." + exp_note,
                               [id] { g_spawn.start(id, true); }, p && x && g_spawn.step == 0));
        }
        break;
    case CAMERA:
        v.push_back(islider("View Mode (A)", "Candidate view-mode setter: 4 was first person in the previous game.", &g_view_mode, 0, 4, 1));
        v.push_back(button("Set View Mode (A)", std::string("Calls the candidate with the value above.") + exp_note,
                           [] { g_ch.fire(&cam_view_mode_a, {static_cast<uint64_t>(g_view_mode)}); }, x));
        v.push_back(check("First Person Flag (B)", std::string("The other candidate (a bool).") + exp_note, &g_view_flag,
                          [] { g_ch.fire(&cam_view_mode_b, {g_view_flag ? 1ull : 0ull}); }, x));
        break;
    case MISC:
        v.push_back(check("Experimental Features", "Unconfirmed natives (spawning, weapons, waypoint...). They may crash the game.",
                          &g_m.experimental));
        v.push_back(check("Menu On The Right", "", &g.right_side));
        v.push_back(check("Show Coordinates", "Position, heading and speed at the top of the screen.", &g_m.show_coords));
        v.push_back(button("About", "VI Menu: a mod menu for the title on Script Hook VI, after vMenu (GPL-3.0). F5 opens and closes it.", {}));
        break;
    default:
        if (auto it = ext_pages().find(page); it != ext_pages().end()) it->second.build(v, p, x);
        break;
    }
    return v;
}

// ---------------------------------------------------------------- input

enum key { K_NONE, K_UP, K_DOWN, K_LEFT, K_RIGHT, K_SELECT, K_BACK,
           K_PGUP, K_PGDN, K_HOME, K_END, K_PIN, K_SEARCH }; // the last six: vimenu.asi only (vi_menu_ux.hpp)

// One navigation key this frame (with repeat for held arrows), from the keyboard or the pad.
inline key read_key(reshade::api::effect_runtime *rt, uint32_t pad) {
    const uint32_t pressed = pad & ~g.last_pad;
    g.last_pad = pad;
    if (rt->is_key_pressed(VK_UP) || rt->is_key_pressed(VK_NUMPAD8) || (pressed & vx::pad_up)) return K_UP;
    if (rt->is_key_pressed(VK_DOWN) || rt->is_key_pressed(VK_NUMPAD2) || (pressed & vx::pad_down)) return K_DOWN;
    if (rt->is_key_pressed(VK_LEFT) || rt->is_key_pressed(VK_NUMPAD4) || (pressed & vx::pad_left)) return K_LEFT;
    if (rt->is_key_pressed(VK_RIGHT) || rt->is_key_pressed(VK_NUMPAD6) || (pressed & vx::pad_right)) return K_RIGHT;
    if (rt->is_key_pressed(VK_RETURN) || rt->is_key_pressed(VK_NUMPAD5) || (pressed & vx::pad_a)) return K_SELECT;
    if (rt->is_key_pressed(VK_BACK) || rt->is_key_pressed(VK_NUMPAD0) || (pressed & vx::pad_b)) return K_BACK;
    // Repeat while an arrow is held: after 250 ms, every 70 ms, every 35 ms once held over a second (as vMenu speeds up).
    struct { int vk; uint32_t bit; key k; } holds[] = {
        {VK_UP, vx::pad_up, K_UP}, {VK_DOWN, vx::pad_down, K_DOWN}, {VK_LEFT, vx::pad_left, K_LEFT}, {VK_RIGHT, vx::pad_right, K_RIGHT}};
    const DWORD now = GetTickCount();
    for (const auto &h : holds) {
        if (rt->is_key_down(h.vk) || (pad & h.bit)) {
            if (g.held_key != h.vk) { g.held_key = h.vk; g.held_since = now; g.last_repeat = now; return K_NONE; }
            const DWORD every = now - g.held_since > 1250 ? 35 : 70;
            if (now - g.held_since > 250 && now - g.last_repeat >= every) { g.last_repeat = now; return h.k; }
            return K_NONE;
        }
    }
    g.held_key = 0;
    return K_NONE;
}

inline void change(item &it, int dir) {
    switch (it.k) {
    case kind::check:
        if (dir == 0 && it.flag) { *it.flag = !*it.flag; if (it.act) it.act(); }
        break;
    case kind::list:
        if (it.index && !it.options.empty()) {
            const int n = static_cast<int>(it.options.size());
            *it.index = ((*it.index + (dir == 0 ? 1 : dir)) % n + n) % n;
            if (it.act) it.act();
        }
        break;
    case kind::fslider:
        if (it.value && dir) { *it.value = std::clamp(*it.value + dir * it.step, it.lo, it.hi); if (it.act) it.act(); }
        break;
    case kind::islider:
        if (it.index && dir) {
            *it.index = std::clamp(*it.index + dir * static_cast<int>(it.step), static_cast<int>(it.lo), static_cast<int>(it.hi));
            if (it.act) it.act();
        }
        break;
    case kind::sub:
        if (dir == 0) g.stack.push_back(it.sub);
        break;
    case kind::button:
        if (dir == 0 && it.act) it.act();
        break;
    }
}

#ifndef VX_ASI // the ReShade add-on's drawing and frame; vimenu.asi has its own (asi/vimenu_asi.cpp)

// ---------------------------------------------------------------- drawing (vMenu's layout)

inline void draw(const std::vector<item> &items, int page) {
    const ImGuiIO &io = ImGui::GetIO();
    const float s = io.DisplaySize.y / 1080.0f;
    const float w = 432 * s, header = 108 * s, bar = 38 * s, row = 38 * s;
    const float x0 = g.right_side ? io.DisplaySize.x - w - 24 * s : 24 * s, y0 = 24 * s;
    ImDrawList *dl = ImGui::GetForegroundDrawList(nullptr);
    ImFont *font = ImGui::GetFont();
    const float fs = 20 * s;
    auto text = [&](float size, ImVec2 at, ImU32 c, const char *t) { dl->AddText(font, size, at, c, t, nullptr, 0, nullptr); };

    // Header banner.
    dl->AddRectFilledMultiColor(ImVec2(x0, y0), ImVec2(x0 + w, y0 + header), IM_COL32(18, 64, 150, 245), IM_COL32(40, 110, 200, 245),
                                IM_COL32(20, 50, 120, 245), IM_COL32(10, 30, 90, 245));
    const char *banner = "VI Menu";
    const float bs = 54 * s;
    const ImVec2 bsz = menu_text_size(bs, banner);
    text(bs, ImVec2(x0 + (w - bsz.x) * 0.5f, y0 + (header - bsz.y) * 0.5f), IM_COL32(255, 255, 255, 255), banner);

    // Subtitle bar.
    float y = y0 + header;
    dl->AddRectFilled(ImVec2(x0, y), ImVec2(x0 + w, y + bar), IM_COL32(0, 0, 0, 250), 0, 0);
    std::string sub_title = title(page);
    for (auto &c : sub_title) c = static_cast<char>(toupper(static_cast<unsigned char>(c)));
    text(fs, ImVec2(x0 + 10 * s, y + (bar - fs) * 0.5f), IM_COL32(93, 182, 229, 255), sub_title.c_str());
    char counter[32];
    sprintf_s(counter, "%d / %zu", items.empty() ? 0 : g.sel[page] + 1, items.size());
    const ImVec2 csz = menu_text_size(fs, counter);
    text(fs, ImVec2(x0 + w - csz.x - 10 * s, y + (bar - fs) * 0.5f), IM_COL32(255, 255, 255, 255), counter);
    y += bar;

    // Rows (at most 10, scrolled to keep the selection in view).
    const int max_rows = 10;
    int &top = g.top[page];
    const int sel = g.sel[page];
    if (sel < top) top = sel;
    if (sel >= top + max_rows) top = sel - max_rows + 1;
    for (int i = top; i < static_cast<int>(items.size()) && i < top + max_rows; ++i) {
        const item &it = items[i];
        const bool on = i == sel;
        dl->AddRectFilled(ImVec2(x0, y), ImVec2(x0 + w, y + row), on ? IM_COL32(245, 245, 245, 250) : IM_COL32(0, 0, 0, 165), 0, 0);
        const ImU32 tc = !it.enabled ? IM_COL32(120, 120, 120, 255) : on ? IM_COL32(0, 0, 0, 255) : IM_COL32(245, 245, 245, 255);
        const float ty = y + (row - fs) * 0.5f;
        text(fs, ImVec2(x0 + 10 * s, ty), tc, it.label.c_str());
        // Right side.
        std::string r = it.right;
        switch (it.k) {
        case kind::sub: r = "\xE2\x86\x92"; break; // arrow
        case kind::list: if (it.index && !it.options.empty()) r = "< " + it.options[*it.index % it.options.size()] + " >"; break;
        case kind::fslider: { char b[32]; sprintf_s(b, "< %.1f >", it.value ? *it.value : 0.0f); r = b; break; }
        case kind::islider: { char b[32]; sprintf_s(b, "< %d >", it.index ? *it.index : 0); r = b; break; }
        case kind::check: {
            const float bx = x0 + w - 34 * s, by = y + 7 * s, bw = 24 * s;
            dl->AddRect(ImVec2(bx, by), ImVec2(bx + bw, by + bw), tc, 2 * s, 0, 2 * s);
            if (it.flag && *it.flag) {
                dl->AddLine(ImVec2(bx + 5 * s, by + 12 * s), ImVec2(bx + 10 * s, by + 18 * s), tc, 3 * s);
                dl->AddLine(ImVec2(bx + 10 * s, by + 18 * s), ImVec2(bx + 20 * s, by + 6 * s), tc, 3 * s);
            }
            break;
        }
        case kind::button: break;
        }
        if (!r.empty()) {
            const char *rt = r.c_str();
            const bool arrow = it.k == kind::sub;
            const float rs = arrow ? fs * 1.2f : fs;
            const ImVec2 rsz = arrow ? ImVec2(14 * s, rs) : menu_text_size(rs, rt);
            if (arrow) {
                const float ax = x0 + w - 24 * s, ay = y + row * 0.5f;
                dl->AddTriangleFilled(ImVec2(ax, ay - 6 * s), ImVec2(ax, ay + 6 * s), ImVec2(ax + 9 * s, ay), tc);
            } else {
                text(rs, ImVec2(x0 + w - rsz.x - 10 * s, ty), tc, rt);
            }
        }
        y += row;
    }
    // Description.
    if (sel < static_cast<int>(items.size()) && !items[sel].desc.empty()) {
        y += 4 * s;
        const char *d = items[sel].desc.c_str();
        const float wrap = w - 20 * s;
        const ImVec2 dsz = ImGui::CalcTextSize(d, nullptr, false, wrap / (fs / ImGui::GetFontSize()));
        const float dh = dsz.y * (fs / ImGui::GetFontSize()) + 16 * s;
        dl->AddRectFilled(ImVec2(x0, y), ImVec2(x0 + w, y + dh), IM_COL32(0, 0, 0, 165), 0, 0);
        dl->AddRectFilled(ImVec2(x0, y), ImVec2(x0 + w, y + 3 * s), IM_COL32(0, 0, 0, 255), 0, 0);
        dl->AddText(font, fs, ImVec2(x0 + 10 * s, y + 8 * s), IM_COL32(245, 245, 245, 255), d, nullptr, wrap, nullptr);
    }
}

// ---------------------------------------------------------------- per frame

// F5 opens and closes it; while open the game gets no keyboard or mouse (ReShade blocks them).
inline void frame(reshade::api::effect_runtime *rt, uint32_t pad) {
    if (rt->is_key_pressed(VK_F5)) {
        g.open = !g.open;
        g.last_pad = pad;
    }
    // The host gives the title no pad or keys while it is open.
    g_ch.set_menu_open(g.open);
    // Noclip flies while the menu is closed (its keys are the menu's otherwise).
    if (!g.open)
        g_noclip.tick([rt](int vk) { return rt->is_key_down(static_cast<uint32_t>(vk)); });
    if (g_m.show_coords && g_me.have) {
        char t[128];
        sprintf_s(t, "X %.1f  Y %.1f  Z %.1f  |  heading %.0f  |  %.0f km/h", g_me.pos.x, g_me.pos.y, g_me.pos.z, g_me.heading, g_me.speed * 3.6f);
        const ImGuiIO &io = ImGui::GetIO();
        const float fs = 18 * io.DisplaySize.y / 1080.0f;
        const ImVec2 sz = menu_text_size(fs, t);
        ImDrawList *dl = ImGui::GetForegroundDrawList(nullptr);
        const ImVec2 at((io.DisplaySize.x - sz.x) * 0.5f, 8.0f);
        dl->AddRectFilled(ImVec2(at.x - 8, at.y - 4), ImVec2(at.x + sz.x + 8, at.y + sz.y + 4), IM_COL32(0, 0, 0, 150), 4, 0);
        dl->AddText(ImGui::GetFont(), fs, at, IM_COL32(255, 255, 255, 255), t, nullptr, 0, nullptr);
    }
    if (!g.open)
        return;
    rt->block_input_next_frame();
    const int page = g.stack.back();
    std::vector<item> items = build(page);
    int &sel = g.sel[page];
    if (sel >= static_cast<int>(items.size())) sel = items.empty() ? 0 : static_cast<int>(items.size()) - 1;
    switch (read_key(rt, pad)) {
    case K_UP: if (!items.empty()) sel = (sel - 1 + static_cast<int>(items.size())) % static_cast<int>(items.size()); break;
    case K_DOWN: if (!items.empty()) sel = (sel + 1) % static_cast<int>(items.size()); break;
    case K_LEFT: if (!items.empty() && items[sel].enabled) change(items[sel], -1); break;
    case K_RIGHT: if (!items.empty() && items[sel].enabled) change(items[sel], +1); break;
    case K_SELECT: if (!items.empty() && items[sel].enabled) change(items[sel], 0); break;
    case K_BACK:
        if (g.stack.size() > 1) g.stack.pop_back(); else g.open = false;
        break;
    default: break;
    }
    if (g.open) {
        const int now_page = g.stack.back();
        draw(now_page == page ? items : build(now_page), now_page);
    }
}

#endif // VX_ASI

} // namespace vx::vmenu
