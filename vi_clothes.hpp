// VI Menu: the Clothing picker (Player Related Options > Player Appearance > Clothing), like vMenu's MP Ped
// Customization: the game's clothing slots (hats, glasses, tops, jackets, pants, shoes...), in each the pieces the game
// has for the character you are now, a colour filter and a version choice; pressing a piece puts it on at once.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Where it comes from (build b99f876b; decompiled scripts, "Vm.Native(hash, rva, rets, args...)"):
// - The pieces: vi_clothing_data.hpp, the 11171 item keys of the game's appearance tint database with their swatch
//   colour (tools/gen_clothing_catalog.py). Game-derived, so kept out of the public repo: without it the picker says so.
// - What fits you: _0x8822848B713C385E(ped (2), item) -> the item's variant for the ped's model, 0 when the model has
//   none (handler 0x143E86040: entity -> model id -> per-model table -> find(item) -> +8, else 0). The game's own
//   use (native.ysc.cs func_02BB39, line 104661) builds the wear key from it: func_02151F(key, item, that variant).
// - Its slot: _0xDD880D8F2B9452E2(item) -> slot hash (joaat of the plural noun: hats, shirts, pants...), asked only for
//   pieces that fit. Scripts compare it with 0x768BC00A, masks 0x7505EF42 and bras 0xA997270C and pass it to
//   _0xE046A2B252AF148F (take a slot off), as Take Off does.
// - Wearing: vi_self.hpp look_job.add_key: your full look captured, _0x702229C7017811F7(req, item | variant << 32)
//   (add or replace the piece in its slot), then finalize and apply through larp's look wrappers (0xFFFFFF05/06).
//   One "vimenu: clothing: ..." line per wear says what was called and what came back.
// Both reads are plain natives (no Task, nothing allocated). They run once per ped model, 16 a tick (about 30 s for
// the 11171 keys), only while the Clothing page asked for it, and the answer is kept in VIMenu-Clothing.ini next to the
// menu, so the next time it is instant. The variant list (_0x8A7A172421D89484(0, item)) is NOT called: it returns a
// script array the menu cannot read, made in the calling script's heap (the kind of call that crashed the game's
// allocator before); the version choice is "Made For You" (the variant above) or "Base" (joaat("base")).
#pragma once
#include <windows.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <string>
#include <vector>
#include "vi_self.hpp"
#if __has_include("vi_clothing_data.hpp")
#include "vi_clothing_data.hpp"
#define VI_HAVE_CLOTHING_DATA 1
#else
#define VI_HAVE_CLOTHING_DATA 0
namespace vx::vi::clothing_data {
struct piece { uint32_t key; uint32_t swatch; uint8_t colour; };
inline constexpr const char *colours[] = {"none"};
inline constexpr piece pieces[] = {{0, 0, 0}};
inline constexpr size_t piece_count = 0;
} // namespace vx::vi::clothing_data
#endif

namespace vx::vi::self {

namespace cd = vx::vi::clothing_data;

constexpr int P_WEAR_SLOT = 134; // vi_self.hpp's appearance pages are 130-139

inline constexpr nat::native wear_fit_of = {"_0x8822848B713C385E (item variant for the ped's model)", 0x8822848B713C385Eull, 0x03E86040u, 3, 1,
                                            "scripts: (ped (2), item) -> variant, 0 if the model has none"};
inline constexpr nat::native wear_slot_of = {"_0xDD880D8F2B9452E2 (item slot)", 0xDD880D8F2B9452E2ull, 0x03E862D0u, 1, 1, "scripts: (item) -> slot hash"};
constexpr uint32_t wear_base_variant = 0x44E21C90u; // joaat("base"), func_02151F's fallback
// 2: every piece is listed. _0x8822848B713C385E answers only for pieces the model has loaded (5 of 11171 for Jason,
// 2026-12-08: the page showed what he wore and nothing else); a piece it does not know is listed with the base
// variant. Caches from scan 1 (made-for-you pieces only) are read again.
constexpr int wear_scan_version = 2;

// Slot names (joaat of the noun, checked; Sunglasses and Underwear are the menu's names for two that did not crack).
// Cracked 2026-12-08: haircolor 0x83BC550A (79 colours: hair styles carry no colour of their own), beardcolor 0x435C1AA9,
// boots, socks, gloves, piercings, rings. Beards (slot 0x44D2709F) are not in the catalog (it comes from the tint database);
// wear_beards below lists them.
struct wear_slot_name { uint32_t hash; const char *label; };
inline constexpr wear_slot_name wear_slot_names[] = {
    {0x9925C067u, "Hats"}, {0x119F1244u, "Helmets"}, {0xC2670CD3u, "Helmet"}, {0xB8F8D0AEu, "Bandanas"}, {0x7505EF42u, "Masks"},
    {0xFAF8F32Fu, "Mask"}, {0xBCC9A791u, "Headphones"}, {0x864B03AEu, "Hair"}, {0x83BC550Au, "Hair Colour"}, {0x44D2709Fu, "Beards"}, {0x435C1AA9u, "Beard Colour"}, {0x05CB9F45u, "Glasses"}, {0xD49A5421u, "Sunglasses"},
    {0x7A4CDFC3u, "Goggles"}, {0x1B3E549Cu, "Shirts"}, {0xB7174333u, "T-Shirts"}, {0x3F50F104u, "Tank Tops"}, {0xB82D0DBAu, "Jackets"},
    {0xE06D30CEu, "Coats"}, {0x70D4BE6Au, "Hoodies"}, {0x690FFEE0u, "Sweatshirts"}, {0x485EE834u, "Vests"}, {0xAC641C9Au, "Gilets"},
    {0x1D4C528Au, "Pants"}, {0x917311A8u, "Shorts"}, {0xA0E3AB7Fu, "Skirts"}, {0xD7C6BADDu, "Shoes"}, {0x777EC6EFu, "Boots"}, {0x7B420F92u, "Socks"}, {0x284F1925u, "Necklaces"},
    {0xE42FA6F7u, "Bracelets"}, {0x7FE84E9Eu, "Watches"}, {0xEABE0032u, "Gloves"}, {0x1B2AE76Cu, "Piercings"}, {0x7939AA29u, "Rings"}, {0xA997270Cu, "Bras"}, {0x768BC00Au, "Underwear"},
};
inline std::string wear_slot_label(uint32_t slot) {
    for (const auto &n : wear_slot_names)
        if (n.hash == slot) return n.label;
    if (!slot) return "No Slot";
    char b[24];
    sprintf_s(b, "Slot %08X", slot);
    return b;
}
inline int wear_slot_rank(uint32_t slot) {
    for (int i = 0; i < static_cast<int>(sizeof(wear_slot_names) / sizeof(wear_slot_names[0])); ++i)
        if (wear_slot_names[i].hash == slot) return i;
    return 1000;
}
inline std::string wear_colour_name(int c) {
    if (c <= 0 || c >= static_cast<int>(sizeof(cd::colours) / sizeof(cd::colours[0]))) return "";
    std::string s = cd::colours[c];
    bool up = true;
    for (char &ch : s) {
        if (up && ch >= 'a' && ch <= 'z') ch = static_cast<char>(ch - 'a' + 'A');
        up = ch == ' ';
    }
    return s;
}
// The data index of an item key (pieces are sorted by key), or -1.
inline int wear_index_of(uint32_t key) {
    size_t lo = 0, hi = cd::piece_count;
    while (lo < hi) {
        const size_t mid = (lo + hi) / 2;
        if (cd::pieces[mid].key < key) lo = mid + 1;
        else hi = mid;
    }
    return lo < cd::piece_count && cd::pieces[lo].key == key ? static_cast<int>(lo) : -1;
}

// The beards, which the catalog leaves out: 84 items of slot 0x44D2709F, each with its style (1-42, the style record the
// item points at). Read from the game's item records while it ran (2026-12-08; 7B5B5658 and 6BFBDC1A are two a barber
// put on). Worn with the base variant.
constexpr uint32_t wear_beard_slot = 0x44D2709Fu;
constexpr uint32_t wear_no_index = 0xFFFFFFFFu; // wear_fit::idx of a piece that is not in the catalog
struct wear_beard { uint32_t item; int style; };
inline constexpr wear_beard wear_beards[] = {
    {0xA67AB357u, 1}, {0x8FE7F6EFu, 2}, {0x1D96924Au, 2}, {0x1FB5CB6Eu, 3}, {0x30786CF3u, 3}, {0x94FB35F7u, 3},
    {0x66A8D953u, 3}, {0x3B5882B3u, 3}, {0x4D16262Eu, 3}, {0xE6CDE76Eu, 4}, {0xC845A4DFu, 5}, {0xE771B938u, 6},
    {0xAEA95CF0u, 7}, {0x98B6310Au, 7}, {0x4F19EA69u, 8}, {0x7B5B5658u, 9}, {0xAF1512D9u, 9}, {0xEAC6DD23u, 10},
    {0xDD236196u, 10}, {0x2BAEF245u, 11}, {0xE2B3E048u, 11}, {0xB526052Du, 11}, {0x625B5F9Du, 11}, {0x62A66033u, 11},
    {0xFDE116AAu, 11}, {0x0F973A16u, 11}, {0xB037FB55u, 11}, {0x3E138847u, 12}, {0xF418387Fu, 13}, {0xE4E89A20u, 13},
    {0x54C2F03Cu, 14}, {0x260512C9u, 14}, {0x3B863DCBu, 14}, {0x49D7DA6Eu, 14}, {0xA5D7A767u, 15}, {0x9690EA0Fu, 16},
    {0x88024CF2u, 16}, {0xAB3A9362u, 16}, {0x2C16151Bu, 16}, {0x5DB57859u, 16}, {0x282CF3DFu, 17}, {0x860F28C2u, 18},
    {0x646486F0u, 19}, {0x0C9BAB14u, 20}, {0xD4D4A60Cu, 21}, {0x975382E7u, 22}, {0xA2793F3Au, 23}, {0xEC4BD2DEu, 23},
    {0x060EFD26u, 23}, {0x77C1F232u, 24}, {0x223F669Eu, 25}, {0x046EB6DAu, 26}, {0x7C223C98u, 27}, {0x9CE0FB76u, 27},
    {0x622A36FBu, 27}, {0x9C4118B2u, 28}, {0x24ADB8C0u, 28}, {0x241E2AA6u, 28}, {0x59B2CBABu, 29}, {0xCA49803Au, 29},
    {0xAA36DE9Au, 29}, {0x8591FFC8u, 30}, {0x1283FAB9u, 31}, {0x863B3DD4u, 32}, {0x7570AE58u, 33}, {0x1F9F4954u, 33},
    {0xE6EB939Cu, 33}, {0x2BC29B6Bu, 34}, {0x6527AF78u, 34}, {0xDCC4F6B9u, 34}, {0x9F85AC92u, 35}, {0x29CC4614u, 35},
    {0xF96EF537u, 35}, {0x8143A941u, 36}, {0x6CE0DDAAu, 36}, {0x61EEDE34u, 36}, {0xB5D6B6B6u, 37}, {0xBD527351u, 37},
    {0x19A3EA63u, 37}, {0x6BFBDC1Au, 38}, {0xAA650A4Eu, 39}, {0x8580B9D6u, 40}, {0xF7CA2B30u, 41}, {0xBB2786A7u, 42}};
inline int wear_beard_style(uint32_t item) {
    for (const auto &b : wear_beards)
        if (b.item == item) return b.style;
    return 0;
}
// A piece's swatch colour (0 for one not in the catalog).
inline int wear_piece_colour(uint32_t idx) { return idx < cd::piece_count ? cd::pieces[idx].colour : 0; }

// One piece that fits the model: item key, its variant for the model, its slot, its data index.
struct wear_fit { uint32_t item = 0, variant = 0, slot = 0, idx = 0; };
struct wear_group { uint32_t slot = 0; std::string label; std::vector<uint32_t> fits; }; // fits: indexes into wear_scan::fits

// ---------------------------------------------------------------- the cache (VIMenu-Clothing.ini next to the menu)

inline std::wstring wear_cache_path() {
    HMODULE h = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&wear_cache_path), &h);
    wchar_t path[MAX_PATH] = {};
    GetModuleFileNameW(h, path, MAX_PATH);
    std::wstring p = path;
    const size_t cut = p.find_last_of(L"\\/");
    return (cut == std::wstring::npos ? std::wstring() : p.substr(0, cut + 1)) + L"VIMenu-Clothing.ini";
}
inline std::map<uint64_t, std::vector<wear_fit>> g_wear_cache; // model -> the pieces that fit it
inline bool g_wear_cache_loaded = false;
// [Model <id>] Catalog=<piece count when read> Items=<item>:<variant>:<slot>;...  A model read with another catalog is
// read again.
inline void wear_cache_load() {
    if (g_wear_cache_loaded) return;
    g_wear_cache_loaded = true;
    std::ifstream f(wear_cache_path().c_str());
    if (!f) return;
    std::string line;
    uint64_t model = 0;
    bool in_model = false;
    size_t catalog = 0;
    int scan = 0;
    while (std::getline(f, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.rfind("[Model ", 0) == 0) {
            model = std::strtoull(line.c_str() + 7, nullptr, 16);
            in_model = model != 0;
            catalog = 0;
            scan = 0;
        } else if (in_model && line.rfind("Catalog=", 0) == 0) {
            catalog = std::strtoull(line.c_str() + 8, nullptr, 10);
        } else if (in_model && line.rfind("Scan=", 0) == 0) {
            scan = std::atoi(line.c_str() + 5);
        } else if (in_model && line.rfind("Items=", 0) == 0 && catalog == cd::piece_count && scan == wear_scan_version) {
            std::vector<wear_fit> fits;
            const char *p = line.c_str() + 6;
            while (*p) {
                char *end = nullptr;
                wear_fit w;
                w.item = static_cast<uint32_t>(std::strtoul(p, &end, 16));
                if (!end || *end != ':') break;
                w.variant = static_cast<uint32_t>(std::strtoul(end + 1, &end, 16));
                if (!end || *end != ':') break;
                w.slot = static_cast<uint32_t>(std::strtoul(end + 1, &end, 16));
                const int idx = wear_index_of(w.item);
                if (idx >= 0 && w.variant) {
                    w.idx = static_cast<uint32_t>(idx);
                    fits.push_back(w);
                }
                p = end;
                while (*p == ';') ++p;
            }
            g_wear_cache[model] = std::move(fits);
            in_model = false;
        }
    }
}
inline void wear_cache_save() {
    std::ofstream f(wear_cache_path().c_str(), std::ios::trunc);
    if (!f) return;
    f << "; VI Menu: the clothing each ped model has (item:variant:slot), read from the game by the Clothing picker.\n"
         "; Delete this file (or press Read Again) to read it again.\n";
    char b[48];
    for (const auto &m : g_wear_cache) {
        sprintf_s(b, "[Model %016llX]\n", static_cast<unsigned long long>(m.first));
        f << b << "Catalog=" << cd::piece_count << "\nItems=";
        for (const auto &w : m.second) {
            sprintf_s(b, "%08X:%08X:%08X;", w.item, w.variant, w.slot);
            f << b;
        }
        f << "\n";
    }
}

// ---------------------------------------------------------------- reading what fits (once per model, batched)

struct wear_scan {
    static constexpr int batch = 16;        // calls in flight, at most this many posted a tick
    // The model the lists are for (GET_ENTITY_MODEL of your ped, read when the Clothing page opens or you change).
    uint64_t model = 0;
    bool model_known = false;
    uint64_t model_ped[2] = {0, 0};
    call_once model_call;
    DWORD shown_at = 0, shown_since = 0;     // the Clothing page asked (every frame it is open)
    bool want_auto = false;                  // ... and may start a read (player known, Experimental on, a list)
    // 0 nothing for this model, 1 reading fits, 2 reading slots, 3 ready
    int phase = 0;
    uint64_t stopped_model = ~0ull;          // a read that stopped is not started again by itself
    uint64_t ped[2] = {0, 0};
    size_t next = 0, answered = 0;
    unsigned failed = 0;
    DWORD started = 0;
    struct pend { call_once c; size_t i = 0; };
    pend pool[batch];
    std::vector<wear_fit> fits;
    std::vector<wear_group> groups;

    bool idle_pool() const {
        for (const auto &p : pool)
            if (p.c.busy()) return false;
        return true;
    }
    void cancel_pool() {
        for (auto &p : pool) p.c.cancel();
    }
    void build_groups() {
        groups.clear();
        // The beards are not in the catalog: added to every model's list (Lucia's model may have no use for them).
        for (const auto &b : wear_beards) {
            bool have = false;
            for (const auto &w : fits) have = have || w.item == b.item;
            if (!have) fits.push_back({b.item, wear_base_variant, wear_beard_slot, wear_no_index});
        }
        std::map<uint32_t, size_t> at;
        for (uint32_t i = 0; i < fits.size(); ++i) {
            if (!fits[i].slot) continue; // no slot: nothing to wear it in
            auto it = at.find(fits[i].slot);
            if (it == at.end()) {
                at[fits[i].slot] = groups.size();
                groups.push_back({fits[i].slot, wear_slot_label(fits[i].slot), {}});
                it = at.find(fits[i].slot);
            }
            groups[it->second].fits.push_back(i);
        }
        std::stable_sort(groups.begin(), groups.end(), [](const wear_group &a, const wear_group &b) {
            const int ra = a.slot ? wear_slot_rank(a.slot) : 2000, rb = b.slot ? wear_slot_rank(b.slot) : 2000;
            if (ra != rb) return ra < rb;
            return a.fits.size() > b.fits.size();
        });
    }
    void log(const std::string &s) const {
        if (g_diag_log) g_diag_log(("vimenu: clothing: " + s).c_str());
    }
    // The slots and their counts, 8 to a line (the host's log lines are cut at 512 bytes).
    void log_slots() const {
        std::string s;
        char b[64];
        for (size_t i = 0; i < groups.size(); ++i) {
            sprintf_s(b, "%s%s %zu", s.empty() ? "" : ", ", groups[i].label.c_str(), groups[i].fits.size());
            s += b;
            if ((i + 1) % 8 == 0 || i + 1 == groups.size()) {
                log("slots " + std::to_string(i / 8 * 8 + 1) + "-" + std::to_string(i + 1) + " of " + std::to_string(groups.size()) + ": " + s);
                s.clear();
            }
        }
    }
    // A new model: its pieces from the cache, else nothing yet (the page starts a read).
    void on_model() {
        if (phase == 1 || phase == 2) {
            cancel_pool();
            log("read stopped: you became another model");
        }
        wear_cache_load();
        const auto it = g_wear_cache.find(model);
        if (model && it != g_wear_cache.end()) {
            fits = it->second;
            build_groups();
            phase = 3;
            char b[96];
            sprintf_s(b, "model %016llX from VIMenu-Clothing.ini: %zu pieces in %zu slots", static_cast<unsigned long long>(model),
                      fits.size(), groups.size());
            log(b);
            log_slots();
        } else {
            fits.clear();
            groups.clear();
            phase = 0;
        }
    }
    void start() {
        if (!cd::piece_count || !has(g_me.ped) || !model_known) return;
        cancel_pool();
        ped[0] = g_me.ped[0];
        ped[1] = g_me.ped[1];
        fits.clear();
        groups.clear();
        next = answered = 0;
        failed = 0;
        started = GetTickCount();
        phase = 1;
        stopped_model = ~0ull;
        note("reading the clothing made for you...");
    }
    void stop(const std::string &why) {
        cancel_pool();
        phase = 0;
        stopped_model = model;
        note("clothing: " + why);
        log("read stopped: " + why);
    }
    void done() {
        const size_t listed = fits.size(); // the catalog's pieces (build_groups adds the beards)
        build_groups();
        phase = 3;
        // A read with failed calls is used now but not kept (the next opening reads again).
        if (!failed) g_wear_cache[model] = fits;
        if (model && !failed) wear_cache_save();
        char b[192];
        sprintf_s(b, "read model %016llX: %zu of %zu pieces listed, %zu beards added (%u calls failed%s) in %.1f s, %zu slots",
                  static_cast<unsigned long long>(model), listed, cd::piece_count, fits.size() - listed, failed, failed ? ", not kept" : "", (GetTickCount() - started) / 1000.0, groups.size());
        log(b);
        log_slots();
        note(fits.empty() ? "clothing: the game has none of the listed pieces for your model"
                          : "clothing: " + std::to_string(fits.size()) + " pieces for you in " + std::to_string(groups.size()) + " slots");
    }
    // The page calls this every frame it is open.
    void shown(bool p, bool x) {
        const DWORD now = GetTickCount();
        if (now - shown_at > 1000) shown_since = now; // (re)opened: the model is read again
        shown_at = now;
        want_auto = p && x && cd::piece_count;
    }
    void tick() {
        const DWORD now = GetTickCount();
        const bool open = now - shown_at < 500;
        // The model, when the page is (re)opened or your ped changed.
        if (model_call.busy()) {
            uint64_t r[4];
            const int s = model_call.poll(r);
            if (s != 0) {
                const uint64_t m = s > 0 ? r[0] : 0;
                const bool changed = !model_known || m != model;
                model = m;
                model_known = true;
                if (changed) on_model();
            }
        } else if (open && has(g_me.ped) && (!model_known || !same_ped(model_ped, g_me.ped) || shown_since)) {
            if (model_call.post(find("GET_ENTITY_MODEL"), g_me.me())) {
                model_ped[0] = g_me.ped[0];
                model_ped[1] = g_me.ped[1];
                shown_since = 0;
            }
        }
        if (phase == 0 && open && want_auto && model_known && !model_call.busy() && stopped_model != model) start();
        if (phase != 1 && phase != 2) return;
        if (!same_ped(ped, g_me.ped)) { stop("you became someone else (open Clothing again)"); return; }
        const size_t total = phase == 1 ? cd::piece_count : fits.size();
        uint64_t r[4];
        for (auto &p : pool) {
            if (p.c.busy()) {
                const int s = p.c.poll(r);
                if (s == 0) continue;
                ++answered;
                if (s < 0) ++failed;
                else if (phase == 1) {
                    const uint32_t v = static_cast<uint32_t>(r[0]);
                    wear_fit w;
                    w.item = cd::pieces[p.i].key;
                    w.variant = v ? v : wear_base_variant; // see wear_scan_version
                    w.idx = static_cast<uint32_t>(p.i);
                    fits.push_back(w);
                } else if (p.i < fits.size()) {
                    fits[p.i].slot = static_cast<uint32_t>(r[0]);
                }
            }
            if (!p.c.busy() && next < total) {
                const bool posted = phase == 1 ? p.c.post(&wear_fit_of, {ped[0], ped[1], cd::pieces[next].key})
                                               : p.c.post(&wear_slot_of, {fits[next].item});
                if (!posted) break; // the channel is full: the rest next tick
                p.i = next++;
            }
        }
        if (failed > 64) { stop("the game would not answer (" + std::to_string(failed) + " calls failed)"); return; }
        if (answered < total || !idle_pool()) return;
        if (phase == 1 && !fits.empty()) {
            std::sort(fits.begin(), fits.end(), [](const wear_fit &a, const wear_fit &b) { return a.idx < b.idx; });
            phase = 2;
            next = answered = 0;
            return;
        }
        done();
    }
    int percent() const {
        const size_t total = cd::piece_count + fits.size();
        const size_t got = phase == 1 ? answered : cd::piece_count + answered;
        return total ? static_cast<int>(got * 100 / total) : 0;
    }
};
inline wear_scan g_wear;

// ---------------------------------------------------------------- wearing

inline int g_wear_group = 0;     // the slot page's group
inline int g_wear_colour = 0;    // 0 all colours, else the n-th colour present in the slot
inline int g_wear_version = 0;   // 0 Made For You (the model's variant), 1 Base
inline int g_wear_pick = 1;      // 1-based, in the filtered list
inline int g_wear_page = 1;
inline bool g_wear_browse = true; // Wear While Browsing
inline bool g_wear_browse_due = false;
inline DWORD g_wear_browse_at = 0;
constexpr int wear_per_page = 30;

inline const wear_group *wear_cur_group() {
    if (g_wear.phase != 3 || g_wear_group < 0 || g_wear_group >= static_cast<int>(g_wear.groups.size())) return nullptr;
    return &g_wear.groups[static_cast<size_t>(g_wear_group)];
}
// The colours present in a slot (indexes into colours), in the colours' order.
inline std::vector<int> wear_colours(const wear_group &g) {
    bool seen[64] = {};
    for (uint32_t f : g.fits) {
        const int c = wear_piece_colour(g_wear.fits[f].idx);
        if (c >= 0 && c < 64) seen[c] = true;
    }
    std::vector<int> out;
    for (int c = 1; c < 64; ++c)
        if (seen[c]) out.push_back(c);
    if (seen[0]) out.push_back(0);
    return out;
}
// The slot's pieces under the colour filter (indexes into g_wear.fits).
inline std::vector<uint32_t> wear_shown(const wear_group &g) {
    if (g_wear_colour <= 0) return g.fits;
    const std::vector<int> cs = wear_colours(g);
    if (g_wear_colour > static_cast<int>(cs.size())) return g.fits;
    const int want = cs[static_cast<size_t>(g_wear_colour - 1)];
    std::vector<uint32_t> out;
    for (uint32_t f : g.fits)
        if (wear_piece_colour(g_wear.fits[f].idx) == want) out.push_back(f);
    return out;
}
inline std::string wear_piece_label(const wear_fit &w, int number) {
    if (w.slot == wear_beard_slot && w.idx == wear_no_index)
        return std::to_string(number) + ". Style " + std::to_string(wear_beard_style(w.item));
    const std::string c = wear_colour_name(wear_piece_colour(w.idx));
    return std::to_string(number) + "." + (c.empty() ? std::string(" Plain") : " " + c);
}
// Puts piece `f` on you now (queued after any look change already running).
inline void wear_piece(uint32_t f, const std::string &slot_label, int number) {
    if (f >= g_wear.fits.size()) return;
    if (!has(g_me.ped)) { note("no ped"); return; }
    const wear_fit &w = g_wear.fits[f];
    const uint32_t variant = g_wear_version == 1 ? wear_base_variant : w.variant;
    look_job j;
    j.mode = 2;
    j.src[0] = j.dst[0] = g_me.ped[0];
    j.src[1] = j.dst[1] = g_me.ped[1];
    j.add_key = w.item | (static_cast<uint64_t>(variant) << 32);
    char b[128];
    sprintf_s(b, "wear %s %d (item %08X, variant %08X%s, slot %08X)", slot_label.c_str(), number, w.item, variant,
              g_wear_version == 1 ? " base" : "", w.slot);
    j.what = b;
    g_look.add(j);
}
inline void wear_pick_now() {
    const wear_group *g = wear_cur_group();
    if (!g) return;
    const std::vector<uint32_t> shown = wear_shown(*g);
    if (shown.empty()) return;
    g_wear_pick = std::max(1, std::min(g_wear_pick, static_cast<int>(shown.size())));
    wear_piece(shown[static_cast<size_t>(g_wear_pick - 1)], g->label, g_wear_pick);
}
inline void wear_tick() {
    if (!g_ch.get()) return;
    g_wear.tick();
    // Wear While Browsing: the piece browsed to, once you stop for 0.7 s and the last change is done.
    if (g_wear_browse_due && g_wear_browse && g_m.experimental && GetTickCount() - g_wear_browse_at > 700 && !g_look.busy()) {
        g_wear_browse_due = false;
        wear_pick_now();
    }
}

// ---------------------------------------------------------------- pages

// The rows at the top of the Clothing page (vi_self.hpp page_clothes).
inline void wear_rows(std::vector<item> &v, bool p, bool x) {
    g_wear.shown(p, x);
    v.push_back(header("Wear"));
    if (!cd::piece_count) {
        v.push_back(button("No Clothing List In This Build", "vi_clothing_data.hpp (made from the game by tools/gen_clothing_catalog.py --hpp) "
                           "was not there when the menu was built, so there is nothing to pick from.", {}, false));
        return;
    }
    if (!x) {
        v.push_back(button("Wear Clothes Needs Experimental", std::string("Reading and wearing pieces is new and untested.") + exp_note, {}, false));
        return;
    }
    if (g_wear.phase == 1 || g_wear.phase == 2) {
        char b[64];
        sprintf_s(b, "Reading Your Clothes... %d%%", g_wear.percent());
        v.push_back(button(b, "The game is asked, piece by piece, which ones it has for the character you are (once per character; "
                           "kept in VIMenu-Clothing.ini). Takes about half a minute.", {}, false));
        return;
    }
    if (g_wear.phase == 0) {
        v.push_back(button(g_wear.model_known ? "Read The Clothing Made For You" : "Finding Out Who You Are...",
                           "Asks the game which pieces it has for the character you are, and their slots.", [] { g_wear.start(); },
                           p && g_wear.model_known));
        return;
    }
    if (g_wear.groups.empty())
        v.push_back(button("Nothing Listed For Your Model", "The game said none of the listed pieces is made for the character you are.", {}, false));
    for (int i = 0; i < static_cast<int>(g_wear.groups.size()); ++i) {
        const wear_group &g = g_wear.groups[static_cast<size_t>(i)];
        v.push_back(go(g.label + " (" + std::to_string(g.fits.size()) + ")",
                       "The pieces of this slot made for you: press one to put it on.", P_WEAR_SLOT, [i] {
                           g_wear_group = i;
                           g_wear_colour = 0;
                           g_wear_pick = 1;
                           g_wear_page = 1;
                           g_wear_browse_due = false;
                       }));
    }
    v.push_back(button("Read Again", "Asks the game again which pieces it has for you (after an update, or if a list looks wrong).",
                       [] { g_wear.start(); }, p));
}

inline void page_wear_slot(std::vector<item> &v, bool p, bool x) {
    g_wear.shown(p, x);
    if (!g_note.empty()) v.push_back(status_row());
    const wear_group *g = wear_cur_group();
    if (!g) {
        v.push_back(button("Open Clothing Again", "The list changed (you became someone else): go back and open the slot again.", {}, false));
        return;
    }
    const std::string label = g->label;
    const uint32_t slot = g->slot;
    std::vector<std::string> colour_opts = {"All Colours"};
    for (int c : wear_colours(*g)) colour_opts.push_back(c ? wear_colour_name(c) : "Plain");
    if (g_wear_colour >= static_cast<int>(colour_opts.size())) g_wear_colour = 0;
    v.push_back(list("Colour", "Only the pieces of this colour (the swatch colour the game gives each piece).", &g_wear_colour, colour_opts, [] {
        g_wear_pick = 1;
        g_wear_page = 1;
    }));
    v.push_back(list("Version", "Made For You: the piece as the game makes it for your model. Base: its base version (try it if a piece does not show).",
                     &g_wear_version, {"Made For You", "Base"}));
    const std::vector<uint32_t> shown = wear_shown(*g);
    const int n = static_cast<int>(shown.size());
    if (!n) {
        v.push_back(button("Nothing In This Colour", "", {}, false));
        return;
    }
    g_wear_pick = std::max(1, std::min(g_wear_pick, n));
    v.push_back(islider("Browse", "Left and right go through the pieces; with Wear While Browsing on, the one you stop on is put on.",
                        &g_wear_pick, 1, n, 1, [] {
                            g_wear_page = (g_wear_pick - 1) / wear_per_page + 1;
                            g_wear_browse_due = true;
                            g_wear_browse_at = GetTickCount();
                        }));
    v.push_back(check("Wear While Browsing", "Puts on each piece you browse to (after you stop for a moment).", &g_wear_browse));
    {
        const wear_fit &w = g_wear.fits[shown[static_cast<size_t>(g_wear_pick - 1)]];
        const int number = g_wear_pick;
        v.push_back(button("Wear " + wear_piece_label(w, number), std::string("Puts this piece on you now.") + look_note,
                           [] { wear_pick_now(); }, p && x && !g_look.busy()));
    }
    v.push_back(button("Take Off " + label, std::string("Removes what you wear in this slot.") + look_note,
                       [slot, label] { take_off(slot, label.c_str()); }, p && x && !g_look.busy()));
    const int pages = (n + wear_per_page - 1) / wear_per_page;
    g_wear_page = std::max(1, std::min(g_wear_page, pages));
    if (pages > 1) v.push_back(islider("Page", "The pieces below, 30 at a time.", &g_wear_page, 1, pages, 1));
    v.push_back(header(label.c_str()));
    const int from = (g_wear_page - 1) * wear_per_page;
    for (int k = from; k < std::min(n, from + wear_per_page); ++k) {
        const uint32_t f = shown[static_cast<size_t>(k)];
        const wear_fit &w = g_wear.fits[f];
        char hex[16];
        sprintf_s(hex, "%08X", w.item);
        item it = button(wear_piece_label(w, k + 1), std::string("Puts this piece on you now (item ") + hex + ")." + look_note, [k] {
            g_wear_pick = k + 1;
            g_wear_browse_due = false;
            wear_pick_now();
        }, p && x && !g_look.busy());
        it.right = hex;
        v.push_back(it);
    }
}

inline bool reg_wear = [] {
    g_clothes_rows = wear_rows;
    vx::vmenu::register_page(P_WEAR_SLOT, "Clothing", page_wear_slot);
    vx::vmenu::register_tick([] { wear_tick(); });
    return true;
}();

} // namespace vx::vi::self
