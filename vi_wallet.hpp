// VI Menu: story cash set exactly (Money > Set Cash To / Set Bank To / Set Stash To), through the game's own inventory
// code: the player's cash item found the way the game's own balance getters find it, then its one number written.
// Run by vimenu.asi on the game's script thread (asi/vimenu_asi.cpp run_wallet); the Money page only posts the request.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Ported from Kerosene (github.com/ACDevkit/Kerosene, MIT; src/wallet.cpp), which credits KillianG/gta6-mod-sdk
// (src/game/wallet.cpp, MIT: the walk, the item checks, the HUD call) and letilav0/VISE (plugins/vise-menu/src/
// scarlett_runtime.cpp set_cash_bucket, MIT: the same item and RVAs, the bucket hashes). Same game image as ours.
//
// What the game does (checked in the Ghidra C export of this exe, a Ghidra C export):
// - FUN_140b7c9e0 (the wallet getter): ped = FUN_1450ab0d0(*(u32 *)(DAT_14ab56e38 + 0x9c)); if
//   func_140129270(*(u32 *)(ped + 0xc), *(u64 *)(ped + 0x10)) and def = FUN_143338d40(0x96f2de61), then
//   FUN_142eb7360(ped, def, &cb) with cb's invoke FUN_142ecb9f0, copy 0x1408d04c0, destroy 0x140004380 at +0x50/+0x58/
//   +0x60 from its payload (the stack slots puStack_80 / pcStack_30 / puStack_28 / pcStack_20).
// - FUN_142ecb9f0 (the getter's callback): item = FUN_142eb6ca0(*(u64 *)(elem + 8), *(u16 *)(elem + 0x10), 0x7c407083,
//   variant); its count is *(i64 *)(item + 0x18). FUN_142eb6ca0 matches *(u32 *)(*(item + 0x38) + 8) against the type.
// - Containers: wallet 0x96F2DE61 (FUN_140b7c9e0), stash 0xA1768710 (FUN_140b7c990); bank 0x545AA73A, but the bank
//   getter FUN_140b7c910 adds 0x3CC9BCDC's cash too (FUN_140b1ef00 twice): that part is in no bank stack and is left as
//   it is. FUN_140b7ca30 is the total; FUN_140b7ca60(total, cash, stash, bank) the HUD's "wallet updated" message (the
//   game's own handler FUN_140b7c840 calls the four getters, then it).
// Carried cash has a limit the game raises as the story goes on ($20,000 early on); the page passes the limit to use (the
// request's third cell, vimenu.ini CarryLimit), $20,000 when it does not. Kerosene's cap for the bank is $999,999,999.
// Phone savings: the bank getter's second container (0x3CC9BCDC above), a currency container of its own whose cash the
// bank total counts; set through the same walk and checks as the others (Experimental, not seen in game yet).
#pragma once
#include <windows.h>
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include "vi_title.hpp"

namespace vx::vi::wallet {

enum bucket : uint32_t { WALLET = 0, BANK = 1, STASH = 2, SAVINGS = 3 };
// What a request ended with (ret[0]).
enum result : uint32_t { OK = 0, UNSUPPORTED = 1, NO_PLAYER = 2, NOT_READY = 3, NO_CASH_ITEM = 4, INVALID = 5, FAULTED = 6, BAD_REQUEST = 7,
                         NO_ACCOUNT = 8 };
inline const char *text(uint32_t r) {
    switch (r) {
    case OK: return "ok";
    case UNSUPPORTED: return "not available on this game image";
    case NO_PLAYER: return "no player character right now";
    case NOT_READY: return "the inventory is not ready yet";
    case NO_CASH_ITEM: return "no cash item in that place (it may be empty at $0): get some money any normal way first";
    case INVALID: return "that amount cannot be applied (it has to leave at least $1), or a cash item failed its checks";
    case FAULTED: return "the game code faulted; exact cash is off until the game restarts";
    case BAD_REQUEST: return "bad request";
    case NO_ACCOUNT: return "the game has no such account for this character";
    }
    return "?";
}
constexpr int64_t wallet_cap = 20000;     // carried cash: the game's limit early in the story (used when no limit is given)
constexpr int64_t bank_cap = 999999999;   // bank and stash: Kerosene's (VISE's) cap
constexpr uint32_t currency_cash = 0x7C407083u;
constexpr uint32_t bucket_hash[4] = {0x96F2DE61u, 0x545AA73Au, 0xA1768710u, 0x3CC9BCDCu};
inline const char *bucket_name(uint32_t b) { return b == WALLET ? "cash" : b == BANK ? "bank" : b == STASH ? "stash" : "savings"; }

// RVAs (game image 1.0.2.1) and the first 12 bytes of each function used, as the image file has them.
constexpr uint32_t info_rva = 0x0AB56E38u;            // the local player's info; +0x9C its ped handle
constexpr uint32_t ped_handle_off = 0x9C;
constexpr uint32_t entity_from_handle_rva = 0x050AB0D0u;
constexpr uint32_t bank_rva = 0x00B7C910u, stash_rva = 0x00B7C990u, cash_rva = 0x00B7C9E0u, total_rva = 0x00B7CA30u;
constexpr uint32_t ready_rva = 0x00129270u;
constexpr uint32_t currency_def_rva = 0x03338D40u;
constexpr uint32_t for_each_rva = 0x02EB7360u;
constexpr uint32_t item_lookup_rva = 0x02EB6CA0u;
constexpr uint32_t copy16_rva = 0x008D04C0u, noop_rva = 0x00004380u;
constexpr uint32_t hud_rva = 0x00B7CA60u;
constexpr uint64_t qty_off = 0x18, def_off = 0x38, def_hash_off = 0x08;

struct sig { uint32_t rva; uint8_t b[12]; };
inline constexpr sig sigs[] = {
    {hud_rva, {0x48, 0x83, 0xEC, 0x48, 0x48, 0x8D, 0x44, 0x24, 0x40, 0x4C, 0x8D, 0x5C}},
    {bank_rva, {0x48, 0x83, 0xEC, 0x28, 0x48, 0x8B, 0x05, 0x1D, 0xA5, 0xFD, 0x09, 0x48}},
    {stash_rva, {0x48, 0x83, 0xEC, 0x28, 0x48, 0x8B, 0x05, 0x9D, 0xA4, 0xFD, 0x09, 0x48}},
    {cash_rva, {0x48, 0x83, 0xEC, 0x28, 0x48, 0x8B, 0x05, 0x4D, 0xA4, 0xFD, 0x09, 0x48}},
    {total_rva, {0x48, 0x83, 0xEC, 0x28, 0x48, 0x8B, 0x05, 0xFD, 0xA3, 0xFD, 0x09, 0x48}},
    {ready_rva, {0x48, 0x89, 0xD0, 0x48, 0x85, 0xD2, 0x74, 0x0A, 0x89, 0xCA, 0x48, 0x89}},
    {currency_def_rva, {0x56, 0x48, 0x8B, 0x05, 0x58, 0xE8, 0x87, 0x07, 0x48, 0x85, 0xC0, 0x74}},
    {for_each_rva, {0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x81, 0xEC, 0xF8, 0x00, 0x00, 0x00}},
    {item_lookup_rva, {0x56, 0x57, 0x66, 0x85, 0xD2, 0x74, 0x6D, 0x0F, 0xB7, 0xD2, 0xC1, 0xE2}},
    {copy16_rva, {0x48, 0x85, 0xC9, 0x74, 0x08, 0xC5, 0xF8, 0x10, 0x02, 0xC5, 0xF8, 0x11}},
    {noop_rva, {0xC3, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC}},
    {entity_from_handle_rva, {0x48, 0x83, 0xEC, 0x28, 0xE8, 0x17, 0x00, 0x00, 0x00, 0x48, 0x85, 0xC0}},
};

using balance_fn = int64_t(__fastcall *)();
using ready_fn = uint32_t(__fastcall *)(uint32_t id, uint64_t storage);
using currency_def_fn = void *(__fastcall *)(uint32_t hash);
using for_each_fn = void(__fastcall *)(uint64_t owner, void *definition, void *callback);
using item_lookup_fn = uint64_t(__fastcall *)(uint64_t items, uint16_t count, uint32_t type, uint32_t variant);
using hud_fn = void(__fastcall *)(int64_t total, int64_t cash, int64_t stash, int64_t bank);
using entity_fn = uint64_t(__fastcall *)(uint32_t handle);

// The game's in-place callback object: payload at +0, then invoke / copy / destroy (see above).
#pragma warning(push)
#pragma warning(disable : 4324) // padded to its 16-byte alignment, as the game's is
struct alignas(16) callback {
    void *payload[10];
    void *invoke;
    void *copy;
    void *destroy;
};
static_assert(offsetof(callback, invoke) == 0x50, "callback layout");
static_assert(offsetof(callback, destroy) == 0x60, "callback layout");
#pragma warning(pop)

struct scan_t {
    item_lookup_fn lookup;
    uint32_t count;
    uint64_t items[8];
};

inline bool g_faulted = false;

// The image's base when every function used starts with its recorded bytes; else 0 with `why` (and `bad` the RVA).
inline uint64_t check(const char **why, uint32_t *bad) {
    const uint64_t b = title::base(why);
    if (!b) return 0;
    for (const sig &s : sigs)
        if (!title::code_is(b, s.rva, s.b, sizeof(s.b))) {
            *bad = s.rva;
            *why = "the game's code at an RVA the cash path uses is not the bytes 1.0.2.1 has there";
            return 0;
        }
    return b;
}

// ---- guarded calls into the game: plain data only in these (SEH rules).
inline bool guarded_balance(uint64_t b, uint32_t rva, int64_t *out) {
    __try {
        *out = reinterpret_cast<balance_fn>(b + rva)();
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
inline bool guarded_hud(uint64_t b, int64_t total, int64_t cash, int64_t stash, int64_t bank) {
    __try {
        reinterpret_cast<hud_fn>(b + hud_rva)(total, cash, stash, bank);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
// 1 found, 0 no player, -1 fault.
inline int guarded_ped(uint64_t b, uint64_t *out) {
    *out = 0;
    __try {
        const uint64_t info = *reinterpret_cast<const uint64_t *>(b + info_rva);
        if (!info) return 0;
        const uint32_t handle = *reinterpret_cast<const uint32_t *>(info + ped_handle_off);
        if (!handle) return 0;
        *out = reinterpret_cast<entity_fn>(b + entity_from_handle_rva)(handle);
        return *out != 0 ? 1 : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        *out = 0;
        return -1;
    }
}
// The game's invoke(payload, element, variant): keeps every cash item of the element's list (as FUN_142ecb9f0 sums them).
inline uint32_t __fastcall collect_item(void *payload, uint64_t element, uint32_t variant) {
    scan_t *scan = *static_cast<scan_t **>(payload);
    const uint64_t list = *reinterpret_cast<const uint64_t *>(element + 0x08);
    const uint16_t count = *reinterpret_cast<const uint16_t *>(element + 0x10);
    const uint64_t item = scan->lookup(list, count, currency_cash, variant);
    if (item && scan->count < 8) scan->items[scan->count++] = item;
    return 1;
}
// 0 ok, 1 inventory not ready, 2 container unknown, 3 fault.
inline int guarded_collect(uint64_t b, uint64_t ped, uint32_t container, scan_t *scan) {
    __try {
        const uint32_t id = *reinterpret_cast<const uint32_t *>(ped + 0x0C);
        const uint64_t storage = *reinterpret_cast<const uint64_t *>(ped + 0x10);
        if (!reinterpret_cast<ready_fn>(b + ready_rva)(id, storage)) return 1;
        void *def = reinterpret_cast<currency_def_fn>(b + currency_def_rva)(container);
        if (!def) return 2;
        callback cb{};
        cb.payload[0] = scan;
        cb.invoke = reinterpret_cast<void *>(&collect_item);
        cb.copy = reinterpret_cast<void *>(b + copy16_rva);
        cb.destroy = reinterpret_cast<void *>(b + noop_rva);
        reinterpret_cast<for_each_fn>(b + for_each_rva)(ped, def, &cb);
        return 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 3;
    }
}

// What one request did: the game's getters before and after (cash, bank, stash, total), the stacks, a log line.
struct outcome {
    uint32_t result = UNSUPPORTED;
    int64_t before = -1, after = -1; // the bucket as the game's getter reports it (stash: its first stack; savings: its stacks)
    int64_t cash = -1, bank = -1, stash = -1, total = -1;
    uint32_t stacks = 0;
    char line[400] = {};
};

inline void balances(uint64_t b, outcome &o) {
    if (!guarded_balance(b, cash_rva, &o.cash) || !guarded_balance(b, bank_rva, &o.bank) || !guarded_balance(b, stash_rva, &o.stash) ||
        !guarded_balance(b, total_rva, &o.total)) {
        g_faulted = true;
        o.result = FAULTED;
    }
}

// Sets bucket `bk` to exactly `v` (v >= 1; carried cash at most `cap`, the limit the page gives), or with v == 0 only reads.
inline outcome apply(uint32_t bk, int64_t v, int64_t cap = wallet_cap) {
    outcome o;
    if (cap < 1) cap = wallet_cap;
    if (bk > SAVINGS || v < 0) { o.result = BAD_REQUEST; std::snprintf(o.line, sizeof(o.line), "bad request (bucket %u, amount %lld)", bk, static_cast<long long>(v)); return o; }
    if (g_faulted) { o.result = FAULTED; std::snprintf(o.line, sizeof(o.line), "%s", text(FAULTED)); return o; }
    const char *why = nullptr;
    uint32_t bad = 0;
    const uint64_t b = check(&why, &bad);
    if (!b) {
        o.result = UNSUPPORTED;
        if (bad) std::snprintf(o.line, sizeof(o.line), "not available: %s (image+0x%08X)", why, bad);
        else std::snprintf(o.line, sizeof(o.line), "not available: %s", why);
        return o;
    }
    uint64_t ped = 0;
    const int found = guarded_ped(b, &ped);
    if (found < 0) { g_faulted = true; o.result = FAULTED; std::snprintf(o.line, sizeof(o.line), "the player lookup faulted; off for this session"); return o; }
    if (!found) { o.result = NO_PLAYER; std::snprintf(o.line, sizeof(o.line), "%s", text(NO_PLAYER)); return o; }
    scan_t scan{};
    scan.lookup = reinterpret_cast<item_lookup_fn>(b + item_lookup_rva);
    const int walked = guarded_collect(b, ped, bucket_hash[bk], &scan);
    if (walked == 3) { g_faulted = true; o.result = FAULTED; std::snprintf(o.line, sizeof(o.line), "the inventory walk faulted; off for this session"); return o; }
    if (walked == 2) { o.result = NO_ACCOUNT; std::snprintf(o.line, sizeof(o.line), "%s: %s (container %08X)", bucket_name(bk), text(NO_ACCOUNT), bucket_hash[bk]); return o; }
    if (walked != 0) { o.result = NOT_READY; std::snprintf(o.line, sizeof(o.line), "%s", text(NOT_READY)); return o; }
    o.stacks = scan.count;
    balances(b, o);
    if (o.result == FAULTED) { std::snprintf(o.line, sizeof(o.line), "a balance getter faulted; off for this session"); return o; }
    if (scan.count == 0) { o.result = NO_CASH_ITEM; std::snprintf(o.line, sizeof(o.line), "%s: %s", bucket_name(bk), text(NO_CASH_ITEM)); return o; }

    // Every stack must be what we think it is before a byte is written.
    int64_t q[8] = {};
    for (uint32_t k = 0; k < scan.count; ++k) {
        uint64_t def = 0;
        uint32_t type = 0;
        if (!title::peek(scan.items[k] + def_off, &def, 8) || !def || !title::peek(def + def_hash_off, &type, 4) || type != currency_cash ||
            !title::peek(scan.items[k] + qty_off, &q[k], 8) || q[k] < 0 || q[k] > 1000000000000LL) {
            o.result = INVALID;
            std::snprintf(o.line, sizeof(o.line), "blocked: a %s cash item failed its checks (type %08X)", bucket_name(bk), type);
            return o;
        }
    }
    int64_t sum = 0;
    for (uint32_t k = 0; k < scan.count; ++k) sum += q[k];
    // What the bucket holds now as the game counts it: its getter for cash and bank (bank also counts 0x3CC9BCDC's cash,
    // which is in no stack here: left alone), the first stack for the stash, every stack for savings (no getter of its own).
    const int64_t now = bk == WALLET ? o.cash : bk == BANK ? o.bank : bk == STASH ? q[0] : sum;
    o.before = now;
    if (v == 0) {
        o.after = now;
        o.result = OK;
        std::snprintf(o.line, sizeof(o.line), "%s read: %lld in %u stack(s); game cash %lld bank %lld stash %lld total %lld", bucket_name(bk),
                      static_cast<long long>(now), scan.count, static_cast<long long>(o.cash), static_cast<long long>(o.bank),
                      static_cast<long long>(o.stash), static_cast<long long>(o.total));
        return o;
    }
    const int64_t target = std::min(v, bk == WALLET ? cap : bank_cap);
    // Change the first stack by the difference. Bank / stash going down: the other stacks are lowered too (each keeps at
    // least 1) so the total is the amount.
    int64_t nq[8] = {};
    for (uint32_t k = 0; k < scan.count; ++k) nq[k] = q[k];
    const int64_t delta = target - now;
    if (delta >= 0 || bk == WALLET) {
        nq[0] = q[0] + delta;
        if (nq[0] < 1) { o.result = INVALID; std::snprintf(o.line, sizeof(o.line), "%s: %s", bucket_name(bk), text(INVALID)); return o; }
    } else {
        int64_t cut = -delta;
        for (int k = static_cast<int>(scan.count) - 1; k >= 0 && cut > 0; --k) {
            const int64_t take = std::min(nq[k] - 1, cut);
            if (take > 0) { nq[k] -= take; cut -= take; }
        }
        if (cut > 0) { o.result = INVALID; std::snprintf(o.line, sizeof(o.line), "%s: %s", bucket_name(bk), text(INVALID)); return o; }
    }
    for (uint32_t k = 0; k < scan.count; ++k) {
        if (nq[k] == q[k]) continue;
        if (!title::poke(scan.items[k] + qty_off, &nq[k], 8)) {
            g_faulted = true;
            o.result = FAULTED;
            std::snprintf(o.line, sizeof(o.line), "the %s write failed; off for this session", bucket_name(bk));
            return o;
        }
    }
    // Read back: the game's own getters again, and each stack.
    outcome r;
    balances(b, r);
    o.cash = r.cash; o.bank = r.bank; o.stash = r.stash; o.total = r.total;
    int64_t first = -1, all = 0;
    title::peek(scan.items[0] + qty_off, &first, 8);
    for (uint32_t k = 0; k < scan.count; ++k) {
        int64_t sq = 0;
        if (title::peek(scan.items[k] + qty_off, &sq, 8)) all += sq;
    }
    o.after = bk == WALLET ? o.cash : bk == BANK ? o.bank : bk == STASH ? first : all;
    // The HUD's "wallet updated" message only for carried cash (Kerosene: after a bank change the screens showed about
    // double while the getters read it right, so the bank is left to the game).
    const bool hud = r.result != FAULTED && bk == WALLET && guarded_hud(b, o.total, o.cash, o.stash, o.bank);
    char stacks[96] = {};
    size_t at = 0;
    for (uint32_t k = 0; k < scan.count && at < sizeof(stacks) - 24; ++k) {
        int64_t sq = -1;
        title::peek(scan.items[k] + qty_off, &sq, 8);
        at += static_cast<size_t>(std::snprintf(stacks + at, sizeof(stacks) - at, "%s%lld", k ? "," : "", static_cast<long long>(sq)));
    }
    o.result = r.result == FAULTED ? FAULTED : OK;
    std::snprintf(o.line, sizeof(o.line),
                  "%s set %lld: %lld -> %lld (%u stack(s) [%s], first stack %lld -> %lld); game cash %lld bank %lld stash %lld total %lld; "
                  "HUD message %s%s",
                  bucket_name(bk), static_cast<long long>(target), static_cast<long long>(o.before), static_cast<long long>(o.after),
                  scan.count, stacks, static_cast<long long>(q[0]), static_cast<long long>(nq[0]), static_cast<long long>(o.cash),
                  static_cast<long long>(o.bank), static_cast<long long>(o.stash), static_cast<long long>(o.total), hud ? "posted" : "not posted",
                  o.after == target ? "" : " (the game reports another amount than the one written)");
    return o;
}

} // namespace vx::vi::wallet
