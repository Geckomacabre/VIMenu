// Round trip of the ini stand-in (asi/compat/reshade.hpp) with the values the pages save: lists joined by ';' and ','.
// SPDX-License-Identifier: GPL-3.0-or-later
#include <windows.h>
#include <cstdio>
#include <cstring>
#include "../compat/reshade.hpp"

int main(int, char **argv) {
    char dir[MAX_PATH];
    GetFullPathNameA(".", MAX_PATH, dir, nullptr);
    vx_asi::ini_path() = std::string(dir) + "\\ini_test.ini";
    DeleteFileA(vx_asi::ini_path().c_str());
    int fails = 0;
    auto check = [&](bool ok, const char *what) { std::printf("%s %s\n", ok ? "PASS" : "FAIL", what); fails += !ok; };
    (void)argv;

    const char *loadouts = "Rifles=1B06D571,BFE256D4,A2719263;Pistol only=1B06D571;";
    const char *peds = "Lucia beach=973E6181F0D879DD;Jason=12AB;";
    reshade::set_config_value(nullptr, "VIMenu-Self", "Loadouts", loadouts);
    reshade::set_config_value(nullptr, "VIMenu-Self", "SavedPeds", peds);
    char buf[4096];
    size_t n = sizeof(buf) - 1;
    std::memset(buf, 0, sizeof(buf));
    check(reshade::get_config_value(nullptr, "VIMenu-Self", "Loadouts", buf, &n) && std::strcmp(buf, loadouts) == 0,
          "a list with ';' and ',' comes back whole");
    n = sizeof(buf) - 1;
    check(reshade::get_config_value(nullptr, "VIMenu-Self", "SavedPeds", buf, &n) && std::strcmp(buf, peds) == 0,
          "names with spaces come back whole");
    n = sizeof(buf) - 1;
    check(!reshade::get_config_value(nullptr, "VIMenu-Self", "Missing", buf, &n), "a missing key reads as missing");
    reshade::set_config_value(nullptr, "VIMenu-Self", "Empty", "");
    n = sizeof(buf) - 1;
    check(reshade::get_config_value(nullptr, "VIMenu-Self", "Empty", buf, &n) && buf[0] == '\0', "an empty value reads as empty");
    bool b = false;
    int i = 0;
    float f = 0;
    unsigned u = 0;
    reshade::set_config_value(nullptr, "VXPolice", "Enabled", true);
    reshade::set_config_value(nullptr, "VXPolice", "Rank", 3);
    reshade::set_config_value(nullptr, "VXPolice", "RecklessSpeed", 31.5f);
    reshade::set_config_value(nullptr, "VXPolice", "CopGroup", "0xA49E591C");
    check(reshade::get_config_value(nullptr, "VXPolice", "Enabled", b) && b, "bool");
    check(reshade::get_config_value(nullptr, "VXPolice", "Rank", i) && i == 3, "int");
    check(reshade::get_config_value(nullptr, "VXPolice", "RecklessSpeed", f) && f == 31.5f, "float");
    check(reshade::get_config_value(nullptr, "VXPolice", "CopGroup", u) && u == 0xA49E591Cu, "hex number");
    size_t need = 0;
    check(reshade::get_config_value(nullptr, "VIMenu-Self", "Loadouts", nullptr, &need) && need == std::strlen(loadouts) + 1,
          "the size of a value, with its NUL");
    std::printf("%s: %d failure(s)\n", fails ? "FAILED" : "ALL PASSED", fails);
    DeleteFileA(vx_asi::ini_path().c_str());
    return fails ? 1 : 0;
}
