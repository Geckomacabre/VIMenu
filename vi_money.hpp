// VI Menu: Money & Cheats (was Money & Pickups; the game's cheat codes page is linked from it). A real Add Money (an amount of your choice, its balance read before and after and put in
// the log). The pickups (cash piles, a money bag), dropping and selling need a larp update: one line on the Money page says
// so (the Spawn Pickups page stays registered, unlinked); Drugs & Contraband shows once an item key is known. Page ids
// 1100-1199 (vmenu.hpp "VI Menu modules").
// SPDX-License-Identifier: GPL-3.0-or-later
//
// What the game does (decompiled scripts, build b99f876b; fork-review/natives3\money.json):
// - Story money is not a native value: it is the inventory item currency_cash (joaat 0x7C407083) held in cash
//   containers (pocket 0x7B78A969, bank 0x33D93B8C). Scripts change it only with a script transaction; no native
//   adds it. SET_PED_MONEY is the cash a ped drops, not your balance.
// - Reading: _INVENTORY_GET_INVENTORY_ID_FROM_PED(ped) -> inventory id, then
//   _INVENTORY_GET_INVENTORY_ITEM_COUNT_WITH_ITEMID(inventory, item key, 1) -> count (int64), as
//   0x104917EF7263458D.ysc.cs:~12460 (func at 0x00D88F) does with a literal item key. Both plain (no task), so they are
//   called directly.
// - VI_GIVE_ITEM_TO_PED_ASYNC (0xF6B90B9A3B4F8493) cannot give cash: its request check (image 0x192DA80) looks the key
//   up with 0x81790, the lookup IS_WEAPON_VALID is (0x4A8BA90 -> 0x1D3ED50 -> 0x81790 != 0), and every key the scripts
//   give with it is a WEAPONSPEC. A key it does not know finishes the task at once with nothing made (status 5 at the
//   call, as Add Money logged 2026-12-07). Its 48-byte request: item key +0x10, preset key +0x14, MODE +0x18 (0..4;
//   1 = exactly the amount, as shared.ysc.cs:2051250 gives 100 of an item) and AMOUNT +0x1C (ammo for a weapon), reason
//   +0x24 (0xE4DF46D5 "default"), equip +0x28 (0/1/2), +0x2C. Read Balance also asks IS_WEAPON_VALID about the key.
// - Adding cash: the game's own "playercash" body, 0xCB466D0841607AEC.ysc.cs func_040FF1 (line 138553): $250,000 a run,
//   to the pocket's free space then the bank's. larp (branch larp-sf-cash, LARP_SHVI_CASH=1) runs it as script_call
//   0xFFFFFF09 at the engine's next call of the cheat program's LB/RB handler, which vimenu.asi presses for it. It skips
//   the cheat's unlock checks. Add Money runs it as often as the amount needs and reads the balance before and after.
// - World items (VI_CREATE_WORLD_ITEM_ASYNC 0x369B62E9F091CA37) are async and larp has no wrapper for them yet: the
//   rows that would drop a pickup on the ground say "needs a larp update" and call nothing. Until then a pickup is
//   given straight into your inventory (cash: added on the spot), with a notice.
// - Setting cash exactly (Set Cash To / Set Bank To / Set Stash To): ported from Kerosene (github.com/ACDevkit/Kerosene,
//   MIT; src/wallet.cpp, which credits KillianG/gta6-mod-sdk and letilav0/VISE set_cash_bucket, both MIT): vimenu.asi
//   finds your cash item the way the game's own balance getters do and writes its count (vi_wallet.hpp). The page posts
//   the made-up hash wallet_set; before and after are the game's getters, read again 1.5 s later, and for carried cash
//   also the inventory count native as Add Money reads it. Game image 1.0.2.1 under larp only; Experimental.
// - The carry limit is not fixed: the game raises it as the story goes on. Its scripts work it out as shared.ysc.cs
//   func_43FAC7 / func_43F8A2 do: for each item the pocket container (0x7B78A969) holds that is not cash, its compatible
//   slots (_INVENTORY_GET_INVENTORY_ITEM_COMPATIBLE_SLOTS, a script array) and _GET_ITEM_SLOT_MAX_COUNT(currency_cash,
//   slot, 0) summed (-1: no limit). The container's items come from the inventory object's own methods, which no native
//   returns, so the menu cannot add it up itself. The limit used is vimenu.ini CarryLimit ($20,000 at first), set on the
//   Money page; "Read Cash Slot Limit" (Experimental) asks the game for the cash slot's maximum
//   (_GET_DEFAULT_ITEM_SLOT_INFO(currency_cash, 0xD74179C5, 0) as the scripts find an item's default slot, then
//   _GET_ITEM_SLOT_MAX_COUNT) and offers it as the limit; whether it follows the story is not known yet.
// - Phone savings: the fourth account, a currency container of its own (vi_wallet.hpp SAVINGS); read and set through the
//   same inventory walk as the others (Experimental).
#pragma once
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include "vmenu.hpp"
#include "vi_self.hpp"
#include "vi_wallet.hpp"

namespace vx::vi::money {

using namespace vx::trainer;
namespace vm = vx::vmenu;
using vm::item;
using vm::button;
using vm::sub;
using vm::list;
using vm::islider;

// ---------------------------------------------------------------- page ids (1100-1199)

enum page : int { P_MONEY = 1100, P_PICKUPS = 1101, P_ITEMS = 1102 };

// ---------------------------------------------------------------- the game's keys

constexpr uint32_t currency_cash = 0x7C407083u; // joaat("currency_cash"): the story money item
constexpr uint32_t reason_default = 0xE4DF46D5u; // joaat("default"): the give reason the scripts pass
constexpr const char *larp_update = "needs a larp update";
// What one run of the game's playercash body adds (0xCB466D0841607AEC.ysc.cs:138631), capped by pocket and bank space.
constexpr int64_t cheat_cash = 250000;
// The cash you carry stops at the save's carry limit ($20,000 early in the story: in game 2026-12-08 one $250,000 run
// took $9 to $20,000). The game raises it as the story goes on; the limit used is the Money page's Carry Limit.
constexpr int64_t carry_cap_default = 20000;
inline int64_t g_carry = carry_cap_default; // dollars; vimenu.ini [VIMenu] CarryLimit
inline int g_carry_k = 20;                   // the Carry Limit row, in $1,000s
inline bool g_carry_loaded = false;
inline void load_carry() {
    if (g_carry_loaded) return;
    g_carry_loaded = true;
    char b[32] = {};
    size_t n = sizeof(b) - 1;
    if (reshade::get_config_value(nullptr, "VIMenu", "CarryLimit", b, &n)) {
        const long long v = std::strtoll(b, nullptr, 10);
        if (v >= 1000 && v <= 100000000) g_carry = v;
    }
    g_carry_k = static_cast<int>(g_carry / 1000);
}
inline void save_carry() { reshade::set_config_value(nullptr, "VIMenu", "CarryLimit", std::to_string(g_carry).c_str()); }
inline int64_t carry_cap() { load_carry(); return g_carry; }
// "Read Cash Slot Limit": the game's cash slot maximum (-1 not read, -2 the game answered no limit / nothing).
inline int64_t g_slot_limit = -1;
constexpr uint32_t root_holder = 0xD74179C5u;  // the holder the scripts pass to _GET_DEFAULT_ITEM_SLOT_INFO for an item's default slot
constexpr uint32_t no_slot = 0xA1212100u;      // _GET_DEFAULT_ITEM_SLOT_INFO's "no slot" (the scripts compare with it)
// larp's cash call (script_call 0xFFFFFF09): a made-up hash vimenu.asi takes for it (no game native has it). ret[0]: 1
// ran, 0 the cheat object had no owner yet. Errors: 5 no script_call in this larp, 6 the LB/RB handler did not come in
// time (or the call failed), 8 larp refused it (an older larp, LARP_SHVI_CASH not 1, or one of its checks).
inline constexpr nat::native larp_cash = {"larp: the game's playercash body (0xFFFFFF09)", 0x4C41525043415348ull, 0, 0, 1, "larp"};

// The exact set (vimenu.asi run_wallet, vi_wallet.hpp): a made-up hash ("VIMNWALT") the asi takes itself, never a game
// native. Cells (bucket 0 cash / 1 bank / 2 stash / 3 savings, amount (0 only reads), the carry limit); ret[0] vi_wallet.hpp
// result, [1] before, [2] after, [3] stacks, [4..7] the game's cash, bank, stash, total.
inline constexpr nat::native wallet_set = {"vimenu: set cash exactly (the game's inventory code)", 0x56494D4E57414C54ull, 0, 3, 1, "vimenu"};

// An inventory item the game gives (drugs, contraband, loot). key: its item key (joaat of the item name).
struct goods { const char *label; uint32_t key; const char *what; };
inline constexpr goods goods_list[] = {
    {"Cash Wad", currency_cash, "currency_cash: added to your money"},
};

// ---------------------------------------------------------------- notes and the log

inline std::string g_note;
inline void note(const std::string &s) {
    g_note = s;
    if (vx::vi::self::g_diag_log) vx::vi::self::g_diag_log(("vimenu: money: " + s).c_str());
}

// The give request (VI_GIVE_ITEM_TO_PED_ASYNC, 10 cells: ped (2), request (6), token, call site), as Weapons builds it
// but with an amount and no equip: mode 1 (exactly the amount) at +0x18, the amount at +0x1C. Weapon specs only.
inline std::vector<uint64_t> give_item_args(const uint64_t ped[2], uint32_t key, int32_t quantity) {
    uint8_t b[48] = {};
    auto put32 = [&](int o, uint32_t v) { std::memcpy(b + o, &v, 4); };
    put32(0x10, key);
    put32(0x18, 1);
    put32(0x1C, static_cast<uint32_t>(quantity));
    put32(0x24, reason_default);
    put32(0x28, 0);
    std::vector<uint64_t> a = {ped[0], ped[1]};
    uint64_t w[6];
    std::memcpy(w, b, 48);
    a.insert(a.end(), w, w + 6);
    a.push_back(0);
    a.push_back(31726);
    return a;
}

// ---------------------------------------------------------------- give and read back

// One give at a time: the balance (or the item's count) read, the item given, a pause, read again; the change logged.
struct give_job {
    int step = 0; // 0 idle; 1 inventory id; 2 count before; 3 giving; 4 pause; 5 count after; 6, 7 read only: IS_WEAPON_VALID
    uint32_t key = 0;
    int32_t quantity = 0;
    int repeats = 0;       // gives still to make after this one (piles: one give per pile)
    std::string what;
    uint64_t inventory = 0;
    int64_t before = -1, after = -1;
    int valid = -1; // IS_WEAPON_VALID(key) on a read: 1 the give native knows the key, 0 not, -1 not read
    int slot = -1;
    DWORD at = 0;
    bool busy() const { return step != 0; }

    void start(uint32_t k, int32_t q, int times, std::string label) {
        if (busy() || !g_me.have || q < 0) return; // q 0: read only
        key = k;
        quantity = q;
        repeats = times > 1 ? times - 1 : 0;
        what = std::move(label);
        before = after = -1;
        valid = -1;
        inventory = 0;
        step = 1;
        slot = -1;
        note(what + ": reading your inventory...");
    }
    // 0 running, 1 done (r filled), -1 failed.
    int poll(uint64_t r[4]) {
        if (slot < 0) return -1;
        const uint32_t st = g_ch.state(slot);
        if (st != tr::DONE && st != tr::FAILED) return 0;
        for (int i = 0; i < 4; ++i) r[i] = g_ch.rets(slot)[i];
        const uint32_t e = g_ch.b ? g_ch.b->s[slot].error : 0;
        g_ch.free(slot);
        slot = -1;
        if (st == tr::FAILED) r[3] = e;
        return st == tr::DONE ? 1 : -1;
    }
    bool post(const nat::native *n, const std::vector<uint64_t> &a) {
        slot = n ? g_ch.post(n, a) : -1;
        return slot >= 0;
    }
    void finish(const std::string &s) {
        step = 0;
        repeats = 0;
        note(s);
    }
    std::string money(int64_t v) const {
        char b[48];
        std::snprintf(b, sizeof(b), key == currency_cash ? "$%lld" : "%lld", static_cast<long long>(v));
        return b;
    }

    void tick() {
        if (!step) return;
        uint64_t r[4] = {};
        const DWORD now = GetTickCount();
        switch (step) {
        case 1:
            if (slot < 0) {
                post(find("_INVENTORY_GET_INVENTORY_ID_FROM_PED"), {g_me.ped[0], g_me.ped[1]});
                return;
            }
            if (const int s = poll(r); s == 0) return;
            else if (s > 0) inventory = r[0] & 0xFFFFFFFFull;
            step = 2;
            return;
        case 2:
            if (slot < 0) {
                post(find("_INVENTORY_GET_INVENTORY_ITEM_COUNT_WITH_ITEMID"), {inventory, key, 1});
                return;
            }
            if (const int s = poll(r); s == 0) return;
            else if (s > 0) before = static_cast<int64_t>(r[0]);
            step = quantity == 0 ? 6 : 3;
            return;
        case 6: // read only: also whether the give native knows the key (it takes weapon specs only)
            if (slot < 0) {
                if (!post(find("IS_WEAPON_VALID"), {key})) step = 7;
                return;
            }
            if (const int s = poll(r); s == 0) return;
            else valid = s > 0 ? static_cast<int>(r[0] & 0xFF) : -1;
            step = 7;
            return;
        case 7: {
            char ids[96];
            std::snprintf(ids, sizeof(ids), " [item %08x, inventory %llx, IS_WEAPON_VALID %d]", key,
                          static_cast<unsigned long long>(inventory), valid);
            return finish(what + ": " + (before >= 0 ? money(before) : std::string("could not be read")) + ids);
        }
        case 3:
            if (slot < 0) {
                // Cash: larp runs the game's playercash body ($250,000 a run); anything else: the give native.
                const bool ok = key == currency_cash ? post(&larp_cash, {}) : post(&give_weapon_async, give_item_args(g_me.ped, key, quantity));
                if (!ok) return;
                note(what + ": giving " + money(quantity) + " (before: " + (before >= 0 ? money(before) : std::string("not read")) + ")...");
                return;
            }
            if (const int s = poll(r); s == 0) return;
            else if (s < 0) {
                // 5: this larp has no script_call; 6: larp refused the call or could not run it.
                if (key == currency_cash)
                    return finish(what + ": not given (larp's cash call did not run, code " + std::to_string(r[3]) + "): " +
                                  (r[3] == 8   ? "larp refused it: needs larp-sf-cash started with LARP_SHVI_CASH=1 (or see larp's log)"
                                   : r[3] == 6 ? "the game's cheat handler did not answer LB+RB in time (see larp's log)"
                                               : "this larp has no script_call"));
                return finish(what + ": not given (larp's give wrapper did not run, code " + std::to_string(r[3]) + "): " + larp_update);
            } else if (key == currency_cash && r[0] == 0) {
                return finish(what + ": not given: the game's cheat object has no owner yet (story not fully loaded?)");
            }
            at = now + 1500;
            step = 4;
            return;
        case 4:
            if (now < at) return;
            step = 5;
            return;
        case 5:
            if (slot < 0) {
                post(find("_INVENTORY_GET_INVENTORY_ITEM_COUNT_WITH_ITEMID"), {inventory, key, 1});
                return;
            }
            if (const int s = poll(r); s == 0) return;
            else if (s > 0) after = static_cast<int64_t>(r[0]);
            {
                char ids[64];
                std::snprintf(ids, sizeof(ids), " [item %08x, inventory %llx]", key, static_cast<unsigned long long>(inventory));
                if (before < 0 || after < 0) {
                    if (repeats > 0) break;
                    return finish(what + ": given " + money(quantity) + ", the balance could not be read back" + ids);
                }
                const int64_t d = after - before;
                // The cash you carry stops at the save's limit, which the game's own body works out: say so plainly (it
                // fills the pocket first, then puts the rest in the bank if it has room, which this balance does not show).
                const bool capped = key == currency_cash && after >= carry_cap();
                if (d <= 0)
                    return finish(what + ": no change (" + money(before) + " -> " + money(after) + "): " +
                                  (key == currency_cash ? std::string("the game added nothing: your pocket is at its limit for this point "
                                                                      "in the story (and the bank full?)")
                                                        : std::string("the game did not take it this way (the give takes weapon specs only)")) +
                                  ids);
                if (capped && repeats == 0)
                    return finish(what + ": " + money(before) + " -> " + money(after) + " (+" + money(d) + "). You now carry " + money(after) +
                                  ", your carry limit; the rest of the run went to your bank if it had room" + ids);
                if (repeats > 0) {
                    note(what + ": " + money(before) + " -> " + money(after) + " (+" + money(d) + "), " + std::to_string(repeats) + " more" + ids);
                    break;
                }
                return finish(what + ": " + money(before) + " -> " + money(after) + " (+" + money(d) + ")" + ids);
            }
        }
        // The next pile: give again from the last read.
        --repeats;
        before = after;
        step = 3;
    }
};
inline give_job g_give;

// ---------------------------------------------------------------- set exactly, and read back

// One set at a time: (cash only) the inventory count read as Add Money reads it, the set (its own read-back: the game's
// getters before and after the write), a pause, the game's getters read again, (cash only) the count read again.
struct set_job {
    int step = 0; // 0 idle; 1 inventory id; 2 count before; 3 the set; 4 pause; 5 read again; 6 count after; 7 the line
    uint32_t bucket = 0;
    int64_t amount = 0;
    int64_t limit = carry_cap_default; // the carry limit when it started (cash only)
    std::string what;
    uint64_t inventory = 0;
    int64_t count_before = -1, count_after = -1;
    uint64_t set_r[8] = {}, again_r[8] = {};
    bool again_ok = false;
    int slot = -1;
    DWORD at = 0;
    bool busy() const { return step != 0; }

    void start(uint32_t b, int64_t v, std::string label) {
        if (busy() || !g_me.have || v < 1) return;
        bucket = b;
        amount = v;
        limit = carry_cap();
        what = std::move(label);
        inventory = 0;
        count_before = count_after = -1;
        again_ok = false;
        slot = -1;
        step = b == wallet::WALLET ? 1 : 3;
        note(what + ": reading...");
    }
    // 0 running, 1 done (r filled), -1 failed (r[0] the error).
    int poll(uint64_t r[8]) {
        if (slot < 0) return -1;
        const uint32_t st = g_ch.state(slot);
        if (st != tr::DONE && st != tr::FAILED) return 0;
        for (int i = 0; i < 8; ++i) r[i] = g_ch.rets(slot)[i];
        const uint32_t e = g_ch.b ? g_ch.b->s[slot].error : 0;
        g_ch.free(slot);
        slot = -1;
        if (st == tr::FAILED) r[0] = e;
        return st == tr::DONE ? 1 : -1;
    }
    bool post(const nat::native *n, const std::vector<uint64_t> &a) {
        slot = n ? g_ch.post(n, a) : -1;
        return slot >= 0;
    }
    void finish(const std::string &s) {
        step = 0;
        note(s);
    }
    static std::string usd(int64_t v) {
        char b[40];
        std::snprintf(b, sizeof(b), "$%lld", static_cast<long long>(v));
        return b;
    }

    void tick() {
        if (!step) return;
        uint64_t r[8] = {};
        switch (step) {
        case 1:
            if (slot < 0) { post(find("_INVENTORY_GET_INVENTORY_ID_FROM_PED"), {g_me.ped[0], g_me.ped[1]}); return; }
            if (const int s = poll(r); s == 0) return;
            else if (s > 0) inventory = r[0] & 0xFFFFFFFFull;
            step = 2;
            return;
        case 2:
        case 6:
            if (slot < 0) { post(find("_INVENTORY_GET_INVENTORY_ITEM_COUNT_WITH_ITEMID"), {inventory, currency_cash, 1}); return; }
            if (const int s = poll(r); s == 0) return;
            else if (s > 0) (step == 2 ? count_before : count_after) = static_cast<int64_t>(r[0]);
            step = step == 2 ? 3 : 7;
            return;
        case 3:
            if (slot < 0) {
                if (post(&wallet_set, {bucket, static_cast<uint64_t>(amount), static_cast<uint64_t>(limit)}))
                    note(what + ": setting " + wallet::bucket_name(bucket) + " to " + usd(amount) + "...");
                return;
            }
            if (const int s = poll(r); s == 0) return;
            else if (s < 0)
                return finish(what + ": not done: the host did not take the request (code " + std::to_string(r[0]) + "): it needs vimenu.asi under larp");
            for (int i = 0; i < 8; ++i) set_r[i] = r[i];
            if (set_r[0] != wallet::OK)
                return finish(what + ": not done: " + wallet::text(static_cast<uint32_t>(set_r[0])) + " (the log's \"vimenu: wallet:\" line says more)");
            at = GetTickCount() + 1500;
            step = 4;
            return;
        case 4:
            if (GetTickCount() < at) return;
            step = 5;
            return;
        case 5:
            if (slot < 0) { post(&wallet_set, {bucket, 0, static_cast<uint64_t>(limit)}); return; }
            if (const int s = poll(r); s == 0) return;
            else if (s > 0 && r[0] == wallet::OK) { again_ok = true; for (int i = 0; i < 8; ++i) again_r[i] = r[i]; }
            step = bucket == wallet::WALLET ? 6 : 7;
            return;
        case 7: {
            const int64_t before = static_cast<int64_t>(set_r[1]), after = static_cast<int64_t>(set_r[2]);
            const int64_t later = again_ok ? static_cast<int64_t>(again_r[1]) : -1;
            std::string s = what + ": " + wallet::bucket_name(bucket) + " " + usd(before) + " -> " + usd(after);
            const int64_t wanted = std::min(amount, bucket == wallet::WALLET ? limit : wallet::bank_cap);
            if (after != wanted) s += " (asked " + usd(wanted) + ")";
            s += again_ok ? (later == after ? ", still " + usd(later) + " 1.5 s later" : ", but " + usd(later) + " 1.5 s later (the game changed it)")
                          : ", not read again";
            if (bucket == wallet::WALLET)
                s += "; inventory count " + (count_before >= 0 ? usd(count_before) : std::string("not read")) + " -> " +
                     (count_after >= 0 ? usd(count_after) : std::string("not read"));
            char ids[120];
            std::snprintf(ids, sizeof(ids), " [game cash %lld, bank %lld, stash %lld, total %lld]", static_cast<long long>(set_r[4]),
                          static_cast<long long>(set_r[5]), static_cast<long long>(set_r[6]), static_cast<long long>(set_r[7]));
            return finish(s + ids);
        }
        }
    }
};
inline set_job g_set;

// ---------------------------------------------------------------- every account read, and the cash slot's limit

// Read All Accounts: the four accounts one after another through the exact-set path with amount 0 (only reads), one line.
struct accounts_job {
    int step = -1; // -1 idle; 0..3 the account being read
    int slot = -1;
    int64_t got[4] = {-1, -1, -1, -1};
    uint32_t why[4] = {};
    bool busy() const { return step >= 0; }
    void start() {
        if (busy() || !g_me.have) return;
        step = 0;
        slot = -1;
        for (int i = 0; i < 4; ++i) { got[i] = -1; why[i] = 0; }
        note("Accounts: reading...");
    }
    void tick() {
        if (step < 0) return;
        if (slot < 0) {
            slot = g_ch.post(&wallet_set, {static_cast<uint64_t>(step), 0, static_cast<uint64_t>(carry_cap())});
            return;
        }
        const uint32_t st = g_ch.state(slot);
        if (st != tr::DONE && st != tr::FAILED) return;
        const uint64_t *r = g_ch.rets(slot);
        why[step] = st == tr::DONE ? static_cast<uint32_t>(r[0]) : wallet::BAD_REQUEST;
        got[step] = st == tr::DONE && r[0] == wallet::OK ? static_cast<int64_t>(r[1]) : -1;
        g_ch.free(slot);
        slot = -1;
        if (++step < 4) return;
        step = -1;
        std::string s = "Accounts:";
        for (uint32_t b = 0; b < 4; ++b) {
            s += std::string(b ? "," : "") + " " + wallet::bucket_name(b) + " ";
            s += got[b] >= 0 ? set_job::usd(got[b]) : why[b] == wallet::NO_CASH_ITEM ? std::string("$0 (no cash item)")
                                                                                     : std::string("not read (") + wallet::text(why[b]) + ")";
        }
        note(s + "; carry limit " + set_job::usd(carry_cap()));
    }
};
inline accounts_job g_accounts;

// Read Cash Slot Limit: the cash item's default slot as the scripts find one, then that slot's maximum for cash.
struct slot_limit_job {
    int step = 0; // 0 idle, 1 default slot, 2 its maximum
    int slot = -1;
    uint32_t cash_slot = 0;
    bool busy() const { return step != 0; }
    void start() {
        if (busy()) return;
        step = 1;
        slot = -1;
        note("Cash slot limit: asking the game...");
    }
    void tick() {
        if (!step) return;
        if (slot < 0) {
            slot = step == 1 ? g_ch.post(find("_GET_DEFAULT_ITEM_SLOT_INFO"), {currency_cash, root_holder, 0})
                             : g_ch.post(find("_GET_ITEM_SLOT_MAX_COUNT"), {currency_cash, cash_slot, 0});
            if (slot < 0 && !find(step == 1 ? "_GET_DEFAULT_ITEM_SLOT_INFO" : "_GET_ITEM_SLOT_MAX_COUNT")) { step = 0; note("Cash slot limit: not in this build's natives"); }
            return;
        }
        const uint32_t st = g_ch.state(slot);
        if (st != tr::DONE && st != tr::FAILED) return;
        const uint64_t r0 = g_ch.rets(slot)[0];
        g_ch.free(slot);
        slot = -1;
        char ids[64];
        if (step == 1) {
            cash_slot = static_cast<uint32_t>(r0);
            if (st != tr::DONE || cash_slot == 0 || cash_slot == no_slot) {
                step = 0;
                g_slot_limit = -2;
                std::snprintf(ids, sizeof(ids), " [slot %08X]", cash_slot);
                note(std::string("Cash slot limit: the game has no default slot for cash") + ids);
                return;
            }
            step = 2;
            return;
        }
        step = 0;
        const int32_t max = static_cast<int32_t>(r0);
        std::snprintf(ids, sizeof(ids), " [slot %08X, maximum %d]", cash_slot, max);
        if (st != tr::DONE || max <= 0) {
            g_slot_limit = -2;
            note(std::string("Cash slot limit: the game gave no limit for it") + ids);
            return;
        }
        g_slot_limit = max;
        note("Cash slot limit: the game says " + set_job::usd(max) + " (Use It sets your carry limit to it)" + ids);
    }
};
inline slot_limit_job g_slot_read;

// ---------------------------------------------------------------- settings

// The game adds cash $250,000 a run (its playercash body), so the amounts are whole runs.
inline constexpr int64_t amounts[] = {250000, 500000, 1000000, 2500000, 5000000};
inline int g_amount = 0; // $250,000
inline int g_pile_amount = 5000, g_piles = 5;
inline int g_bag_amount = 50000;
inline int g_goods_count = 1;
// Set Cash To: the amount picked from these (carried cash stops at the Carry Limit).
inline constexpr int64_t exact_amounts[] = {1, 100, 500, 1000, 2500, 5000, 10000, 15000, 20000, 50000, 100000, 250000,
                                            1000000, 10000000, 100000000, 999999999};
inline int g_exact = 8; // $20,000
// Custom (the list's last entry): an amount of your own, in $100 steps (hold left/right) or $1 with the fine row.
inline int g_custom_hundreds = 50; // $5,000
inline int g_custom_units = 0;

inline std::vector<std::string> amount_names() {
    std::vector<std::string> v;
    for (int64_t a : amounts) {
        char b[32];
        std::snprintf(b, sizeof(b), "$%lld", static_cast<long long>(a));
        v.push_back(b);
    }
    return v;
}
inline item header(const char *t) { return button(std::string("~ ") + t + " ~", "", {}, false); }
inline item status_row() { return button("Status: " + (g_note.empty() ? std::string("-") : g_note), "The last result (also in the log).", {}, false); }

// ---------------------------------------------------------------- pages

inline void page_money(std::vector<item> &v, bool p, bool x) {
    v.push_back(status_row());
    const int64_t cap = carry_cap();
    const std::string lim = set_job::usd(cap);
    // Add Money (2026-12-08): the cheat adds $250,000 a run, as far as the save's carry limit and the bank's room go (the
    // game's own body works the limit out). With Experimental on, the carried cash is set to the Carry Limit below through
    // the game's own inventory code instead (Set Cash To's path), which works from any balance.
    v.push_back(button("Add Money (Limit " + lim + ")",
                       x ? "Fills the cash you carry up to your carry limit (" + lim + ", the Carry Limit row) through the game's own "
                           "inventory code, and reads your balance before and after. You need some cash already."
                         : "Adds cash with the game's own money code ($250,000 a run, as far as the game lets your save carry, the "
                           "rest to the bank if it has room); the balance is read before and after. Experimental fills to your Carry "
                           "Limit (" + lim + ") from any balance instead.",
                       [x] {
                           if (x) g_set.start(wallet::WALLET, carry_cap(), "Add Money");
                           else g_give.start(currency_cash, static_cast<int32_t>(cheat_cash), 1, "Add Money");
                       },
                       p && !g_give.busy() && !g_set.busy()));
    // The carry limit: the game raises it as the story goes on and no native returns it (see the top of this file).
    v.push_back(islider("Carry Limit ($1,000s)", "The most cash your save lets you carry, now " + lim + ": $20,000 early in the "
                        "story, more later. Add Money and Set Cash To fill up to it. Set it to your save's limit: above it the game's "
                        "shops may refuse your cash. Saved in vimenu.ini (CarryLimit).",
                        &g_carry_k, 5, 100000, 5, [] { g_carry = static_cast<int64_t>(g_carry_k) * 1000; save_carry(); }));
    v.push_back(button("Read Cash Slot Limit", "Asks the game for the cash slot's maximum (its default slot for cash, then that "
                       "slot's limit) and shows it; Use It makes it your Carry Limit. Not checked in game yet: whether it follows "
                       "the story is unknown." + std::string(vm::exp_note),
                       [] { g_slot_read.start(); }, x && !g_slot_read.busy()));
    if (g_slot_limit > 0) {
        const int64_t got = g_slot_limit;
        v.push_back(button("Use " + set_job::usd(got) + " As Carry Limit", "Sets your Carry Limit to what the game's cash slot said.",
                           [got] { g_carry = got; g_carry_k = static_cast<int>(got / 1000); save_carry(); note("Carry limit set to " + set_job::usd(got) + " (read from the game's cash slot)"); },
                           got != cap));
    }
    // Exact amounts (ported from Kerosene, MIT; vi_wallet.hpp): the game's own inventory code, no money cheat.
    {
        std::vector<std::string> names;
        for (int64_t a : exact_amounts) names.push_back(set_job::usd(a));
        names.push_back("Custom");
        v.push_back(list("Exact Amount", "The amount the rows below set. Custom: your own amount with the two rows under it.", &g_exact, names));
        const bool custom = g_exact >= static_cast<int>(sizeof(exact_amounts) / sizeof(exact_amounts[0]));
        if (custom) {
            v.push_back(islider("Custom Amount ($100s)", "Your amount in hundreds: 50 is $5,000, 200 is $20,000 (hold to move fast).",
                                &g_custom_hundreds, 0, 10000000, 1));
            v.push_back(islider("Custom Amount (+$1s)", "Adds 0-99 dollars to the amount above.", &g_custom_units, 0, 99, 1));
        }
        const int64_t a = custom ? std::max<int64_t>(1, static_cast<int64_t>(g_custom_hundreds) * 100 + g_custom_units) : exact_amounts[g_exact];
        const bool can = p && x && !g_set.busy() && !g_give.busy();
        const std::string carry = a > cap ? lim + " (Your Limit)" : set_job::usd(a);
        v.push_back(button("Set Cash To " + carry, "Makes the cash you carry exactly this much (at most your carry limit, " + lim +
                           "), through the game's own inventory code; the balance is read before and after and logged. You need some cash "
                           "already (an empty wallet has no cash item to set)." + std::string(vm::exp_note),
                           [a] { g_set.start(wallet::WALLET, a, "Set Cash To"); }, can));
        v.push_back(button("Set Bank To " + set_job::usd(a), "Makes your bank balance exactly this much (other bank stacks are lowered if "
                           "needed), read before and after and logged." + std::string(vm::exp_note),
                           [a] { g_set.start(wallet::BANK, a, "Set Bank To"); }, can));
        v.push_back(button("Set Stash To " + set_job::usd(a), "Makes your cash stash exactly this much, read before and after and "
                           "logged." + std::string(vm::exp_note), [a] { g_set.start(wallet::STASH, a, "Set Stash To"); }, can));
        v.push_back(button("Set Savings To " + set_job::usd(a), "Makes your phone savings exactly this much (the bank total counts it "
                           "too), read before and after and logged. Not checked in game yet; the game limits savings early in the "
                           "story, and above that it may refuse to spend it. You need some savings already." + std::string(vm::exp_note),
                           [a] { g_set.start(wallet::SAVINGS, a, "Set Savings To"); }, can));
    }
    // The game takes cash only through priced purchase recipes (e.g. the phone shop: 0x947D998BD81F7AC1.ysc.cs func_202000
    // checks the price, then shared func_96D5F5 -> func_96D917 hands the recipe all cash stacks of the container); no
    // script function found takes an amount of your choice away, so this stays off (2026-12-08).
    v.push_back(button("Remove Money", "Takes cash away from what you carry. Not yet: the game takes cash only through its priced "
                       "purchases, and no way to take an amount of your choice was found.", {}, false));
    v.push_back(button("Read Balance", "Reads the cash item's count in your inventory (no change made).",
                       [] { g_give.start(currency_cash, 0, 0, "Balance"); }, p && !g_give.busy()));
    v.push_back(button("Read All Accounts", "Reads cash, bank, stash and phone savings through the game's own inventory code (no "
                       "change made); one line in Status and the log." + std::string(vm::exp_note),
                       [] { g_accounts.start(); }, p && x && !g_accounts.busy() && !g_set.busy()));
    // Drugs & Contraband once an item key is known (goods_list has only the cash wad yet, which Add Money gives).
    if constexpr (sizeof(goods_list) / sizeof(goods_list[0]) > 1)
        v.push_back(sub("Drugs & Contraband", "The game's drug and contraband items, given to you.", P_ITEMS));
    // Spawn Pickups (cash piles, a money bag) had only greyed rows: one line here instead (its page stays registered).
    v.push_back(button("Pickups, Drop & Sell: Need A Larp Update", "Cash piles, a money bag, and dropping or selling items: "
                       "world items (VI_CREATE_WORLD_ITEM_ASYNC) or a script transaction, " + std::string(larp_update) + ". The "
                       "game adds cash only through its own money code: Add Money above.", {}, false));
}

inline void page_pickups(std::vector<item> &v, bool p, bool x) {
    v.push_back(status_row());
    v.push_back(header("Cash Piles"));
    v.push_back(islider("Cash Per Pile", "Dollars in each pile.", &g_pile_amount, 100, 100000, 100));
    v.push_back(islider("Piles", "How many piles around you.", &g_piles, 1, 20, 1));
    v.push_back(button("Spawn Cash Piles", "The game adds cash only in $250,000 runs of its own cheat (Add Money), and drops none: "
                       "world items (VI_CREATE_WORLD_ITEM_ASYNC) " + std::string(larp_update) + ".", {}, false));
    v.push_back(button("Drop Piles On The Ground", std::string("World items (VI_CREATE_WORLD_ITEM_ASYNC): ") + larp_update + ".", {}, false));
    v.push_back(header("Money Bag"));
    v.push_back(islider("Money In The Bag", "Dollars in the bag.", &g_bag_amount, 1000, 1000000, 1000));
    v.push_back(button("Spawn Money Bag", "The game adds cash only in $250,000 runs of its own cheat (Add Money), and drops none: "
                       "world items (VI_CREATE_WORLD_ITEM_ASYNC) " + std::string(larp_update) + ".", {}, false));
    v.push_back(button("Drop The Bag On The Ground", std::string("World items (VI_CREATE_WORLD_ITEM_ASYNC): ") + larp_update + ".", {}, false));
    v.push_back(sub("Drugs & Contraband", "The game's drug and contraband items, given to you.", P_ITEMS));
}

inline void page_items(std::vector<item> &v, bool p, bool x) {
    v.push_back(status_row());
    v.push_back(islider("Count", "How many of the item.", &g_goods_count, 1, 50, 1));
    for (const auto &g : goods_list) {
        if (g.key == currency_cash) continue;
        const uint32_t key = g.key;
        const char *label = g.label;
        v.push_back(button(label, std::string(g.what) + ". Given into your inventory; the count is read before and after." + vm::exp_note,
                           [key, label] { g_give.start(key, g_goods_count, 1, label); }, p && x && !g_give.busy()));
    }
    if constexpr (sizeof(goods_list) / sizeof(goods_list[0]) <= 1)
        v.push_back(button("No Item Keys Known Yet", "No drug or contraband item key was found in the scripts (loot and trunk "
                           "transactions take them from parameters). Rows appear here once they are found.", {}, false));
    v.push_back(button("Drop & Sell: Need A Larp Update", std::string("Dropping is a world item (VI_CREATE_WORLD_ITEM_ASYNC); the "
                       "game sells through a script inventory transaction (reason 'sell', shared.ysc.cs func_706617), no native: ") +
                       larp_update + ".", {}, false));
}

// ---------------------------------------------------------------- registration

inline bool reg_pages = [] {
    vm::register_page(P_MONEY, "Money", page_money);
    vm::register_page(P_PICKUPS, "Spawn Pickups", page_pickups);
    vm::register_page(P_ITEMS, "Drugs & Contraband", page_items);
    return true;
}();
inline bool reg_main = vm::register_main([](std::vector<item> &v, bool, bool) {
    v.push_back(sub("Money", "Add Money, set your cash, bank, stash or phone savings exactly, your carry limit and balances.", P_MONEY));
});
inline bool reg_tick = vm::register_tick([] { g_give.tick(); g_set.tick(); g_accounts.tick(); g_slot_read.tick(); });

} // namespace vx::vi::money
