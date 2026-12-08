// Offline checks of the "More Features" pages (vi_features.hpp), included by harness.cpp inside its anonymous
// namespace. features_answer() is asked by native_call() before its own answers: it records the calls these checks
// look at and answers the entity-kind reads for the aimed entity (0x5555:0x6666).
// SPDX-License-Identifier: GPL-3.0-or-later

int g_feat_aimed_kind = 1; // what IS_ENTITY_A_PED / IS_ENTITY_A_VEHICLE say of 0x5555:0x6666: 1 a person, 2 a vehicle
std::map<std::string, std::vector<std::vector<uint64_t>>> g_feat_seen;
const std::set<std::string> g_feat_watch = {"SET_ENTITY_HEALTH", "TASK_HANDS_UP", "SET_PED_CONFIG_FLAG", "SET_ATTRIBUTE_BASE_RANK",
                                            "_ADD_VEHICLE_RECIPE", "SET_ENTITY_AS_MISSION_ENTITY", "TASK_KNOCKED_OUT",
                                            "_SET_STORY_CHARACTER_TEMPERAMENT_SUPPRESSED", "_CLEAR_CRIME_RECORD_FOR_PED",
                                            "_ABSOLVE_PED_CRIMES", "_DISCARD_CRIMES_OF_PED", "SET_MINIMAP_HIDE_FOW",
                                            "REQUEST_COLLISION_AT_COORD", "FREEZE_ENTITY_POSITION", "SET_ENTITY_COORDS",
                                            "ADD_EXPLOSION", "_CUFF_PED", "SET_ENABLE_HANDCUFFS", "SET_WAYPOINT_OFF"};
// The strike checks: the camera's line hits (10, 20, 5).
bool g_probe_test = false;
// The waypoint teleport check: a waypoint at (1000, 2000), the ground there (15.0) found on the second probe, collision
// around the entity loaded on the second ask.
bool g_wp_test = false;
int g_wp_probes = 0, g_wp_loads = 0;

bool features_answer(const std::string &name) {
    if (g_feat_watch.count(name)) g_feat_seen[name].push_back(g_args);
    if (g_wp_test) {
        if (name == "IS_WAYPOINT_ACTIVE") { g_ret[0] = 1; return true; }
        if (name == "_GET_WAYPOINT_COORDS") { g_ret[0] = f32(1000.0f) | (f32(2000.0f) << 32); g_ret[1] = 0; return true; }
        if (name == "GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD" && g_args.size() == 4) {
            if (++g_wp_probes >= 2) {
                const float z = 15.0f;
                std::memcpy(reinterpret_cast<void *>(g_args[2]), &z, 4);
                g_ret[0] = 1;
            }
            return true;
        }
        if (name == "HAS_COLLISION_LOADED_AROUND_ENTITY") { g_ret[0] = ++g_wp_loads >= 2 ? 1 : 0; return true; }
    }
    if (g_probe_test && name == "GET_SHAPE_TEST_RESULT" && g_args.size() == 6) {
        reinterpret_cast<uint64_t *>(g_args[1])[0] = 1;
        auto *end = reinterpret_cast<uint64_t *>(g_args[2]);
        end[0] = f32(10.0f) | (f32(20.0f) << 32);
        end[1] = f32(5.0f);
        g_ret[0] = 2;
        return true;
    }
    const bool aimed = g_args.size() == 2 && g_args[0] == 0x5555 && g_args[1] == 0x6666;
    if (name == "IS_ENTITY_A_PED" && aimed) { g_ret[0] = g_feat_aimed_kind == 1 ? 1 : 0; return true; }
    if (name == "IS_ENTITY_A_VEHICLE" && aimed) { g_ret[0] = g_feat_aimed_kind == 2 ? 1 : 0; return true; }
    return false;
}

bool feat_saw(const char *name, const std::vector<uint64_t> &a) {
    for (const auto &v : g_feat_seen[name])
        if (v == a) return true;
    return false;
}
bool feat_logged(const char *t) {
    for (const auto &l : g_logs)
        if (l.find(t) != std::string::npos) return true;
    return false;
}
bool feat_wait_saw(const char *name, const std::vector<uint64_t> &a) {
    for (int i = 0; i < 40 && !feat_saw(name, a); ++i) wait_real(100);
    return feat_saw(name, a);
}
bool feat_wait_log(const char *t) {
    for (int i = 0; i < 40 && !feat_logged(t); ++i) wait_real(100);
    return feat_logged(t);
}
bool feat_go(const char *label) {
    for (int i = 0; i < 80; ++i) {
        if (selected(g_menu).rfind(label, 0) == 0) return true;
        press(0x80);
    }
    return false;
}
std::string feat_upper(std::string s) {
    for (auto &c : s) c = static_cast<char>(toupper(static_cast<unsigned char>(c)));
    return s;
}
bool feat_open(const char *label) {
    if (!feat_go(label)) return false;
    press(0x4);
    wait_real(200);
    return feat_upper(title(g_menu)).find(feat_upper(label)) != std::string::npos;
}

void features_checks(const std::string &main_title) {
    std::printf("---- More Features\n");
    while (title(g_menu) != main_title && g_menu_shown) press(0x8);
    bool there = feat_go("Misc Settings");
    if (there) { press(0x4); there = feat_go("Experimental Features"); }
    if (there && right_of_selected(g_menu) != "[x]") press(0x4);
    check(there && right_of_selected(g_menu) == "[x]", "Experimental Features on for the More Features checks");
    while (title(g_menu) != main_title && g_menu_shown) press(0x8);

    check(feat_open("More Features"), "More Features is on the main menu and opens");
    show("More Features");
    check(g_menu.find("Weapon Fun") != std::string::npos && g_menu.find("Nearest Person") != std::string::npos &&
              g_menu.find("Character Flags") != std::string::npos && g_menu.find("(Experimental Is Off)") == std::string::npos,
          "... with its pages listed (Experimental on: no off note)");
    const std::string root = title(g_menu);

    // Utility gun, Delete: aimed at 0x5555:0x6666 and shooting -> it is made a mission entity, then deleted.
    there = feat_open("Weapon Fun");
    check(there, "Weapon Fun opens");
    if (there) {
        there = feat_go("Utility Gun");
        if (there) { press(0x200); press(0x200); }
        check(there && right_of_selected(g_menu).find("Delete") != std::string::npos, "Utility Gun set to Delete");
        g_aiming = g_shooting = true;
        check(feat_wait_saw("SET_ENTITY_AS_MISSION_ENTITY", {0x5555, 0x6666, 1, 1}) && feat_wait_log("vimenu: features: deleted 5555:6666"),
              "Delete gun: shooting while aiming makes the aimed entity a mission entity to delete it (logged)");
        g_shooting = false;
        wait_real(300);
        if (there) { press(0x100); press(0x100); }
        check(right_of_selected(g_menu).find("Off") != std::string::npos, "Utility Gun back to Off");

        // One-Hit Kill: the aimed person's health to 0, with you as the source.
        there = feat_go("One-Hit Kill");
        if (there) press(0x4);
        check(there && right_of_selected(g_menu) == "[x]", "One-Hit Kill on");
        g_feat_aimed_kind = 1;
        g_shooting = true;
        check(feat_wait_saw("SET_ENTITY_HEALTH", {0x5555, 0x6666, 0, 0x1111, 0x2222, 1, 1}),
              "One-Hit Kill: SET_ENTITY_HEALTH(aimed, 0, you, 1, 1) when you shoot a person");
        g_shooting = false;
        wait_real(300);
        if (there) press(0x4);
        check(right_of_selected(g_menu) == "[ ]", "One-Hit Kill off");
        g_aiming = false;
        press(0x8);
    }

    // Nearest Person > Hands Up: the nearest other person (the stand-in answers you first, then 0xCCCC:0xDDDD).
    there = feat_open("Nearest Person");
    check(there, "Nearest Person opens");
    if (there) {
        there = feat_go("Hands Up");
        if (there) press(0x4);
        check(there && feat_wait_saw("TASK_HANDS_UP", {0xCCCC, 0xDDDD, ~0ull, 0x1111, 0x2222, ~0ull, 0}),
              "Hands Up: TASK_HANDS_UP(nearest other person, -1, you, -1, 0), never you");
        check(feat_logged("vimenu: features: Hands Up: cccc:dddd"), "... logged with who it went to");
        press(0x8);
    }

    // Character Flags: No Weapon Wear sets flag 294 on you, reads it back (logged), and sets it back when off.
    there = feat_open("Character Flags");
    check(there, "Character Flags opens");
    if (there) {
        there = feat_go("No Weapon Wear");
        if (there) press(0x4);
        check(there && feat_wait_saw("SET_PED_CONFIG_FLAG", {0x1111, 0x2222, 294, 1}) &&
                  feat_wait_log("vimenu: features: No Weapon Wear on: flag 294 reads"),
              "No Weapon Wear: SET_PED_CONFIG_FLAG(you, 294, 1), read back and logged");
        if (there) press(0x4);
        check(feat_wait_saw("SET_PED_CONFIG_FLAG", {0x1111, 0x2222, 294, 0}) && feat_wait_log("vimenu: features: No Weapon Wear off: flags set back"),
              "... off: SET_PED_CONFIG_FLAG(you, 294, 0)");
        press(0x8);
    }

    // Attribute Ranks > Set Base Rank (attribute 0, rank 100 at first).
    there = feat_open("Attribute Ranks");
    check(there, "Attribute Ranks opens");
    if (there) {
        there = feat_go("Set Base Rank");
        if (there) press(0x4);
        check(there && feat_wait_saw("SET_ATTRIBUTE_BASE_RANK", {0x1111, 0x2222, 0, 100}), "Set Base Rank: SET_ATTRIBUTE_BASE_RANK(you, 0, 100)");
        press(0x8);
    }

    // Vehicle Fun > Randomize This Vehicle, in a vehicle: looks queued on it.
    g_in_car = true;
    wait_real(700);
    there = feat_open("Vehicle Fun");
    check(there, "Vehicle Fun opens");
    if (there) {
        const size_t before = g_feat_seen["_ADD_VEHICLE_RECIPE"].size();
        there = feat_go("Randomize This Vehicle");
        if (there) press(0x4);
        bool on_car = false;
        for (int i = 0; i < 60 && !on_car; ++i) {
            wait_real(100);
            const auto &v = g_feat_seen["_ADD_VEHICLE_RECIPE"];
            for (size_t k = before; k < v.size(); ++k)
                if (v[k].size() == 3 && v[k][0] == 0x3333 && v[k][1] == 0x4444) on_car = true;
        }
        check(there && on_car, "Randomize This Vehicle: a look recipe added to your vehicle (3333:4444)");
        press(0x8);
    }
    g_in_car = false;
    wait_real(500);

    // Weapon Kits > SWAT Kit: the give is asked (logged).
    there = feat_open("Weapon Kits");
    check(there, "Weapon Kits opens");
    if (there) {
        there = feat_go("SWAT Kit");
        const size_t calls0 = g_script_calls.size();
        if (there) press(0x4);
        check(there && feat_wait_log("vimenu: features: giving the SWAT kit (5 weapons)"), "SWAT Kit gives 5 weapons (logged)");
        for (int i = 0; i < 40 && g_script_calls.size() < calls0 + 5; ++i) wait_real(100);
        check(g_script_calls.size() == calls0 + 5, "... five gives through larp's give wrapper");
        wait_real(300);
        press(0x8);
    }

    check(title(g_menu) == root, ("back on More Features (on '" + title(g_menu) + "')").c_str());
    bool mismatch = false;
    for (const auto &l : g_logs)
        if (l.find("vimenu: features: not called:") != std::string::npos) { mismatch = true; std::printf("  %s\n", l.c_str()); }
    check(!mismatch, "More Features: every call matched its native's cell count (no 'not called' in the log)");
    while (title(g_menu) != main_title && g_menu_shown) press(0x8);
}

// The more2 batch (Experimental still on from features_checks): Criminal Profile's lock and Clear Bounty & Heat.
void more2_checks(const std::string &main_title) {
    std::printf("---- more2\n");
    while (title(g_menu) != main_title && g_menu_shown) press(0x8);
    bool there = feat_open("Player Related Options") && feat_open("Player Options") && feat_open("Criminal Profile");
    check(there, "Player Related Options > Player Options > Criminal Profile opens");
    if (there) {
        bool row = feat_go("Lock Profile");
        if (row) press(0x4);
        check(row && right_of_selected(g_menu) == "[x]" && feat_wait_saw("_SET_STORY_CHARACTER_TEMPERAMENT_SUPPRESSED", {0x257E5BAC, 1}) &&
                  feat_wait_saw("_SET_STORY_CHARACTER_TEMPERAMENT_SUPPRESSED", {0x2FE5AF54, 1}),
              "Lock Profile: _SET_STORY_CHARACTER_TEMPERAMENT_SUPPRESSED(jason, 1) and (lucia, 1)");
        if (row) press(0x4);
        check(right_of_selected(g_menu) == "[ ]" && feat_wait_saw("_SET_STORY_CHARACTER_TEMPERAMENT_SUPPRESSED", {0x257E5BAC, 0}) &&
                  feat_wait_saw("_SET_STORY_CHARACTER_TEMPERAMENT_SUPPRESSED", {0x2FE5AF54, 0}),
              "... off: (jason, 0) and (lucia, 0)");
        row = feat_go("Clear Bounty");
        if (row) press(0x4);
        check(row && feat_wait_saw("_CLEAR_CRIME_RECORD_FOR_PED", {0x1111, 0x2222, 1}) &&
                  feat_wait_saw("_ABSOLVE_PED_CRIMES", {0x1111, 0x2222, 0, 0x1111, 0x2222}) &&
                  feat_wait_saw("_DISCARD_CRIMES_OF_PED", {0x1111, 0x2222}),
              "Clear Bounty & Heat: the three law calls on you, in the scripts' shapes");
    }
    while (title(g_menu) != main_title && g_menu_shown) press(0x8);

    // Teleport To Waypoint (Experimental): frozen above, collision asked for at the waypoint, ground found, placed on it
    // still frozen, let go once collision around you has loaded (logged).
    there = feat_open("Teleport Options");
    check(there, "Teleport Options opens");
    if (there) {
        g_wp_test = true;
        g_wp_probes = g_wp_loads = 0;
        const size_t loads0 = g_feat_seen["REQUEST_COLLISION_AT_COORD"].size();
        const bool row = feat_go("Teleport To Waypoint");
        if (row) press(0x4);
        const uint64_t xy = f32(1000.0f) | (f32(2000.0f) << 32);
        check(row && feat_wait_saw("FREEZE_ENTITY_POSITION", {0x1111, 0x2222, 1}) &&
                  feat_wait_saw("SET_ENTITY_COORDS", {0x1111, 0x2222, xy, f32(500.0f), 0, 1, 1, 0, f32(-1.0f)}),
              "Teleport To Waypoint: you frozen and held 500 m above the waypoint while it loads");
        bool asked = false;
        for (int i = 0; i < 40 && !asked; ++i) {
            const auto &v = g_feat_seen["REQUEST_COLLISION_AT_COORD"];
            for (size_t k = loads0; k < v.size(); ++k) asked |= v[k].size() == 2 && v[k][0] == xy;
            if (!asked) wait_real(100);
        }
        check(asked, "... REQUEST_COLLISION_AT_COORD(waypoint) asked with the ground probes");
        check(feat_wait_saw("SET_ENTITY_COORDS", {0x1111, 0x2222, xy, f32(16.0f), 0, 1, 1, 0, f32(-1.0f)}),
              "... then put on the ground found (15.0 + 1)");
        check(feat_wait_log("vimenu: teleport: landed at (1000.0, 2000.0), collision loaded after 2 checks") &&
                  feat_saw("FREEZE_ENTITY_POSITION", {0x1111, 0x2222, 0}) && g_wp_loads >= 2,
              "... and let go only once HAS_COLLISION_LOADED_AROUND_ENTITY said loaded (logged)");
        g_wp_test = false;
    }
    while (title(g_menu) != main_title && g_menu_shown) press(0x8);

    // Player Appearance > Undress, Keep Hair & Beard: the look saved, the full look captured, each clothing slot emptied
    // (never hair or beard), then finalized and applied to you through larp's look wrappers.
    there = feat_open("Player Related Options") && feat_open("Player Appearance");
    check(there, "Player Related Options > Player Appearance opens");
    if (there && feat_go("Undress, Keep Hair")) {
        const size_t calls0 = g_script_calls.size(), rem0 = g_removes.size();
        press(0x4);
        for (int i = 0; i < 60 && g_script_calls.size() == calls0; ++i) { wait_real(100); ticks(2); }
        std::set<uint64_t> slots;
        bool all_req = true;
        for (size_t k = rem0; k < g_removes.size(); ++k) {
            slots.insert(g_removes[k].size() == 2 ? g_removes[k][1] : 0);
            all_req &= g_removes[k].size() == 2 && g_removes[k][0] == 0x60043;
        }
        check(g_removes.size() - rem0 == 32 && slots.size() == 32 && all_req && slots.count(0x1B3E549C) && slots.count(0x1D4C528A) &&
                  slots.count(0xD7C6BADD) && slots.count(0x768BC00A),
              "Undress, Keep Hair & Beard: 32 clothing slots emptied in the request (shirts, pants, shoes, underwear...)");
        check(!slots.count(0x864B03AE) && !slots.count(0x44D2709F) && !slots.count(0x83BC550A) && !slots.count(0x435C1AA9) &&
                  !slots.count(0x1B2AE76C),
              "... never hair, beard, their colours or piercings");
        check(feat_logged("vimenu: undress: undress keep hair: 32 of 32 clothing slots emptied"), "... logged with the count");
        check(g_script_calls.size() == calls0 + 1 && g_script_calls.back().offset == 0xFFFFFF05u && g_script_calls.back().cells[0] == 0x60043,
              "... then finalized through the look wrapper (0xFFFFFF05)");
        if (g_script_calls.size() == calls0 + 1) {
            finish_task(g_script_calls.back().task);
            for (int i = 0; i < 40 && g_script_calls.size() == calls0 + 1; ++i) { wait_real(100); ticks(2); }
            const bool applied = g_script_calls.size() == calls0 + 2 && g_script_calls.back().offset == 0xFFFFFF06u &&
                                 g_script_calls.back().cells[0] == 0x1111 && g_script_calls.back().cells[1] == 0x2222;
            check(applied, "... and applied to you (0xFFFFFF06)");
            if (applied) {
                finish_task(g_script_calls.back().task);
                check(feat_wait_log("vimenu: status: undress keep hair: done"), "... and the status says done");
            }
        }
    } else {
        check(false, "Undress, Keep Hair & Beard is on Player Appearance");
    }
    while (title(g_menu) != main_title && g_menu_shown) press(0x8);

    // Misc Settings > Population & Environment > Show Whole Map: SET_MINIMAP_HIDE_FOW(1), off (0).
    there = feat_go("Misc Settings"); // its page is titled "Miscellaneous Settings"
    if (there) { press(0x4); wait_real(200); }
    there = there && feat_open("Population & Environment");
    check(there, "Misc Settings > Population & Environment opens");
    if (there) {
        const bool row = feat_go("Show Whole Map");
        if (row) press(0x4);
        check(row && right_of_selected(g_menu) == "[x]" && feat_wait_saw("SET_MINIMAP_HIDE_FOW", {1}) &&
                  feat_wait_log("vimenu: world: Show Whole Map on"),
              "Show Whole Map: SET_MINIMAP_HIDE_FOW(1), logged");
        if (row) press(0x4);
        check(right_of_selected(g_menu) == "[ ]" && feat_wait_saw("SET_MINIMAP_HIDE_FOW", {0}), "... off: SET_MINIMAP_HIDE_FOW(0)");
    }
    while (title(g_menu) != main_title && g_menu_shown) press(0x8);
}

// More of the more2 batch: strikes where you look, cuff the nearest person, clear the waypoint.
void more2_more_checks(const std::string &main_title) {
    std::printf("---- more2 (gap rows)\n");
    while (title(g_menu) != main_title && g_menu_shown) press(0x8);
    const uint64_t hit_xy = f32(10.0f) | (f32(20.0f) << 32);
    bool there = feat_open("More Features") && feat_open("Weapon Fun");
    check(there, "More Features > Weapon Fun opens");
    if (there) {
        g_probe_test = true;
        bool row = feat_go("Strike Where I Look");
        if (row) press(0x4);
        check(row && feat_wait_saw("ADD_EXPLOSION", {hit_xy, f32(5.0f), 2, f32(1.0f), 1, 0, f32(0.5f)}),
              "Strike Where I Look: ADD_EXPLOSION(where the camera's line hits, type 2, size 1, 1, 0, 0.5)");
        const size_t n0 = g_feat_seen["ADD_EXPLOSION"].size();
        row = feat_go("Orbital Strike");
        if (row) press(0x4);
        for (int i = 0; i < 40 && g_feat_seen["ADD_EXPLOSION"].size() < n0 + 7; ++i) wait_real(100);
        check(row && g_feat_seen["ADD_EXPLOSION"].size() == n0 + 7 && feat_saw("ADD_EXPLOSION", {hit_xy, f32(5.0f), 2, f32(2.0f), 1, 0, f32(0.5f)}),
              "Orbital Strike Where I Look: seven explosions, the middle one size 2");
        // Utility Gun > Explosive Impact (the last mode): a shot makes an explosion where the camera's line hits.
        row = feat_go("Utility Gun");
        if (row) for (int i = 0; i < 11; ++i) press(0x200);
        check(row && right_of_selected(g_menu).find("Explosive Impact") != std::string::npos, "Utility Gun set to Explosive Impact");
        const size_t n1 = g_feat_seen["ADD_EXPLOSION"].size();
        g_shooting = true;
        for (int i = 0; i < 40 && g_feat_seen["ADD_EXPLOSION"].size() == n1; ++i) wait_real(100);
        g_shooting = false;
        wait_real(300);
        check(g_feat_seen["ADD_EXPLOSION"].size() > n1 && g_feat_seen["ADD_EXPLOSION"][n1] == std::vector<uint64_t>{hit_xy, f32(5.0f), 2, f32(1.0f), 1, 0, f32(0.5f)} &&
                  feat_logged("vimenu: features: explosive impact at (10.0, 20.0, 5.0)"),
              "Explosive Impact: shooting makes ADD_EXPLOSION where the shot lands (logged)");
        if (row) for (int i = 0; i < 11; ++i) press(0x100);
        check(right_of_selected(g_menu).find("Off") != std::string::npos, "Utility Gun back to Off");
        g_probe_test = false;
        press(0x8);
    }
    there = feat_open("Nearest Person");
    check(there, "More Features > Nearest Person opens");
    if (there) {
        bool row = feat_go("Cuff");
        if (row) press(0x4);
        check(row && feat_wait_saw("_CUFF_PED", {0xCCCC, 0xDDDD}) && feat_wait_saw("SET_ENABLE_HANDCUFFS", {0xCCCC, 0xDDDD, 1, 0}),
              "Cuff: _CUFF_PED(nearest) and SET_ENABLE_HANDCUFFS(nearest, 1, 0)");
        row = feat_go("Uncuff");
        if (row) press(0x4);
        check(row && feat_wait_saw("SET_ENABLE_HANDCUFFS", {0xCCCC, 0xDDDD, 0, 0}), "Uncuff: SET_ENABLE_HANDCUFFS(nearest, 0, 0)");
    }
    while (title(g_menu) != main_title && g_menu_shown) press(0x8);
    there = feat_open("Teleport Options");
    if (there) {
        const bool row = feat_go("Clear Waypoint");
        if (row) press(0x4);
        check(row && feat_wait_saw("SET_WAYPOINT_OFF", {}), "Teleport Options > Clear Waypoint: SET_WAYPOINT_OFF()");
    } else {
        check(false, "Teleport Options opens for Clear Waypoint");
    }
    bool mismatch = false;
    for (const auto &l : g_logs)
        if (l.find("vimenu: features: not called:") != std::string::npos) mismatch = true;
    check(!mismatch, "more2: every More Features call matched its native's cell count");
    while (title(g_menu) != main_title && g_menu_shown) press(0x8);
}
