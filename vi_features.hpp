// VI Menu module: "More Features" - utility guns, weapon fun and kits, the people around you, orders to the nearest
// person, vehicle fun, character extras, attaching props, character flags, attribute ranks and portals.
// Page ids 1300-1399 (vmenu.hpp "VI Menu modules").
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Natives only from natives.hpp (slot counts from the game scripts' own wrappers), called with the argument shapes the
// scripts use at their call sites (named next to each call below). A call whose cell count differs from the table is
// never sent: it is logged ("vimenu: features: not called: ...") and counted, so the offline check can assert none
// happens. Nothing here has run in the game yet, so every row that acts needs Experimental (Misc Settings), and every
// loop stops while Experimental is off. Reuses the other modules' machinery: the world module's nearby scanner and job
// runner, the vehicle module's spawner and look recipes, the player module's look-up of the nearest ped and body switch.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <iterator>
#include <memory>
#include <string>
#include <vector>
#include "vmenu.hpp"
#include "vi_self.hpp"
#include "vi_vehicle.hpp"
#include "vi_world.hpp"

namespace vx::vi::feat {

using namespace vx::trainer;
namespace vm = vx::vmenu;
namespace wd = vx::vi::world;
namespace vh = vx::vi::vehicle;
namespace sf = vx::vi::self;
using vm::item;
using vm::button;
using vm::check;
using vm::sub;
using vm::fslider;
using vm::islider;
using vm::list;
using vm::exp_note;
using E = wd::ent;

// ---------------------------------------------------------------- page ids (1300-1399)

enum page : int {
    P_ROOT = 1300, P_WEAPON_FUN = 1301, P_KITS = 1302, P_PEOPLE = 1303, P_NEAREST = 1304, P_VEH_FUN = 1305,
    P_EXTRAS = 1306, P_ATTACH = 1307, P_FLAGS = 1308, P_ATTR = 1309, P_PORTALS = 1310,
};

// ---------------------------------------------------------------- log, status

inline std::string g_note;
inline void flog(const std::string &s) { if (wd::g_log) wd::g_log(("vimenu: features: " + s).c_str()); }
inline void note(const std::string &s) { g_note = s; flog(s); }
inline item status_row() { return button("Status: " + (g_note.empty() ? std::string("-") : g_note), "The last result.", {}, false); }
inline std::string xdesc(const char *what) { return std::string(what) + exp_note; }

// ---------------------------------------------------------------- calls (cell counts checked against natives.hpp)

inline int g_cell_mismatch = 0;
inline const nat::native *nat_ok(const char *name, size_t argc) {
    const nat::native *n = find(name);
    if (!n) { ++g_cell_mismatch; flog(std::string("not called: no native named ") + name); return nullptr; }
    if (argc != n->argc) {
        ++g_cell_mismatch;
        char b[160];
        sprintf_s(b, "not called: %s takes %u cells, %zu given", name, static_cast<unsigned>(n->argc), argc);
        flog(b);
        return nullptr;
    }
    return n;
}
inline bool fire(const char *name, const std::vector<uint64_t> &a) {
    const nat::native *n = nat_ok(name, a.size());
    if (!n) return false;
    if (g_ch.fire(n, a)) return true;
    if (g_queue.size() < 256) { g_queue.push_back({n, a}); return true; }
    return false;
}
inline bool fire(const char *name, const wd::args &a) { return fire(name, a.v); }

// A call whose answer is wanted: f(ok, rets) once it ran (rets zero when it failed or could not be posted).
using done_fn = std::function<void(bool, const uint64_t *)>;
struct pending { int slot; done_fn f; };
inline std::vector<pending> g_asks;
inline bool ask(const char *name, const std::vector<uint64_t> &a, done_fn f) {
    static const uint64_t zero[4] = {0, 0, 0, 0};
    const nat::native *n = nat_ok(name, a.size());
    const int s = n && g_asks.size() < 24 ? g_ch.post(n, a) : -1;
    if (s < 0) {
        if (f) f(false, zero);
        return false;
    }
    g_asks.push_back({s, std::move(f)});
    return true;
}
inline bool ask(const char *name, const wd::args &a, done_fn f) { return ask(name, a.v, std::move(f)); }
inline void asks_tick() {
    for (size_t i = 0; i < g_asks.size();) {
        const uint32_t st = g_ch.state(g_asks[i].slot);
        if (st != tr::DONE && st != tr::FAILED) { ++i; continue; }
        uint64_t r[4] = {0, 0, 0, 0};
        if (st == tr::DONE)
            for (int k = 0; k < 4; ++k) r[k] = g_ch.rets(g_asks[i].slot)[k];
        g_ch.free(g_asks[i].slot);
        done_fn f = std::move(g_asks[i].f);
        g_asks.erase(g_asks.begin() + static_cast<std::ptrdiff_t>(i));
        if (f) f(st == tr::DONE, r);
    }
}

// ---------------------------------------------------------------- small helpers

constexpr uint64_t minus1 = ~0ull;            // the scripts' (-1)
constexpr uint64_t int_minus1 = 0xFFFFFFFFull; // the scripts' float_bits(0xFFFFFFFF): an int -1 in a float cell
inline E me() { return {g_me.ped[0], g_me.ped[1]}; }
inline E car() { return g_me.in_vehicle ? E{g_me.veh[0], g_me.veh[1]} : E{}; }
inline bool on() { return g_m.experimental && g_me.have; }
inline int irand(int n) { return n <= 1 ? 0 : std::min(n - 1, static_cast<int>(wd::frand(0.0f, static_cast<float>(n)))); }
inline vec add(vec a, vec b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline vec mul(vec a, float k) { return {a.x * k, a.y * k, a.z * k}; }
inline float dist(vec a, vec b) { const float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z; return std::sqrt(dx * dx + dy * dy + dz * dz); }
inline std::string hx(E e) {
    char b[48];
    sprintf_s(b, "%llx:%llx", static_cast<unsigned long long>(e.a), static_cast<unsigned long long>(e.b));
    return b;
}
inline std::string fmt_vec(vec v) {
    char b[64];
    sprintf_s(b, "(%.1f, %.1f, %.1f)", v.x, v.y, v.z);
    return b;
}
inline void put_at(E e, vec at) { const uint64_t h[2] = {e.a, e.b}; sf::put_coords(h, at); }
// SET_ENTITY_HEALTH(entity, health, source (2), 1, 1): as the scripts kill (e.g. SET_ENTITY_HEALTH(v, 0, local_10, local_11, 1, 1)).
inline void kill(E t) { fire("SET_ENTITY_HEALTH", wd::args().e(t).i(0).e(me()).i(1).i(1)); }

// What an entity is: 1 a ped, 2 a vehicle, 0 something else (IS_ENTITY_A_PED, then IS_ENTITY_A_VEHICLE).
inline void kind_of(E t, std::function<void(int)> f) {
    ask("IS_ENTITY_A_PED", wd::args().e(t), [t, f](bool ok, const uint64_t *r) {
        if (ok && (r[0] & 0xFF)) { f(1); return; }
        ask("IS_ENTITY_A_VEHICLE", wd::args().e(t), [f](bool ok2, const uint64_t *r2) { f(ok2 && (r2[0] & 0xFF) ? 2 : 0); });
    });
}

// What the player aims at (GET_ENTITY_PLAYER_IS_FREE_AIMING_AT(player, &out): the scripts' shape); one at a time.
inline uint64_t g_aim_out[2] = {0, 0};
inline bool g_aim_busy = false;
inline bool aim(std::function<void(E)> then) {
    if (g_aim_busy) return false;
    g_aim_out[0] = g_aim_out[1] = 0;
    g_aim_busy = true;
    return ask("GET_ENTITY_PLAYER_IS_FREE_AIMING_AT", {g_me.player, reinterpret_cast<uint64_t>(g_aim_out)}, [then](bool ok, const uint64_t *r) {
        g_aim_busy = false;
        E t{g_aim_out[0], g_aim_out[1]};
        if (!ok || !(r[0] & 0xFF) || t == me()) t = {};
        then(t);
    });
}

// The nearest other person: GET_CLOSEST_PED(position, radius, 0, 1, &ped, 0, 1, 1, 0) around you, then (it can
// answer you) around points 8 m ahead, behind, right and left of you.
struct nearest_finder {
    bool busy = false;
    int attempt = 0;
    uint64_t out[2] = {0, 0};
    std::function<void(E)> then;
    void start(std::function<void(E)> f) {
        if (busy || !g_me.have) { if (f) f({}); return; }
        busy = true;
        attempt = 0;
        then = std::move(f);
        next();
    }
    void next() {
        static const float off[5][2] = {{0, 0}, {0, 8}, {0, -8}, {8, 0}, {-8, 0}};
        const vec f = sf::fwd_of(g_me.heading);
        vec at = g_me.pos;
        at.x += f.x * off[attempt][1] + f.y * off[attempt][0];
        at.y += f.y * off[attempt][1] - f.x * off[attempt][0];
        out[0] = out[1] = 0;
        ask("GET_CLOSEST_PED", wd::args().p(at).f(30.0f).i(0).i(1).i(reinterpret_cast<uint64_t>(out)).i(0).i(1).i(1).i(0),
            [this](bool ok, const uint64_t *r) {
                const E p{out[0], out[1]};
                if (ok && (r[0] & 0xFF) && p.ok() && !(p == me())) { finish(p); return; }
                if (++attempt < 5) { next(); return; }
                finish({});
            });
    }
    void finish(E p) {
        busy = false;
        auto f = std::move(then);
        then = nullptr;
        if (f) f(p);
    }
};
inline nearest_finder g_nearest;

// ---------------------------------------------------------------- weapons: kits, random weapon

struct kit { const char *name; const char *desc; std::vector<uint32_t> weapons; };
// Hashes from weapons.hpp (the scripts' WEAPONSPEC names).
inline const std::vector<kit> &kits() {
    static const std::vector<kit> k = {
        {"SWAT", "Tactical Pistol, Carbine Rifle, Pump Action Shotgun, Flashbang, Flashlight.",
         {0x9FCAD864u, 0x298D4E30u, 0xF238661Cu, 0x82ACE2D4u, 0xEBA4BBDEu}},
        {"Brawler", "Brass Knuckles, Bat, Knife, Crowbar, Pipe Wrench.", {0xE9578D10u, 0x29E48687u, 0x6B992EEEu, 0xD39BACD9u, 0xE107D85Au}},
        {"Heavy", "Combat MG, GPMG, RPG, Grenade Launcher, Grenade.", {0xD1882243u, 0xF2FB85F4u, 0x1FEF3CBDu, 0x7115D13Au, 0xC24E18BFu}},
        {"Stealth", "Polymer Pistol, Switchblade, Hunter Sniper Rifle, Compact SMG, Knife.",
         {0x5875B5DCu, 0xF575FF13u, 0x3DB03763u, 0x9B877501u, 0x6B992EEEu}},
        {"Chaos", "RPG (Homing), Molotov, Bomb, E75W, Auto Shotgun, Micro SMG.",
         {0x5DDF8E20u, 0x517AB3F0u, 0x25EAE03Cu, 0x7F0243FEu, 0x62315124u, 0x241C85A2u}},
        {"Classic", "Service Pistol, Micro SMG, Pump Action Shotgun, Assault Rifle, Heavy Sniper Rifle, Grenade.",
         {0x63701876u, 0x241C85A2u, 0xF238661Cu, 0x5DD5E66Du, 0xF6F083A9u, 0xC24E18BFu}},
    };
    return k;
}
// Weapons worth a random pick (no tools or special items).
inline std::vector<uint32_t> random_pool(bool guns_only) {
    std::vector<uint32_t> v;
    for (const auto &w : weapon_hashes) {
        const std::string c = w.category;
        if (c == "Tools" || c == "Special") continue;
        if (guns_only && (c == "Melee" || c == "Throwables")) continue;
        v.push_back(w.hash);
    }
    return v;
}
inline const char *weapon_name(uint32_t h) {
    for (const auto &w : weapon_hashes)
        if (w.hash == h) return w.name;
    return "?";
}
// The give goes through larp's give wrapper (vimenu.asi routes _GIVE_WEAPON to it), queued like Give All Weapons.
inline void give_to(E ped, uint32_t weapon, bool equip, int ammo = 500) {
    const uint64_t h[2] = {ped.a, ped.b};
    g_queue.push_back({&give_weapon_async, give_weapon_args(h, weapon, ammo, equip)});
}
inline void give_kit(const kit &k) {
    for (size_t i = 0; i < k.weapons.size(); ++i) give_to(me(), k.weapons[i], i == 0);
    note(std::string("giving the ") + k.name + " kit (" + std::to_string(k.weapons.size()) + " weapons)");
}
inline DWORD g_rand_give_at = 0;
inline void give_random(bool quiet = false) {
    const auto pool = random_pool(false);
    if (pool.empty()) return;
    const uint32_t w = pool[static_cast<size_t>(irand(static_cast<int>(pool.size())))];
    give_to(me(), w, true);
    g_rand_give_at = GetTickCount();
    if (!quiet) note(std::string("random weapon: ") + weapon_name(w));
    else flog(std::string("random weapon: ") + weapon_name(w));
}

// ---------------------------------------------------------------- utility guns (what you shoot)

inline const std::vector<std::string> gun_modes = {"Off", "Teleport", "Delete", "Freeze", "Unfreeze", "Revive / Heal", "Hijack",
                                                   "Paint", "Launch Vehicle", "Explode Vehicle", "Body Switch", "Explosive Impact"};
enum gun_mode : int { G_OFF, G_TELEPORT, G_DELETE, G_FREEZE, G_UNFREEZE, G_REVIVE, G_HIJACK, G_PAINT, G_LAUNCH, G_EXPLODE, G_SWITCH, G_BLAST };

struct guns_state {
    int mode = G_OFF;
    bool one_hit = false, tranq = false, trigger = false, rand_shot = false;
    float launch_speed = 30.0f;
    int trigger_damage = 60;
    int boom_type = 2;       // Explosive Impact and the strikes: the explosion type (Explosive Bullets' default)
    float boom_scale = 1.0f;
    poller p_shoot, p_weapon;
    bool was_shooting = false;
    DWORD last_act = 0, trigger_at = 0;
    uint64_t weapon_out[2] = {0, 0};
    uint32_t weapon = 0;  // the player's weapon (GET_CURRENT_PED_WEAPON), for the triggerbot's shots
    std::vector<E> frozen;
    int acts = 0;
};
inline guns_state G;

// Probe buffers (GET_SHAPE_TEST_RESULT writes the hit flag, end point, normal and entity: two cells each, as the
// scripts give it locals 6, 8, 10 and 12).
inline uint64_t g_hit[2], g_end[2], g_normal[2], g_hit_ent[2];
inline vec cam_dir(vec rot) {
    const float p = rot.x * 3.14159265f / 180.0f, y = rot.z * 3.14159265f / 180.0f;
    return {-std::sin(y) * std::cos(p), std::cos(y) * std::cos(p), std::sin(p)};
}
// Where the camera looks hits: GET_GAMEPLAY_CAM_COORD(), GET_GAMEPLAY_CAM_ROT(2), then
// START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(from, to, 1, ignore (you), 7) as 0x... scripts call it with flags 1,
// then GET_SHAPE_TEST_RESULT(handle, &hit, &end, &normal, &entity, 0).
inline void look_hit(std::function<void(bool, vec)> then) {
    ask("GET_GAMEPLAY_CAM_COORD", std::vector<uint64_t>{}, [then](bool ok, const uint64_t *r) {
        if (!ok) { then(false, {}); return; }
        const vec cam = unpack(r);
        ask("GET_GAMEPLAY_CAM_ROT", std::vector<uint64_t>{2}, [then, cam](bool ok2, const uint64_t *r2) {
            if (!ok2) { then(false, {}); return; }
            const vec to = add(cam, mul(cam_dir(unpack(r2)), 400.0f));
            ask("START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE", wd::args().p(cam).p(to).i(1).e(me()).i(7), [then](bool ok3, const uint64_t *r3) {
                if (!ok3) { then(false, {}); return; }
                for (auto *b : {g_hit, g_end, g_normal, g_hit_ent}) b[0] = b[1] = 0;
                ask("GET_SHAPE_TEST_RESULT",
                    {r3[0] & 0xFFFFFFFFull, reinterpret_cast<uint64_t>(g_hit), reinterpret_cast<uint64_t>(g_end),
                     reinterpret_cast<uint64_t>(g_normal), reinterpret_cast<uint64_t>(g_hit_ent), 0},
                    [then](bool ok4, const uint64_t *) { then(ok4 && (g_hit[0] & 0xFF) != 0, unpack(g_end)); });
            });
        });
    });
}

inline void teleport_to(vec at, const char *what) {
    teleport({at.x, at.y, at.z + 1.0f});
    note(std::string("teleport gun: ") + what + " " + fmt_vec(at));
}
inline void hijack(E v) {
    ask("GET_PED_IN_VEHICLE_SEAT", wd::args().e(v).i(minus1), [v](bool ok, const uint64_t *r) {
        const E driver{ok ? r[0] : 0, ok ? r[1] : 0};
        if (driver.ok() && !(driver == me())) {
            // The driver and you swap places: they stand where you were, you take the wheel.
            put_at(driver, add(g_me.pos, {1.5f, 0.0f, 0.0f}));
        }
        fire("SET_PED_INTO_VEHICLE", wd::args().e(me()).e(v).i(minus1));
        note("hijack gun: into " + hx(v) + (driver.ok() ? " (driver put out)" : ""));
    });
}
inline void paint(E v) {
    const auto prim = vh::recipes_in("Primary Paint"), sec = vh::recipes_in("Secondary Paint");
    if (prim.empty()) { note("paint gun: no paint list in this build (vi_vehicle_data.hpp missing)"); return; }
    const vh::ent car_v{v.a, v.b};
    vh::queue_look(car_v, vh::recipe_hashes()[static_cast<size_t>(prim[static_cast<size_t>(irand(static_cast<int>(prim.size())))])], true);
    if (!sec.empty())
        vh::queue_look(car_v, vh::recipe_hashes()[static_cast<size_t>(sec[static_cast<size_t>(irand(static_cast<int>(sec.size())))])], true);
    note("paint gun: new paint on " + hx(v));
}
inline void launch(E v, float speed) {
    const vec f = sf::fwd_of(g_me.heading);
    fire("SET_ENTITY_VELOCITY", wd::args().e(v).p({f.x * speed, f.y * speed, speed * 0.8f}));
    note("launched " + hx(v));
}
// EXPLODE_VEHICLE(vehicle, 1, 0, culprit (2)): the scripts' shape (EXPLODE_VEHICLE(v4, v5, 1, 0, local_45, local_46)).
inline void explode(E v) {
    fire("EXPLODE_VEHICLE", wd::args().e(v).i(1).i(0).e(me()));
    note("exploded " + hx(v));
}
inline void revive(E p) {
    ask("IS_ENTITY_DEAD", wd::args().e(p), [p](bool ok, const uint64_t *r) {
        if (ok && (r[0] & 0xFF)) {
            fire("RESURRECT_PED", wd::args().e(p));
            note("revived " + hx(p));
            return;
        }
        ask("GET_ENTITY_MAX_HEALTH", wd::args().e(p).i(0), [p](bool ok2, const uint64_t *r2) {
            const int64_t mx = ok2 ? static_cast<int32_t>(r2[0]) : 0;
            fire("SET_ENTITY_HEALTH", wd::args().e(p).i(static_cast<uint64_t>(mx > 0 ? mx : 200)).i(0).i(0).i(0).i(0));
            note("healed " + hx(p));
        });
    });
}
inline void body_switch(E p) {
    if (!sf::has(sf::g_home)) { sf::g_home[0] = g_me.ped[0]; sf::g_home[1] = g_me.ped[1]; }
    const uint64_t h[2] = {p.a, p.b};
    g_ch.fire(&sf::change_player_ped, sf::switch_to(h));
    note("body switch gun: into " + hx(p) + " (Return To My Character in Superpowers goes back)");
}
inline void freeze(E t, bool on_) {
    fire("FREEZE_ENTITY_POSITION", wd::args().e(t).i(on_ ? 1 : 0));
    auto it = std::find(G.frozen.begin(), G.frozen.end(), t);
    if (on_ && it == G.frozen.end()) G.frozen.push_back(t);
    if (!on_ && it != G.frozen.end()) G.frozen.erase(it);
    note(std::string(on_ ? "froze " : "unfroze ") + hx(t));
}
inline void unfreeze_all() {
    for (const auto &t : G.frozen) fire("FREEZE_ENTITY_POSITION", wd::args().e(t).i(0));
    note("unfroze " + std::to_string(G.frozen.size()));
    G.frozen.clear();
}

// ADD_EXPLOSION(position, type, scale, 1, 0, shake): the scripts' shape (e.g. (at, 39, 2.0, 1, 0, 1.0)).
inline void blast(vec at, int type, float scale) {
    fire("ADD_EXPLOSION", wd::args().p(at).i(static_cast<uint64_t>(type)).f(scale).i(1).i(0).f(0.5f));
}
// Strike where the camera's line hits: one explosion, or an orbital strike (the middle and six around it, 6 m out).
inline void strike(bool orbital) {
    look_hit([orbital](bool hit, vec at) {
        if (!hit) { note("strike: the camera's line hits nothing within 400 m"); return; }
        blast(at, G.boom_type, orbital ? G.boom_scale * 2.0f : G.boom_scale);
        if (orbital)
            for (int k = 0; k < 6; ++k) {
                const float a = static_cast<float>(k) * 3.14159265f / 3.0f;
                blast({at.x + 6.0f * std::cos(a), at.y + 6.0f * std::sin(a), at.z}, G.boom_type, G.boom_scale * 1.5f);
            }
        note(std::string(orbital ? "orbital strike" : "strike") + " at " + fmt_vec(at));
    });
}

// One shot: the target, then what each switched-on gun does with it.
inline void on_shot(bool first) {
    if (G.rand_shot && first && GetTickCount() - g_rand_give_at > 800) give_random(true);
    if (G.mode == G_BLAST) {
        // Explosive Impact: where the shot lands (the camera's line), any surface, not only what you aim at.
        look_hit([](bool hit, vec at) {
            if (!hit) return;
            blast(at, G.boom_type, G.boom_scale);
            ++G.acts;
            flog("explosive impact at " + fmt_vec(at));
        });
        if (!G.one_hit && !G.tranq) return;
    }
    if (!G.mode && !G.one_hit && !G.tranq) return;
    const int mode = G.mode;
    aim([mode](E t) {
        if (!t.ok()) {
            if (mode == G_TELEPORT) {
                look_hit([](bool hit, vec at) {
                    if (hit) teleport_to(at, "to where you shot");
                    else note("teleport gun: the shot hit nothing within 400 m");
                });
            } else {
                note("a shot, but not aimed at anything");
            }
            return;
        }
        ++G.acts;
        if (mode == G_TELEPORT) {
            ask("GET_ENTITY_COORDS", wd::args().e(t).i(0), [](bool ok, const uint64_t *r) { if (ok) teleport_to(unpack(r), "to the target at"); });
        } else if (mode == G_DELETE) {
            if (!(t == car())) { wd::delete_entity(t); note("deleted " + hx(t)); }
        } else if (mode == G_FREEZE || mode == G_UNFREEZE) {
            freeze(t, mode == G_FREEZE);
        }
        kind_of(t, [t, mode](int k) {
            if (k == 1 && G.one_hit) { kill(t); flog("one-hit kill: " + hx(t)); }
            if (k == 1 && G.tranq) {
                // TASK_KNOCKED_OUT(ped, 0, 0): the scripts' shape (also (ped, 0, 1)).
                fire("TASK_KNOCKED_OUT", wd::args().e(t).i(0).i(0));
                flog("knocked out: " + hx(t));
            }
            switch (mode) {
            case G_REVIVE: if (k == 1) revive(t); else note("revive gun: not a person"); break;
            case G_SWITCH: if (k == 1) body_switch(t); else note("body switch gun: not a person"); break;
            case G_HIJACK:
                if (k == 2) hijack(t);
                else if (k == 1)
                    ask("GET_VEHICLE_PED_IS_USING", wd::args().e(t).i(0), [](bool ok, const uint64_t *r) {
                        const E v{ok ? r[0] : 0, ok ? r[1] : 0};
                        if (v.ok()) hijack(v); else note("hijack gun: that person is not in a vehicle");
                    });
                else note("hijack gun: not a vehicle");
                break;
            case G_PAINT: if (k == 2) paint(t); else note("paint gun: not a vehicle"); break;
            case G_LAUNCH: if (k == 2) launch(t, G.launch_speed); else note("launch gun: not a vehicle"); break;
            case G_EXPLODE: if (k == 2) explode(t); else note("explode gun: not a vehicle"); break;
            default: break;
            }
        });
    });
}

// Launch / explode what you aim at, without shooting.
inline void aimed_vehicle(std::function<void(E)> f, const char *what) {
    std::string w = what;
    if (!aim([f, w](E t) {
            if (!t.ok()) { note(w + ": not aiming at anything"); return; }
            kind_of(t, [t, f, w](int k) {
                if (k == 2) { f(t); return; }
                if (k != 1) { note(w + ": not a vehicle"); return; }
                ask("GET_VEHICLE_PED_IS_USING", wd::args().e(t).i(0), [f, w](bool ok, const uint64_t *r) {
                    const E v{ok ? r[0] : 0, ok ? r[1] : 0};
                    if (v.ok()) f(v); else note(w + ": not a vehicle");
                });
            });
        }))
        note(w + ": still reading the last aim");
}

// Triggerbot: while you aim at a living person, a bullet of your weapon goes from in front of you to them
// (SHOOT_SINGLE_BULLET_BETWEEN_COORDS(from, to, damage, 1, weapon, owner (2), 1, -1.0, 1): the scripts' shape).
inline void shoot_bullet(vec from, vec to, int damage, uint32_t weapon) {
    fire("SHOOT_SINGLE_BULLET_BETWEEN_COORDS",
         wd::args().p(from).p(to).i(static_cast<uint64_t>(damage)).i(1).i(weapon).e(me()).i(1).f(-1.0f).i(1));
}
inline void trigger_tick(DWORD now) {
    if (!G.trigger || g_me.in_vehicle || now - G.trigger_at < 250) return;
    G.trigger_at = now;
    aim([](E t) {
        if (!t.ok()) return;
        ask("IS_ENTITY_A_PED", wd::args().e(t), [t](bool ok, const uint64_t *r) {
            if (!ok || !(r[0] & 0xFF)) return;
            ask("IS_PED_DEAD_OR_DYING", wd::args().e(t).i(1), [t](bool ok2, const uint64_t *r2) {
                if (!ok2 || (r2[0] & 0xFF)) return;
                ask("GET_ENTITY_COORDS", wd::args().e(t).i(0), [t](bool ok3, const uint64_t *r3) {
                    if (!ok3) return;
                    const vec at = add(unpack(r3), {0, 0, 0.3f});
                    vec from = add(g_me.pos, {0, 0, 0.5f});
                    const float d = std::max(dist(from, at), 0.1f);
                    from = add(from, mul({(at.x - from.x) / d, (at.y - from.y) / d, (at.z - from.z) / d}, 1.0f));
                    const uint32_t w = G.weapon ? G.weapon : 0x63701876u; // else the Service Pistol
                    shoot_bullet(from, at, G.trigger_damage, w);
                    ++G.acts;
                    flog("triggerbot: shot " + hx(t) + " at " + fmt_vec(at));
                });
            });
        });
    });
}

inline bool guns_on() { return G.mode || G.one_hit || G.tranq || G.rand_shot; }
inline void guns_tick() {
    if (!on()) { G.was_shooting = false; return; }
    const DWORD now = GetTickCount();
    // GET_CURRENT_PED_WEAPON(ped, &weapon, 0, 0): the scripts' shape.
    if (G.p_weapon.step(find("GET_CURRENT_PED_WEAPON"), {g_me.ped[0], g_me.ped[1], reinterpret_cast<uint64_t>(G.weapon_out), 0, 0}, 1000, G.trigger))
        G.weapon = static_cast<uint32_t>(G.weapon_out[0]);
    if (G.p_shoot.step(find("IS_PED_SHOOTING"), {g_me.ped[0], g_me.ped[1]}, 0, guns_on())) {
        const bool sh = (G.p_shoot.r[0] & 0xFF) != 0;
        if (sh && (!G.was_shooting || now - G.last_act >= 300)) {
            G.last_act = now;
            on_shot(!G.was_shooting);
        }
        G.was_shooting = sh;
    }
    trigger_tick(now);
}

// ---------------------------------------------------------------- the people around you (world module's scanner)

struct people_state {
    bool zombies = false, mayhem = false;
    int weapon_pick = 0;   // 0 random gun, else index into weapon_hashes + 1
    int health = 500;
    std::vector<E> zombie_peds, frozen;
    DWORD zombie_next = 0, mayhem_next = 0;
    bool wanted_was = false;
};
inline people_state PS;

inline uint32_t arm_weapon() {
    if (PS.weapon_pick > 0 && PS.weapon_pick <= static_cast<int>(std::size(weapon_hashes))) return weapon_hashes[PS.weapon_pick - 1].hash;
    const auto pool = random_pool(true);
    return pool.empty() ? 0x63701876u : pool[static_cast<size_t>(irand(static_cast<int>(pool.size())))];
}
inline void each_person(std::function<void(E)> f, std::string what) {
    note("looking around...");
    wd::g_scan.start([f, what] {
        for (const auto &p : wd::g_scan.peds) f(p);
        note(what + " (" + std::to_string(wd::g_scan.peds.size()) + ")");
    });
}
// Only the police around you: GET_PED_RELATIONSHIP_GROUP_HASH(ped) is the police group (0xA49E591C, as police.hpp).
inline void each_cop(std::function<void(E)> f, std::string what) {
    note("looking for police...");
    wd::g_scan.start([f, what] {
        auto n = std::make_shared<int>(0);
        for (const auto &p : wd::g_scan.peds)
            ask("GET_PED_RELATIONSHIP_GROUP_HASH", wd::args().e(p), [p, f, n, what](bool ok, const uint64_t *r) {
                if (!ok || static_cast<uint32_t>(r[0]) != 0xA49E591Cu) return;
                f(p);
                note(what + " (" + std::to_string(++*n) + ")");
            });
        if (wd::g_scan.peds.empty()) note(what + " (nobody around)");
    });
}
inline void arm(E p) { give_to(p, arm_weapon(), true, 250); }
inline void disarm(E p) { fire("_REMOVE_ALL_PED_AMMO", wd::args().e(p)); }
inline void set_toughness(E p) {
    fire("SET_PED_MAX_HEALTH", wd::args().e(p).i(static_cast<uint64_t>(PS.health)));
    fire("SET_ENTITY_HEALTH", wd::args().e(p).i(static_cast<uint64_t>(PS.health)).i(0).i(0).i(0).i(0));
}
// TASK_COMBAT_PED(ped, target, 0, 0, -1, 0): the scripts' shape (TASK_COMBAT_PED(a, b, 0f, 0f, float_bits(-1), 0f)).
inline void attack_me(E p) {
    fire("SET_BLOCKING_OF_NON_TEMPORARY_EVENTS", wd::args().e(p).i(1));
    fire("TASK_COMBAT_PED", wd::args().e(p).e(me()).i(0).i(0).i(int_minus1).i(0));
    fire("SET_PED_KEEP_TASK", wd::args().e(p).i(1));
}
// Zombie: no ammo (fists only), will not flee, goes for you.
inline void zombify(E p) {
    if (std::find(PS.zombie_peds.begin(), PS.zombie_peds.end(), p) != PS.zombie_peds.end()) return;
    PS.zombie_peds.push_back(p);
    disarm(p);
    attack_me(p);
}
inline void zombies_off() {
    for (const auto &p : PS.zombie_peds) {
        fire("SET_BLOCKING_OF_NON_TEMPORARY_EVENTS", wd::args().e(p).i(0));
        fire("CLEAR_PED_TASKS", wd::args().e(p).i(1).i(0));
    }
    note("zombie apocalypse off: " + std::to_string(PS.zombie_peds.size()) + " people calmed");
    PS.zombie_peds.clear();
    if (!PS.wanted_was) sf::o.never_wanted = false;
}
inline void zombies_toggle() {
    if (PS.zombies) {
        PS.wanted_was = sf::o.never_wanted;
        sf::o.never_wanted = true; // the police stay out of it
        PS.zombie_next = 0;
        note("zombie apocalypse on");
    } else {
        zombies_off();
    }
}
// Mayhem traffic: the drivers around you drive aggressively (SET_DRIVER_AGGRESSIVENESS(driver, 1.0)) and fast
// (TASK_VEHICLE_DRIVE_WANDER(driver, vehicle, 40.0, 0x104087, 0): police.hpp's shape of the scripts' call).
inline void mayhem_once() {
    wd::g_scan.start([] {
        for (const auto &v : wd::g_scan.veh)
            ask("GET_PED_IN_VEHICLE_SEAT", wd::args().e(v).i(minus1), [v](bool ok, const uint64_t *r) {
                const E d{ok ? r[0] : 0, ok ? r[1] : 0};
                if (!d.ok() || d == me()) return;
                fire("SET_DRIVER_AGGRESSIVENESS", wd::args().e(d).f(1.0f));
                fire("TASK_VEHICLE_DRIVE_WANDER", wd::args().e(d).e(v).f(40.0f).i(0x104087).i(0));
            });
        flog("mayhem traffic: " + std::to_string(wd::g_scan.veh.size()) + " vehicles around");
    });
}
inline void people_tick() {
    if (!on()) return;
    const DWORD now = GetTickCount();
    if (PS.zombies && now >= PS.zombie_next && !wd::g_scan.busy) {
        PS.zombie_next = now + 4000;
        wd::g_scan.start([] {
            int n = 0;
            for (const auto &p : wd::g_scan.peds)
                if (PS.zombies && std::find(PS.zombie_peds.begin(), PS.zombie_peds.end(), p) == PS.zombie_peds.end() && n < 24) { zombify(p); ++n; }
            if (n) flog("zombie apocalypse: " + std::to_string(n) + " more (" + std::to_string(PS.zombie_peds.size()) + " in all)");
        });
    }
    if (PS.mayhem && now >= PS.mayhem_next && !wd::g_scan.busy) {
        PS.mayhem_next = now + 6000;
        mayhem_once();
    }
}

// ---------------------------------------------------------------- orders to one person (nearest or aimed)

inline int g_target_mode = 0; // 0 nearest, 1 the one you aim at, 2 the last one ordered
inline E g_last_target;
inline void with_target(std::function<void(E)> f, const std::string &what) {
    auto go = [f, what](E t) {
        if (!t.ok()) { note(what + ": nobody found"); return; }
        g_last_target = t;
        f(t);
        note(what + ": " + hx(t));
    };
    if (g_target_mode == 2) { go(g_last_target); return; }
    if (g_target_mode == 1) { if (!aim(go)) note(what + ": still reading the last aim"); return; }
    if (g_nearest.busy) { note(what + ": still looking for the nearest person"); return; }
    g_nearest.start(go);
}
inline void order_follow(E t) {
    fire("SET_BLOCKING_OF_NON_TEMPORARY_EVENTS", wd::args().e(t).i(1));
    // TASK_FOLLOW_TO_OFFSET_OF_ENTITY(ped, target, offset, 3.0, -1, 2.0, 0.0, 1, 0, 0, 0): the scripts' shape.
    fire("TASK_FOLLOW_TO_OFFSET_OF_ENTITY",
         wd::args().e(t).e(me()).p({0.0f, -2.0f, 0.0f}).f(3.0f).i(int_minus1).f(2.0f).f(0.0f).i(1).i(0).i(0).i(0));
    fire("SET_PED_KEEP_TASK", wd::args().e(t).i(1));
}
inline void order_chase(E t) {
    ask("GET_VEHICLE_PED_IS_USING", wd::args().e(t).i(0), [t](bool ok, const uint64_t *r) {
        const E v{ok ? r[0] : 0, ok ? r[1] : 0};
        if (!v.ok()) { order_follow(t); note("chase: not in a vehicle, follows you on foot"); return; }
        // TASK_VEHICLE_CHASE(driver, target, 0x11000): the scripts' shape.
        fire("TASK_VEHICLE_CHASE", wd::args().e(t).e(me()).i(0x11000));
        fire("SET_PED_KEEP_TASK", wd::args().e(t).i(1));
    });
}
inline void order_wander(E t) {
    ask("GET_VEHICLE_PED_IS_USING", wd::args().e(t).i(0), [t](bool ok, const uint64_t *r) {
        const E v{ok ? r[0] : 0, ok ? r[1] : 0};
        if (v.ok()) fire("TASK_VEHICLE_DRIVE_WANDER", wd::args().e(t).e(v).f(20.0f).i(0x104087).i(0));
        // TASK_WANDER_STANDARD(ped, 0x471C4000, 0): the scripts' shape.
        else fire("TASK_WANDER_STANDARD", wd::args().e(t).i(0x471C4000).i(0));
    });
}
// TASK_USE_NEAREST_SCENARIO_CHAIN_TO_COORD(ped, position, radius, 0.0, 0.0, 1, 0): the scripts' shape (radius 50 there).
inline void use_scenario(E t, vec at) {
    fire("TASK_USE_NEAREST_SCENARIO_CHAIN_TO_COORD", wd::args().e(t).p(at).f(20.0f).f(0.0f).f(0.0f).i(1).i(0));
}
inline void order_scenario(E t) {
    ask("GET_ENTITY_COORDS", wd::args().e(t).i(0), [t](bool ok, const uint64_t *r) { if (ok) use_scenario(t, unpack(r)); });
}
inline void order_hands_up(E t) {
    fire("SET_BLOCKING_OF_NON_TEMPORARY_EVENTS", wd::args().e(t).i(1));
    fire("TASK_HANDS_UP", wd::args().e(t).i(minus1).e(me()).i(minus1).i(0));
}
inline void order_cower(E t) { fire("TASK_COWER", wd::args().e(t).i(10000).e(me()).i(0)); }
inline void order_flee(E t) { fire("TASK_FLEE_PED", wd::args().e(t).e(me()).i(5).i(0)); }
inline void order_clear(E t) {
    fire("SET_BLOCKING_OF_NON_TEMPORARY_EVENTS", wd::args().e(t).i(0));
    fire("CLEAR_PED_TASKS", wd::args().e(t).i(1).i(0));
}

// ---------------------------------------------------------------- vehicle fun

struct vehfun_state {
    bool spawn_god = false, spawn_paint = false;
    vh::ent seen_spawn;
    uint64_t last_model = 0;
    std::string last_label;
    bool water = false, downforce = false, guns = false, horn_boost = false;
    float force = 2.0f, boost = 10.0f;
    int gun_kind = 0, gun_key = 3, boost_key = 2;
    int alpha = 255;
    DWORD water_at = 0, force_at = 0, gun_at = 0, boost_at = 0;
    bool water_busy = false, gun_busy = false;
    int shots = 0, lifts = 0;
};
inline vehfun_state VF;
inline const std::vector<std::string> key_names = {"E", "X", "Caps Lock", "Numpad +", "Numpad -"};
inline constexpr int key_vks[] = {'E', 'X', VK_CAPITAL, VK_ADD, VK_SUBTRACT};
inline const std::vector<std::string> veh_gun_names = {"Machine Gun", "Rockets", "Sniper"};
inline constexpr uint32_t veh_gun_hashes[] = {0xD1882243u, 0x1FEF3CBDu, 0xF6F083A9u}; // Combat MG, RPG, Heavy Sniper Rifle
inline bool key_held(int k) { return k >= 0 && k < static_cast<int>(std::size(key_vks)) && vh::play_keys() && vh::key_down(key_vks[k]); }

inline void randomize_vehicle(E v) {
    if (!v.ok()) { note("get into a vehicle first"); return; }
    const vh::ent cv{v.a, v.b};
    int n = 0;
    for (const char *g : {"Primary Paint", "Secondary Paint", "Window Tint", "Neon"}) {
        const auto in = vh::recipes_in(g);
        if (in.empty()) continue;
        vh::queue_look(cv, vh::recipe_hashes()[static_cast<size_t>(in[static_cast<size_t>(irand(static_cast<int>(in.size())))])], true);
        ++n;
    }
    note(n ? "randomized: " + std::to_string(n) + " looks queued" : "no look list in this build (vi_vehicle_data.hpp missing)");
}
inline void spawn_watch() {
    const vh::ent v = vh::g_spawn.last;
    if (!v.ok() || v == VF.seen_spawn) return;
    VF.seen_spawn = v;
    VF.last_model = vh::g_spawn.model;
    VF.last_label = vh::g_spawn.label;
    if (!on()) return;
    const E e{v.a, v.b};
    if (VF.spawn_god) {
        fire("SET_ENTITY_INVINCIBLE", wd::args().e(e).i(1));
        fire("SET_VEHICLE_CAN_BE_VISIBLY_DAMAGED", wd::args().e(e).i(0));
        fire("SET_VEHICLE_TYRES_CAN_BURST", wd::args().e(e).i(0));
        flog("spawned " + VF.last_label + " made invincible");
    }
    if (VF.spawn_paint) randomize_vehicle(e);
}
inline void vehfun_tick() {
    spawn_watch();
    const E c = car();
    if (!on() || !c.ok()) return;
    const DWORD now = GetTickCount();
    // Drive on water: under the water line, lifted back on it (GET_WATER_HEIGHT(position, &height): the scripts' shape).
    if (VF.water && !VF.water_busy && now - VF.water_at >= 100) {
        VF.water_at = now;
        VF.water_busy = true;
        ask("GET_ENTITY_COORDS", wd::args().e(c).i(0), [c](bool ok, const uint64_t *r) {
            if (!ok) { VF.water_busy = false; return; }
            const vec at = unpack(r);
            static uint64_t h[2];
            h[0] = h[1] = 0;
            ask("GET_WATER_HEIGHT", wd::args().p(at).i(reinterpret_cast<uint64_t>(h)), [c, at](bool ok2, const uint64_t *r2) {
                const float wz = as_f32(h[0]);
                if (!ok2 || !(r2[0] & 0xFF) || at.z > wz + 0.6f) { VF.water_busy = false; return; }
                ask("GET_ENTITY_VELOCITY", wd::args().e(c).i(minus1), [c, at, wz](bool ok3, const uint64_t *r3) {
                    VF.water_busy = false;
                    if (!ok3) return;
                    const vec v = unpack(r3);
                    fire("SET_ENTITY_VELOCITY", wd::args().e(c).p({v.x, v.y, std::max(v.z, (wz + 0.7f - at.z) * 5.0f)}));
                    if (++VF.lifts % 50 == 1) flog("drive on water: lifted at " + fmt_vec(at) + ", water at " + std::to_string(wz));
                });
            });
        });
    }
    // Downforce (drive on walls): a push into the road along the vehicle's own down, as APPLY_FORCE_TO_ENTITY is
    // called by the scripts (entity, 1, force, offset, 0, 1, 1, 1, 0, 1): direction relative to the vehicle.
    if (VF.downforce && now - VF.force_at >= 100) {
        VF.force_at = now;
        fire("APPLY_FORCE_TO_ENTITY", wd::args().e(c).i(1).p({0, 0, -VF.force}).p({0, 0, 0}).i(0).i(1).i(1).i(1).i(0).i(1));
    }
    // Vehicle weapons: while the key is held, two bullets of the chosen weapon from the front corners, 150 m ahead.
    if (VF.guns && !VF.gun_busy && now - VF.gun_at >= 200 && key_held(VF.gun_key)) {
        VF.gun_at = now;
        VF.gun_busy = true;
        ask("GET_ENTITY_COORDS", wd::args().e(c).i(0), [c](bool ok, const uint64_t *r) {
            if (!ok) { VF.gun_busy = false; return; }
            const vec at = unpack(r);
            ask("GET_ENTITY_FORWARD_VECTOR", wd::args().e(c), [at](bool ok2, const uint64_t *r2) {
                VF.gun_busy = false;
                if (!ok2) return;
                const vec f = unpack(r2), side = {f.y, -f.x, 0.0f};
                const uint32_t w = veh_gun_hashes[std::clamp(VF.gun_kind, 0, 2)];
                for (float s : {-0.9f, 0.9f}) {
                    const vec from = add(add(at, mul(f, 3.0f)), {side.x * s, side.y * s, 0.4f});
                    shoot_bullet(from, add(from, mul(f, 150.0f)), 80, w);
                }
                if (++VF.shots % 20 == 1) flog("vehicle weapons: " + veh_gun_names[static_cast<size_t>(std::clamp(VF.gun_kind, 0, 2))] + " fired");
            });
        });
    }
    // Horn boost: while the key is held, the forward speed goes up (SET_VEHICLE_FORWARD_SPEED(vehicle, speed, 0)).
    if (VF.horn_boost && now - VF.boost_at >= 250 && key_held(VF.boost_key)) {
        VF.boost_at = now;
        fire("SET_VEHICLE_FORWARD_SPEED", wd::args().e(c).f(std::min(g_me.speed + VF.boost, 90.0f)).i(0));
    }
}

// ---------------------------------------------------------------- character extras

struct extras_state {
    bool action = false, action_was = false;
    DWORD action_at = 0;
    int alpha = 255, pain = 1;
    bool wander_drive = false;
};
inline extras_state X;
inline void extras_tick() {
    if (!on()) return;
    const DWORD now = GetTickCount();
    // Combat movement: SET_PED_USING_ACTION_MODE(ped, on, -1): the scripts' shape (they switch it off with 0, -1).
    if (X.action && now - X.action_at >= 1000) {
        X.action_at = now;
        fire("SET_PED_USING_ACTION_MODE", wd::args().e(me()).i(1).i(minus1));
    }
    if (!X.action && X.action_was) fire("SET_PED_USING_ACTION_MODE", wd::args().e(me()).i(0).i(minus1));
    X.action_was = X.action;
}

// ---------------------------------------------------------------- portals

struct portal_state { bool on = false, have_a = false, have_b = false; vec a, b; DWORD cool = 0; int trips = 0; };
inline portal_state PT;
inline void portals_tick() {
    if (!PT.on || !PT.have_a || !PT.have_b || !on()) return;
    const DWORD now = GetTickCount();
    if (now < PT.cool) return;
    const float da = dist(g_me.pos, PT.a), db = dist(g_me.pos, PT.b);
    if (da > 1.8f && db > 1.8f) return;
    const vec to = da <= 1.8f ? PT.b : PT.a;
    const vec f = sf::fwd_of(g_me.heading);
    teleport({to.x + f.x * 3.0f, to.y + f.y * 3.0f, to.z});
    PT.cool = now + 2500;
    ++PT.trips;
    flog(std::string("portal: through ") + (da <= 1.8f ? "A to B " : "B to A ") + fmt_vec(to));
}

// ---------------------------------------------------------------- attach props (world module's spawned props)

struct bone_pick { const char *label; uint32_t tag; };
// Bone tags the scripts pass to GET_PED_BONE_INDEX, most used first; which body part each is has not been checked.
inline constexpr bone_pick bones[] = {{"No Bone (Body)", 0}, {"Tag 5226", 0x5226}, {"Tag 590E", 0x590E}, {"Tag DB88", 0xDB88},
                                      {"Tag 37CB", 0x37CB}, {"Tag D3AB", 0xD3AB}, {"Tag 872E", 0x872E}};
struct attach_state {
    int prop = 0, target = 0, bone = 0;
    float ox = 0, oy = 0, oz = 0, rx = 0, ry = 0, rz = 0;
    std::vector<E> attached;
};
inline attach_state AT;
// ATTACH_ENTITY_TO_ENTITY(entity, to, bone index, offset, rotation, 0, 0, 0, 0, 2): the scripts' shape.
inline void attach_now(E prop, E to, uint64_t bone_index) {
    fire("ATTACH_ENTITY_TO_ENTITY",
         wd::args().e(prop).e(to).i(bone_index).p({AT.ox, AT.oy, AT.oz}).p({AT.rx, AT.ry, AT.rz}).i(0).i(0).i(0).i(0).i(2));
    if (std::find(AT.attached.begin(), AT.attached.end(), prop) == AT.attached.end()) AT.attached.push_back(prop);
    note("attached " + hx(prop) + " to " + (AT.target ? "your vehicle" : "you"));
}
inline void attach_selected() {
    const auto &props = wd::g_props.props;
    if (props.empty()) { note("spawn a prop first (Prop Spawner)"); return; }
    const E prop = props[static_cast<size_t>(std::clamp(AT.prop, 0, static_cast<int>(props.size()) - 1))].h;
    const E to = AT.target ? car() : me();
    if (!to.ok()) { note("get into a vehicle first"); return; }
    const uint32_t tag = bones[std::clamp(AT.bone, 0, static_cast<int>(std::size(bones)) - 1)].tag;
    if (AT.target || !tag) { attach_now(prop, to, 0); return; }
    // GET_PED_BONE_INDEX(ped, tag): the scripts' shape.
    ask("GET_PED_BONE_INDEX", wd::args().e(to).i(tag), [prop, to](bool ok, const uint64_t *r) {
        attach_now(prop, to, ok ? (r[0] & 0xFFFFFFFFull) : 0);
    });
}
// DETACH_ENTITY(entity, 1, 0): the scripts' shape.
inline void detach(E e) { fire("DETACH_ENTITY", wd::args().e(e).i(1).i(0)); }
inline void detach_all() {
    for (const auto &e : AT.attached) detach(e);
    note("detached " + std::to_string(AT.attached.size()));
    AT.attached.clear();
}

// ---------------------------------------------------------------- character flags (SET_PED_CONFIG_FLAG on you)

struct flag_row {
    const char *label;
    const char *desc;
    std::vector<std::pair<int, int>> sets; // (flag id, value while on)
    bool on = false, undo = false, logged = false;
};
inline std::vector<flag_row> &flag_rows() {
    static std::vector<flag_row> f = {
        {"No Melee Knockout", "Flag 242 on: a punch should not knock you out.", {{242, 1}}},
        {"Keep Hat On", "Flag 310 off: you should not lose your hat or glasses when hit.", {{310, 0}}},
        {"Not Shot In Vehicles", "Flag 216 off: bullets should not reach you inside a vehicle.", {{216, 0}}},
        {"No Witnesses", "Flag 113 on: people should not report your crimes.", {{113, 1}}},
        {"Weapons Allowed Everywhere", "Flags 19, 25 and 197 off, 108 and 214 on: weapons out in places that holster them.",
         {{19, 0}, {25, 0}, {197, 0}, {108, 1}, {214, 1}}},
        {"No Auto-Holster", "Flag 108 on: your weapon stays out.", {{108, 1}}},
        {"No Weapon Wear", "Flag 294 on: weapons should not wear or get dirty.", {{294, 1}}},
        {"Stealth Walk", "Flag 123 on: you should move in stealth.", {{123, 1}}},
        {"Zero-G Ragdoll", "Flag 477 on: when you ragdoll you should float.", {{477, 1}}},
    };
    return f;
}
inline size_t g_flag_at = 0;
inline DWORD g_flag_next = 0;
inline int g_lab_flag = 0;
// One row a tick at most, every 250 ms in turn (the channel is shared): each switched-on row is set again (the game
// may clear flags), a row just switched off is set back once. After the first set GET_PED_CONFIG_FLAG(ped, id) is read
// back and logged: the evidence for the in-game check.
inline void flags_tick() {
    if (!on()) return;
    const DWORD now = GetTickCount();
    if (now < g_flag_next) return;
    g_flag_next = now + 250;
    auto &rows = flag_rows();
    for (size_t k = 0; k < rows.size(); ++k) {
        flag_row &r = rows[(g_flag_at + k) % rows.size()];
        if (!r.on && !r.undo) continue;
        g_flag_at = (g_flag_at + k + 1) % rows.size();
        for (const auto &s : r.sets) fire("SET_PED_CONFIG_FLAG", wd::args().e(me()).i(static_cast<uint64_t>(s.first)).i(r.on ? s.second : !s.second));
        if (r.undo) { r.undo = false; flog(std::string(r.label) + " off: flags set back"); return; }
        if (!r.logged) {
            r.logged = true;
            const int id = r.sets.front().first;
            std::string label = r.label;
            ask("GET_PED_CONFIG_FLAG", wd::args().e(me()).i(static_cast<uint64_t>(id)), [label, id](bool ok, const uint64_t *res) {
                flog(label + " on: flag " + std::to_string(id) + " reads " + (ok ? std::to_string(static_cast<int>(res[0] & 0xFF)) : std::string("?")));
            });
        }
        return;
    }
}

// ---------------------------------------------------------------- per frame

inline void tick() {
    asks_tick();
    if (!g_ch.get()) return;
    guns_tick();
    people_tick();
    vehfun_tick();
    extras_tick();
    portals_tick();
    flags_tick();
}
inline bool reg_tick = vm::register_tick([] { tick(); });

// ---------------------------------------------------------------- pages

inline void page_root(std::vector<item> &v, bool, bool x) {
    if (!x) v.push_back(button("(Experimental Is Off)", "Everything here is new and not yet tried in the game: turn on Experimental "
                                                       "Features in Misc Settings to use it.", {}, false));
    v.push_back(sub("Weapon Fun", "Utility guns (teleport, delete, freeze, revive, hijack, paint, launch, explode, body switch), "
                    "one-hit kill, knockout rounds, triggerbot, random weapon.", P_WEAPON_FUN));
    v.push_back(sub("Weapon Kits", "Themed weapon sets and a random weapon.", P_KITS));
    v.push_back(sub("People Around You", "Arm or disarm people and police, freeze them, their health, zombie apocalypse, mayhem traffic.", P_PEOPLE));
    v.push_back(sub("Nearest Person", "Orders to the nearest person or the one you aim at: follow, chase, wander, scenario, hands up...", P_NEAREST));
    v.push_back(sub("Vehicle Fun", "Spawn options, randomize, drive on water and walls, vehicle weapons, boost, opacity.", P_VEH_FUN));
    v.push_back(sub("Character Extras", "Use the nearest scenario, combat movement, hands up, pain sounds, opacity.", P_EXTRAS));
    v.push_back(sub("Attach Props", "Attach the props you spawned to you or your vehicle, with offsets.", P_ATTACH));
    v.push_back(sub("Character Flags", "Game flags on your character: no knockout, keep hat, stealth walk...", P_FLAGS));
    v.push_back(sub("Attribute Ranks", "Read and set your character's attribute ranks.", P_ATTR));
    v.push_back(sub("Portals", "Two points: walk into one, come out of the other.", P_PORTALS));
}

inline void page_weapon_fun(std::vector<item> &v, bool p, bool x) {
    v.push_back(status_row()); // always there: the rows below keep their places when a result comes in
    const bool ok = p && x;
    item gm = list("Utility Gun", xdesc("What a shot does to what you aim at. Teleport with nothing aimed at: to where the "
                                        "camera's line hits. Paint, Launch and Explode act on vehicles (or the vehicle of the "
                                        "person hit); Body Switch puts you into the person hit. Explosive Impact: an explosion "
                                        "where the shot lands (the camera's line), on any surface."),
                   &G.mode, gun_modes);
    gm.enabled = ok;
    v.push_back(gm);
    v.push_back(fslider("Launch Speed", "The speed Launch Vehicle gives (m/s).", &G.launch_speed, 10.0f, 80.0f, 5.0f));
    v.push_back(button("Unfreeze All Frozen", xdesc("Unfreezes everything Freeze froze."), [] { unfreeze_all(); }, ok && !G.frozen.empty()));
    v.push_back(check("One-Hit Kill", xdesc("A person you shoot dies at once (their health set to 0)."), &G.one_hit, {}, ok));
    v.push_back(check("Knockout Rounds", xdesc("A person you shoot is knocked out instead (TASK_KNOCKED_OUT)."), &G.tranq, {}, ok));
    v.push_back(check("Triggerbot", xdesc("While you aim at a living person a bullet of your weapon goes to them, 4 a second "
                                          "(a scripted bullet, not your gun's trigger)."),
                      &G.trigger, {}, ok));
    v.push_back(islider("Triggerbot Damage", "The damage of each triggerbot bullet.", &G.trigger_damage, 10, 200, 10));
    v.push_back(check("Random Weapon Every Shot", xdesc("Each new burst of fire gives you a random weapon (at most one a second)."),
                      &G.rand_shot, {}, ok));
    v.push_back(button("Launch Vehicle I Aim At", xdesc("Throws the vehicle you aim at (or the one of the person you aim at)."),
                       [] { aimed_vehicle([](E t) { launch(t, G.launch_speed); }, "launch"); }, ok));
    v.push_back(button("Explode Vehicle I Aim At", xdesc("Blows up the vehicle you aim at."), [] { aimed_vehicle([](E t) { explode(t); }, "explode"); }, ok));
    v.push_back(islider("Explosion Type", "The explosion type of Explosive Impact and the strikes (the game's number; which number is "
                        "which look has not been checked).", &G.boom_type, 0, 80, 1));
    v.push_back(fslider("Explosion Size", "The size of Explosive Impact and the strikes.", &G.boom_scale, 0.25f, 5.0f, 0.25f));
    v.push_back(button("Strike Where I Look", xdesc("One explosion where the camera's line hits (400 m at most)."), [] { strike(false); }, ok));
    v.push_back(button("Orbital Strike Where I Look", xdesc("A big explosion where the camera's line hits and six around it, 6 m out."),
                       [] { strike(true); }, ok));
}

inline void page_kits(std::vector<item> &v, bool p, bool x) {
    v.push_back(status_row()); // always there: the rows below keep their places when a result comes in
    const bool ok = p && x;
    for (const auto &k : kits()) {
        const kit *kp = &k;
        v.push_back(button(std::string(k.name) + " Kit", xdesc(k.desc), [kp] { give_kit(*kp); }, ok));
    }
    v.push_back(button("Give Random Weapon", xdesc("Any weapon but tools, equipped."), [] { give_random(); }, ok));
}

inline void page_people(std::vector<item> &v, bool p, bool x) {
    v.push_back(status_row()); // always there: the rows below keep their places when a result comes in
    const bool ok = p && x && !wd::g_scan.busy;
    std::vector<std::string> picks = {"Random Gun"};
    for (const auto &w : weapon_hashes) picks.push_back(w.name);
    v.push_back(list("Weapon To Give", "What Arm gives: a random gun or one weapon.", &PS.weapon_pick, picks));
    v.push_back(button("Arm Nearby People", xdesc("Everyone within about 60 m gets the weapon above."),
                       [] { each_person([](E e) { arm(e); }, "armed"); }, ok));
    v.push_back(button("Disarm Nearby People", xdesc("Takes all ammo from everyone within about 60 m."),
                       [] { each_person([](E e) { disarm(e); }, "disarmed"); }, ok));
    v.push_back(button("Arm Nearby Police", xdesc("Only the police around you."), [] { each_cop([](E e) { arm(e); }, "police armed"); }, ok));
    v.push_back(button("Disarm Nearby Police", xdesc("Takes the police's ammo."), [] { each_cop([](E e) { disarm(e); }, "police disarmed"); }, ok));
    v.push_back(button("Freeze Nearby People", xdesc("They cannot move."), [] {
        each_person([](E e) { fire("FREEZE_ENTITY_POSITION", wd::args().e(e).i(1)); if (std::find(PS.frozen.begin(), PS.frozen.end(), e) == PS.frozen.end()) PS.frozen.push_back(e); }, "frozen");
    }, ok));
    v.push_back(button("Unfreeze Them", xdesc("Everyone Freeze Nearby People froze."), [] {
        for (const auto &e : PS.frozen) fire("FREEZE_ENTITY_POSITION", wd::args().e(e).i(0));
        note("unfrozen (" + std::to_string(PS.frozen.size()) + ")");
        PS.frozen.clear();
    }, p && x && !PS.frozen.empty()));
    v.push_back(islider("Health To Set", "What Set Nearby People's Health gives (100 is weak, 1000 is very tough).", &PS.health, 100, 2000, 100));
    v.push_back(button("Set Nearby People's Health", xdesc("Their maximum and current health to the value above."),
                       [] { each_person([](E e) { set_toughness(e); }, "health set"); }, ok));
    v.push_back(button("Nearby People Attack Me", xdesc("Everyone around turns on you."), [] { each_person([](E e) { attack_me(e); }, "attacking"); }, ok));
    v.push_back(check("Zombie Apocalypse", xdesc("Every 4 s the people around lose their ammo and go for you with their fists; "
                                                 "Never Wanted goes on meanwhile. Off calms them."),
                      &PS.zombies, [] { zombies_toggle(); }, p && x));
    v.push_back(check("Mayhem Traffic", xdesc("Every 6 s the drivers around drive aggressively and fast."), &PS.mayhem, {}, p && x));
}

inline void page_nearest(std::vector<item> &v, bool p, bool x) {
    v.push_back(status_row()); // always there: the rows below keep their places when a result comes in
    const bool ok = p && x;
    v.push_back(list("Who", "Nearest: the nearest person within 30 m. Aimed: the person you aim at. Same: the last one ordered.",
                     &g_target_mode, {"Nearest", "Aimed", "Same"}));
    struct ord { const char *label; const char *desc; void (*f)(E); };
    static const ord ords[] = {
        {"Follow Me", "Walks with you and keeps doing so.", order_follow},
        {"Chase Me", "In a vehicle: chases you; on foot: follows you.", order_chase},
        {"Wander", "Walks (or drives) around.", order_wander},
        {"Use A Scenario", "Uses the nearest scenario point near them (sit, lean...).", order_scenario},
        {"Hands Up", "Puts their hands up at you.", order_hands_up},
        {"Cower", "Cowers for 10 s.", order_cower},
        {"Flee", "Runs from you.", order_flee},
        {"Attack Me", "Fights you.", attack_me},
        {"Knock Out", "Knocked out on the spot.", [](E t) { fire("TASK_KNOCKED_OUT", wd::args().e(t).i(0).i(0)); }},
        // _CUFF_PED(ped); SET_ENABLE_HANDCUFFS(ped, 1, 0): the scripts' shapes (police.hpp cuffs the same way).
        {"Cuff", "Puts handcuffs on them.", [](E t) { fire("_CUFF_PED", wd::args().e(t)); fire("SET_ENABLE_HANDCUFFS", wd::args().e(t).i(1).i(0)); }},
        // UNCUFF_PED(ped); SET_ENABLE_HANDCUFFS(ped, 0, 0): the scripts' shapes.
        {"Uncuff", "Takes the handcuffs off.", [](E t) { fire("UNCUFF_PED", wd::args().e(t)); fire("SET_ENABLE_HANDCUFFS", wd::args().e(t).i(0).i(0)); }},
        {"Kill", "Health to 0.", kill},
        {"Revive Or Heal", "Brings a dead person back, or heals a living one.", revive},
        {"Arm", "Gives the weapon picked in People Around You.", arm},
        {"Disarm", "Takes their ammo.", disarm},
        {"Bring Here", "Puts them 2 m in front of you.", [](E t) { put_at(t, ahead(2.0f)); }},
        {"Clear Tasks", "Stops what they are doing.", order_clear},
    };
    for (const auto &o : ords) {
        const ord *op = &o;
        v.push_back(button(o.label, xdesc(o.desc), [op] { with_target(op->f, op->label); }, ok));
    }
}

inline void page_veh_fun(std::vector<item> &v, bool p, bool x) {
    v.push_back(status_row()); // always there: the rows below keep their places when a result comes in
    const bool ok = p && x, in = ok && g_me.in_vehicle;
    v.push_back(check("Spawn Invincible", xdesc("Vehicles you spawn from the Vehicle Spawner take no damage."), &VF.spawn_god, {}, ok));
    v.push_back(check("Spawn With Random Paint", xdesc("Vehicles you spawn get random paint, tint and neon."), &VF.spawn_paint, {}, ok));
    item last = button("Spawn Last Vehicle Again", xdesc("The last vehicle the Vehicle Spawner made."),
                       [] { vh::g_spawn.start(VF.last_model, VF.last_label); }, ok && VF.last_model != 0);
    last.right = VF.last_model ? VF.last_label : "none yet";
    v.push_back(last);
    v.push_back(button("Randomize This Vehicle", xdesc("Random paint, secondary paint, window tint and neon (the game's look recipes)."),
                       [] { randomize_vehicle(car()); }, in));
    v.push_back(check("Drive On Water", xdesc("Under the water line your vehicle is lifted back onto it (scripted lift)."), &VF.water, {}, ok));
    v.push_back(check("Downforce (Drive On Walls)", xdesc("Pushes the vehicle into the road along its own down, 10 times a second."),
                      &VF.downforce, {}, ok));
    v.push_back(fslider("Downforce Strength", "The push each tenth of a second (game force units, untested).", &VF.force, 0.5f, 20.0f, 0.5f));
    v.push_back(check("Vehicle Weapons", xdesc("Hold the key below to fire from the front of the vehicle (menu closed)."), &VF.guns, {}, ok));
    v.push_back(list("Vehicle Weapon", "What Vehicle Weapons fires.", &VF.gun_kind, veh_gun_names));
    v.push_back(list("Vehicle Weapon Key", "The keyboard key that fires.", &VF.gun_key, key_names));
    v.push_back(check("Boost Key", xdesc("Hold the key below to speed up (menu closed)."), &VF.horn_boost, {}, ok));
    v.push_back(list("Boost Key Is", "The keyboard key for Boost Key.", &VF.boost_key, key_names));
    v.push_back(fslider("Boost Amount", "m/s added each quarter second while held.", &VF.boost, 2.0f, 30.0f, 2.0f));
    v.push_back(islider("Vehicle Opacity", xdesc("255 solid, 0 see-through (SET_ENTITY_ALPHA)."), &VF.alpha, 0, 255, 15, [] {
        if (on() && car().ok()) fire("SET_ENTITY_ALPHA", wd::args().e(car()).i(static_cast<uint64_t>(VF.alpha)).i(0));
    }));
    v.push_back(button("Reset Vehicle Opacity", xdesc("Makes your vehicle solid again (RESET_ENTITY_ALPHA)."), [] { VF.alpha = 255; fire("RESET_ENTITY_ALPHA", wd::args().e(car())); }, in));
    v.push_back(button("Drive Around By Itself", xdesc("Your character drives around (TASK_VEHICLE_DRIVE_WANDER)."), [] {
        fire("TASK_VEHICLE_DRIVE_WANDER", wd::args().e(me()).e(car()).f(20.0f).i(0x104087).i(0));
        note("driving around by itself (Stop Driving takes back control)");
    }, in));
    v.push_back(button("Stop Driving", xdesc("Takes back control."), [] { fire("CLEAR_PED_TASKS", wd::args().e(me()).i(1).i(0)); note("stopped"); }, in));
}

inline void page_extras(std::vector<item> &v, bool p, bool x) {
    v.push_back(status_row()); // always there: the rows below keep their places when a result comes in
    const bool ok = p && x;
    v.push_back(button("Use Nearest Scenario", xdesc("Sit, lean, use the ATM...: the nearest scenario point within 20 m."),
                       [] { use_scenario(me(), g_me.pos); note("using the nearest scenario"); }, ok && !g_me.in_vehicle));
    v.push_back(button("Stop What I'm Doing", xdesc("Clears your tasks."), [] { fire("CLEAR_PED_TASKS", wd::args().e(me()).i(1).i(0)); note("stopped"); }, ok));
    v.push_back(check("Combat Movement", xdesc("Walk, jog and sprint the combat way (action mode)."), &X.action, {}, ok));
    v.push_back(button("Hands Up", xdesc("You put your hands up."), [] {
        fire("TASK_HANDS_UP", wd::args().e(me()).i(minus1).e(E{}).i(minus1).i(0));
    }, ok && !g_me.in_vehicle));
    v.push_back(button("Cower", xdesc("You cower for 10 s."), [] { fire("TASK_COWER", wd::args().e(me()).i(10000).e(E{}).i(0)); }, ok && !g_me.in_vehicle));
    v.push_back(islider("Pain Sound", "Which pain sound Play Pain Sound makes (the number the game takes).", &X.pain, 0, 12, 1));
    // PLAY_PAIN(ped, type, 0, 0, 0): the scripts' shape (type 1 there).
    v.push_back(button("Play Pain Sound", xdesc("You make the pain sound picked above (PLAY_PAIN; which number is which sound is not checked)."), [] { fire("PLAY_PAIN", wd::args().e(me()).i(static_cast<uint64_t>(X.pain)).i(0).i(0).i(0)); }, ok));
    v.push_back(islider("My Opacity", xdesc("255 solid, 0 see-through (SET_ENTITY_ALPHA)."), &X.alpha, 0, 255, 15, [] {
        if (on()) fire("SET_ENTITY_ALPHA", wd::args().e(me()).i(static_cast<uint64_t>(X.alpha)).i(0));
    }));
    v.push_back(button("Reset My Opacity", xdesc("Makes you solid again (RESET_ENTITY_ALPHA)."), [] { X.alpha = 255; fire("RESET_ENTITY_ALPHA", wd::args().e(me())); }, ok));
}

inline void page_attach(std::vector<item> &v, bool p, bool x) {
    v.push_back(status_row()); // always there: the rows below keep their places when a result comes in
    const bool ok = p && x;
    const auto &props = wd::g_props.props;
    if (props.empty()) {
        v.push_back(button("(No Props Spawned Yet)", "Spawn a prop first: Prop Spawner on the main menu.", {}, false));
    } else {
        std::vector<std::string> names;
        for (size_t i = 0; i < props.size(); ++i) names.push_back(std::to_string(i + 1) + ". " + props[i].name);
        AT.prop = std::clamp(AT.prop, 0, static_cast<int>(names.size()) - 1);
        v.push_back(list("Prop", "One of the props you spawned.", &AT.prop, names));
    }
    v.push_back(list("Attach To", "You, or the vehicle you are in.", &AT.target, {"Me", "My Vehicle"}));
    std::vector<std::string> bn;
    for (const auto &b : bones) bn.push_back(b.label);
    v.push_back(list("Bone", "On you: a bone tag the game's scripts use (which body part each is has not been checked in the "
                     "game yet); No Bone is your body's origin. A vehicle always takes its body.",
                     &AT.bone, bn));
    v.push_back(fslider("Offset X", "Metres to the side.", &AT.ox, -5.0f, 5.0f, 0.05f));
    v.push_back(fslider("Offset Y", "Metres forward.", &AT.oy, -5.0f, 5.0f, 0.05f));
    v.push_back(fslider("Offset Z", "Metres up.", &AT.oz, -5.0f, 5.0f, 0.05f));
    v.push_back(fslider("Rotation X", "Degrees.", &AT.rx, -180.0f, 180.0f, 15.0f));
    v.push_back(fslider("Rotation Y", "Degrees.", &AT.ry, -180.0f, 180.0f, 15.0f));
    v.push_back(fslider("Rotation Z", "Degrees.", &AT.rz, -180.0f, 180.0f, 15.0f));
    v.push_back(button("Attach", xdesc("Attaches the prop with the bone and offsets above (again to move it)."), [] { attach_selected(); },
                       ok && !props.empty()));
    v.push_back(button("Detach This Prop", xdesc("Detaches the prop picked above; it stays where it is."), [] {
        const auto &pr = wd::g_props.props;
        if (pr.empty()) return;
        const E e = pr[static_cast<size_t>(std::clamp(AT.prop, 0, static_cast<int>(pr.size()) - 1))].h;
        detach(e);
        AT.attached.erase(std::remove(AT.attached.begin(), AT.attached.end(), e), AT.attached.end());
        note("detached " + hx(e));
    }, ok && !props.empty()));
    v.push_back(button("Detach All", xdesc("Everything attached here."), [] { detach_all(); }, ok && !AT.attached.empty()));
}

inline void page_flags(std::vector<item> &v, bool p, bool x) {
    v.push_back(status_row()); // always there: the rows below keep their places when a result comes in
    const bool ok = p && x;
    v.push_back(button("About These Flags", "Flag numbers from the previous game's list; whether this game uses the same numbers is "
                       "not checked yet. Each is set again every few seconds; off sets it back. The log reads each flag back.",
                       {}, false));
    for (auto &r : flag_rows()) {
        flag_row *rp = &r;
        v.push_back(check(r.label, xdesc(r.desc), &r.on, [rp] { if (!rp->on) rp->undo = true; else rp->logged = false; }, ok));
    }
    v.push_back(islider("Flag Lab: Flag", "Any flag number, to try by hand.", &g_lab_flag, 0, 600, 1));
    v.push_back(button("Flag Lab: Read", xdesc("Reads the flag on you (GET_PED_CONFIG_FLAG) into the status line."), [] {
        const int id = g_lab_flag;
        ask("GET_PED_CONFIG_FLAG", wd::args().e(me()).i(static_cast<uint64_t>(id)), [id](bool ok2, const uint64_t *r) {
            note("flag " + std::to_string(id) + " reads " + (ok2 ? std::to_string(static_cast<int>(r[0] & 0xFF)) : std::string("?")));
        });
    }, ok));
    v.push_back(button("Flag Lab: Set On", xdesc("Sets the flag above on you, once (SET_PED_CONFIG_FLAG)."), [] { fire("SET_PED_CONFIG_FLAG", wd::args().e(me()).i(static_cast<uint64_t>(g_lab_flag)).i(1)); note("flag " + std::to_string(g_lab_flag) + " set on"); }, ok));
    v.push_back(button("Flag Lab: Set Off", xdesc("Sets the flag above off on you, once."), [] { fire("SET_PED_CONFIG_FLAG", wd::args().e(me()).i(static_cast<uint64_t>(g_lab_flag)).i(0)); note("flag " + std::to_string(g_lab_flag) + " set off"); }, ok));
}

inline int g_attr = 0, g_rank = 100;
inline void page_attr(std::vector<item> &v, bool p, bool x) {
    v.push_back(status_row()); // always there: the rows below keep their places when a result comes in
    const bool ok = p && x;
    v.push_back(islider("Attribute", "The attribute number. The game's scripts set 0, 1, 3 and 24 and read 24, 25, 27, 30, 31 and "
                        "33; what each one is has not been checked in the game.",
                        &g_attr, 0, 40, 1));
    v.push_back(islider("Rank", "The rank Set Base Rank gives.", &g_rank, 0, 100, 5));
    v.push_back(button("Read Rank", xdesc("GET_ATTRIBUTE_RANK(you, attribute) into the status line."), [] {
        const int a = g_attr;
        ask("GET_ATTRIBUTE_RANK", wd::args().e(me()).i(static_cast<uint64_t>(a)), [a](bool ok2, const uint64_t *r) {
            note("attribute " + std::to_string(a) + " rank " + (ok2 ? std::to_string(static_cast<int32_t>(r[0])) : std::string("?")));
        });
    }, ok));
    // SET_ATTRIBUTE_BASE_RANK(ped, attribute, rank): the scripts' shape (SET_ATTRIBUTE_BASE_RANK(a, b, 24, 100)).
    v.push_back(button("Set Base Rank", xdesc("SET_ATTRIBUTE_BASE_RANK(you, attribute, rank)."), [] {
        fire("SET_ATTRIBUTE_BASE_RANK", wd::args().e(me()).i(static_cast<uint64_t>(g_attr)).i(static_cast<uint64_t>(g_rank)));
        note("attribute " + std::to_string(g_attr) + " base rank set to " + std::to_string(g_rank));
    }, ok));
    v.push_back(button("Max The Scripts' Four", xdesc("Base rank 100 for attributes 0, 1, 3 and 24."), [] {
        for (int a : {0, 1, 3, 24}) fire("SET_ATTRIBUTE_BASE_RANK", wd::args().e(me()).i(static_cast<uint64_t>(a)).i(100));
        note("attributes 0, 1, 3 and 24 set to 100");
    }, ok));
}

inline void page_portals(std::vector<item> &v, bool p, bool x) {
    v.push_back(status_row()); // always there: the rows below keep their places when a result comes in
    const bool ok = p && x;
    item a = button("Place Portal A Here", xdesc("Where you stand."), [] { PT.a = g_me.pos; PT.have_a = true; note("portal A at " + fmt_vec(PT.a)); }, ok);
    if (PT.have_a) a.right = "set";
    v.push_back(a);
    item b = button("Place Portal B Here", xdesc("Where you stand."), [] { PT.b = g_me.pos; PT.have_b = true; note("portal B at " + fmt_vec(PT.b)); }, ok);
    if (PT.have_b) b.right = "set";
    v.push_back(b);
    v.push_back(check("Portals On", xdesc("Walk (or drive) within 2 m of one: you come out 3 m past the other."), &PT.on, {}, ok));
    v.push_back(button("Remove Portals", "Forgets both points and turns Portals off.", [] { PT = {}; note("portals removed"); }, PT.have_a || PT.have_b));
}

// ---------------------------------------------------------------- registration

inline bool reg_main = vm::register_main([](std::vector<item> &v, bool, bool) {
    v.push_back(sub("More Features", "Utility guns, weapon kits, the people around you, orders, vehicle fun, attach props, "
                    "character flags and more (all need Experimental).", P_ROOT));
});
inline bool reg_pages = [] {
    vm::register_page(P_ROOT, "More Features", page_root);
    vm::register_page(P_WEAPON_FUN, "Weapon Fun", page_weapon_fun);
    vm::register_page(P_KITS, "Weapon Kits", page_kits);
    vm::register_page(P_PEOPLE, "People Around You", page_people);
    vm::register_page(P_NEAREST, "Nearest Person", page_nearest);
    vm::register_page(P_VEH_FUN, "Vehicle Fun", page_veh_fun);
    vm::register_page(P_EXTRAS, "Character Extras", page_extras);
    vm::register_page(P_ATTACH, "Attach Props", page_attach);
    vm::register_page(P_FLAGS, "Character Flags", page_flags);
    vm::register_page(P_ATTR, "Attribute Ranks", page_attr);
    vm::register_page(P_PORTALS, "Portals", page_portals);
    return true;
}();

} // namespace vx::vi::feat
