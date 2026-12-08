// Offline checks of the "More Features" pages (vi_features.hpp), included by harness.cpp inside its anonymous
// namespace. features_answer() is asked by native_call() before its own answers: it records the calls these checks
// look at and answers the entity-kind reads for the aimed entity (0x5555:0x6666).
// SPDX-License-Identifier: GPL-3.0-or-later

int g_feat_aimed_kind = 1; // what IS_ENTITY_A_PED / IS_ENTITY_A_VEHICLE say of 0x5555:0x6666: 1 a person, 2 a vehicle
std::map<std::string, std::vector<std::vector<uint64_t>>> g_feat_seen;
const std::set<std::string> g_feat_watch = {"SET_ENTITY_HEALTH", "TASK_HANDS_UP", "SET_PED_CONFIG_FLAG", "SET_ATTRIBUTE_BASE_RANK",
                                            "_ADD_VEHICLE_RECIPE", "SET_ENTITY_AS_MISSION_ENTITY", "TASK_KNOCKED_OUT"};

bool features_answer(const std::string &name) {
    if (g_feat_watch.count(name)) g_feat_seen[name].push_back(g_args);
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
