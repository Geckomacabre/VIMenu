// VI Menu: finding things fast. Search (every page's rows, by text), Favourites (rows pinned from any page, kept in
// vimenu.ini), and the keys vimenu.asi passes here for them. Page ids 2000-2047 (inside vmenu::state's sel/top arrays,
// outside the modules' ranges).
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Keys (menu open): F3 or Ctrl+F opens Search; on a Search or Favourites row it goes to the row's own page instead.
// Insert pins the row under the cursor (again: unpins). PageUp / PageDown move a page of rows, Home / End to the first /
// last. Controller (vimenu.ini ControllerDrivesMenu=1): X search / go there, Y pin, LB / RB a page up / down.
//
// How Search finds rows: when its page opens, every page reachable from the main menu through rows that open pages
// (kind::sub) is built once and its rows' labels kept with the way there. Pages whose building asks the game something
// (Clothing reads your clothes, the classic Outfits page watches outfits) are left out, so opening Search calls nothing.
// The rows shown are fresh copies of the real rows, built again with their page: pressing one does what it does there.
#pragma once
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>
#include "vmenu.hpp"
#include "vi_self.hpp"
#include "vi_vehicle.hpp"

namespace vx::vi::ux {

namespace vm = vx::vmenu;
using vm::item;

enum page : int { P_SEARCH = 2000, P_FAVS = 2001 };

// ---------------------------------------------------------------- labels

inline std::string lower(std::string s) {
    for (auto &c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}
// A row's name without what changes with its value ("Set Cash To $20000" -> "Set Cash To", "Add Money (Limit $95000)" ->
// "Add Money"): pins and search results find the row again by it.
inline std::string stem(const std::string &label) {
    size_t cut = label.size();
    for (const char *mark : {" (", " $", " <", " ["})
        cut = std::min(cut, label.find(mark));
    std::string s = label.substr(0, cut);
    while (!s.empty() && s.back() == ' ') s.pop_back();
    return s.empty() ? label : s;
}
// Rows that are not things to use: status lines, "~ headers ~", the typed line.
inline bool plain_text(const item &it) {
    return it.label.rfind("Status: ", 0) == 0 || it.label.rfind("~ ", 0) == 0 || (!it.enabled && !it.act && it.k == vm::kind::button &&
                                                                                   it.desc.empty());
}

// The row on `rows` that `label` names: the same label, else the same stem; -1 none.
inline int find_row(const std::vector<item> &rows, const std::string &label) {
    for (size_t i = 0; i < rows.size(); ++i)
        if (rows[i].label == label) return static_cast<int>(i);
    const std::string s = stem(label);
    for (size_t i = 0; i < rows.size(); ++i)
        if (stem(rows[i].label) == s && !plain_text(rows[i])) return static_cast<int>(i);
    return -1;
}

// A page's rows as it would show now (no page of ours: those build other pages themselves).
inline bool own_page(int page) { return page == P_SEARCH || page == P_FAVS; }
// Pages left out of Search: building them asks the game something (see the top of this file).
inline bool skipped(int page) { return own_page(page) || page == vm::OUTFITS || page == vx::vi::self::P_CLOTHES; }
inline std::vector<item> rows_of(int page) {
    if (own_page(page)) return {};
    const bool live = vm::g_build_live;
    std::vector<item> v = vm::build(page);
    vm::g_build_live = live; // a typing page built here does not make ours one
    return v;
}

// ---------------------------------------------------------------- where a row came from

struct origin { int page = -1; std::string label; };
// For the rows of our two pages as last built: where each came from (page -1: a row of our own). vimenu.asi's rows are
// that last build, so its cursor indexes this.
inline std::vector<origin> g_search_from, g_favs_from;
inline const std::vector<origin> &origins_of(int page) { return page == P_SEARCH ? g_search_from : g_favs_from; }

// The way from the main menu to a page (filled by the index; a page the index never reached: just the page).
inline std::map<int, std::vector<int>> g_path;
inline std::vector<int> path_to(int page) {
    auto it = g_path.find(page);
    if (it != g_path.end()) return it->second;
    return {vm::MAIN, page};
}
inline std::string where(int page) {
    std::string s;
    for (int p : path_to(page)) {
        if (p == vm::MAIN) continue;
        s += (s.empty() ? "" : " > ") + std::string(vm::title(p));
    }
    return s.empty() ? "Main Menu" : s;
}

// Goes to `page` (the stack as if walked there from the main menu) with the cursor on `label`.
inline std::string g_flash; // a short line for the description box (vimenu.asi shows it for a moment)
inline DWORD g_flash_at = 0;
inline void flash(const std::string &s) {
    g_flash = s;
    g_flash_at = GetTickCount();
    if (vx::vi::self::g_note_log) vx::vi::self::g_note_log(s.c_str());
}
inline void go_to(int page, const std::string &label) {
    const std::vector<item> rows = rows_of(page);
    vm::g.stack = path_to(page);
    const int at = find_row(rows, label);
    vm::g.sel[page] = at < 0 ? 0 : at;
    vm::g.top[page] = (vm::g.sel[page] / 10) * 10;
    flash("Went to " + where(page) + (at < 0 ? " (the row is not there now)" : ""));
}

// ---------------------------------------------------------------- the index (Search)

struct entry { int page; std::string label, low; };
inline std::vector<entry> g_index;
inline DWORD g_index_seen = 0; // the last tick the Search page was built (a gap: it was opened again, the index is made again)
inline int g_index_pages = 0;

inline void make_index() {
    g_index.clear();
    g_path.clear();
    std::vector<int> todo = {vm::MAIN};
    std::set<int> seen = {vm::MAIN};
    g_path[vm::MAIN] = {vm::MAIN};
    g_index_pages = 0;
    for (size_t at = 0; at < todo.size() && at < 600; ++at) {
        const int page = todo[at];
        const std::vector<item> rows = rows_of(page);
        ++g_index_pages;
        for (const item &it : rows) {
            if (plain_text(it)) continue;
            if (!(it.k == vm::kind::sub && own_page(it.sub))) g_index.push_back({page, it.label, lower(it.label)});
            if (it.k == vm::kind::sub && it.sub >= 0 && it.sub < 2048 && !skipped(it.sub) && seen.insert(it.sub).second &&
                g_path[page].size() < 8) {
                std::vector<int> p = g_path[page];
                p.push_back(it.sub);
                g_path[it.sub] = p;
                todo.push_back(it.sub);
            }
        }
        if (g_index.size() > 20000) break;
    }
}

// ---------------------------------------------------------------- favourites (vimenu.ini [VIMenuFavourites])

inline std::vector<origin> g_favs;
inline bool g_favs_loaded = false;
inline void load_favs() {
    if (g_favs_loaded) return;
    g_favs_loaded = true;
    for (int i = 1; i <= 64; ++i) {
        char key[16], b[256] = {};
        sprintf_s(key, "Fav%d", i);
        size_t n = sizeof(b) - 1;
        if (!reshade::get_config_value(nullptr, "VIMenuFavourites", key, b, &n) || !b[0]) continue;
        const char *bar = std::strchr(b, '|');
        if (!bar) continue;
        const int page = std::atoi(b);
        if (page < 0 || page >= 2048 || own_page(page)) continue;
        g_favs.push_back({page, bar + 1});
    }
}
inline void save_favs() {
    for (int i = 1; i <= 64; ++i) {
        char key[16];
        sprintf_s(key, "Fav%d", i);
        const size_t k = static_cast<size_t>(i - 1);
        const std::string v = k < g_favs.size() ? std::to_string(g_favs[k].page) + "|" + g_favs[k].label : std::string();
        if (k >= g_favs.size()) {
            char b[8] = {};
            size_t n = sizeof(b) - 1;
            if (!reshade::get_config_value(nullptr, "VIMenuFavourites", key, b, &n)) continue; // never written: leave it out
        }
        reshade::set_config_value(nullptr, "VIMenuFavourites", key, v.c_str());
    }
}
inline int fav_index(int page, const std::string &label) {
    for (size_t i = 0; i < g_favs.size(); ++i)
        if (g_favs[i].page == page && g_favs[i].label == label) return static_cast<int>(i);
    const std::string s = stem(label);
    for (size_t i = 0; i < g_favs.size(); ++i)
        if (g_favs[i].page == page && stem(g_favs[i].label) == s) return static_cast<int>(i);
    return -1;
}

// The pin key on row `sel` of `rows` (the page `page` as drawn): pins it, or unpins it when pinned already.
inline void pin(int page, const std::vector<item> &rows, int sel) {
    load_favs();
    if (sel < 0 || sel >= static_cast<int>(rows.size())) return;
    int from = page;
    std::string label = rows[static_cast<size_t>(sel)].label;
    if (own_page(page)) {
        const auto &o = origins_of(page);
        if (sel >= static_cast<int>(o.size()) || o[static_cast<size_t>(sel)].page < 0) { flash("Nothing to pin here"); return; }
        from = o[static_cast<size_t>(sel)].page;
        label = o[static_cast<size_t>(sel)].label;
    } else if (plain_text(rows[static_cast<size_t>(sel)])) {
        flash("Nothing to pin here");
        return;
    }
    const int i = fav_index(from, label);
    if (i >= 0) {
        g_favs.erase(g_favs.begin() + i);
        save_favs();
        flash("Unpinned: " + stem(label));
        return;
    }
    if (g_favs.size() >= 64) { flash("64 favourites already: unpin one first"); return; }
    g_favs.push_back({from, label});
    save_favs();
    flash("Pinned to Favourites: " + stem(label));
}

// The search key: on a row of ours, go to where it came from; elsewhere open Search.
inline void search_key(int page, int sel) {
    if (own_page(page)) {
        const auto &o = origins_of(page);
        if (sel >= 0 && sel < static_cast<int>(o.size()) && o[static_cast<size_t>(sel)].page >= 0) {
            go_to(o[static_cast<size_t>(sel)].page, o[static_cast<size_t>(sel)].label);
            return;
        }
        if (page == P_SEARCH) return;
    }
    vm::g.stack.push_back(P_SEARCH);
    vm::g.sel[P_SEARCH] = vm::g.top[P_SEARCH] = 0;
}

// ---------------------------------------------------------------- the pages

inline vx::vi::vehicle::typer g_typer;
// The controller's way to type: a letter picked with left / right, then Type It.
inline int g_letter = 0;
inline const std::vector<std::string> &letters() {
    static const std::vector<std::string> l = [] {
        std::vector<std::string> v;
        for (char c = 'a'; c <= 'z'; ++c) v.push_back(std::string(1, c));
        for (char c = '0'; c <= '9'; ++c) v.push_back(std::string(1, c));
        v.push_back("space");
        return v;
    }();
    return l;
}

// A live copy of row `label` of `page` for our pages; false when the row is not there now.
inline bool copy_row(std::map<int, std::vector<item>> &built, int page, const std::string &label, const std::string &why, item &out) {
    auto it = built.find(page);
    if (it == built.end()) it = built.emplace(page, rows_of(page)).first;
    const int at = find_row(it->second, label);
    if (at < 0) return false;
    out = it->second[static_cast<size_t>(at)];
    out.desc = why + (out.desc.empty() ? "" : " " + out.desc);
    return true;
}

inline void page_search(std::vector<item> &v, bool, bool) {
    const DWORD now = GetTickCount();
    if (g_index.empty() || now - g_index_seen > 1500) make_index();
    g_index_seen = now;
    g_search_from.clear();
    g_typer.poll();
    auto own = [&](item it) { v.push_back(std::move(it)); g_search_from.push_back({}); };
    own(vm::button("Search: " + g_typer.buf + "_", "Type to search every page (" + std::to_string(g_index.size()) + " rows on " +
                   std::to_string(g_index_pages) + " pages); Delete erases. On a result: select uses it as on its own page, F3 / "
                   "Ctrl+F (pad X) goes there, Insert (pad Y) pins it.", {}, false));
    if (vm::g_pad_menu) {
        own(vm::list("Letter", "Pick a letter with left / right, then Type It (for the controller).", &g_letter, letters()));
        own(vm::button("Type It", "Adds the letter above to the search.", [] {
            if (g_typer.buf.size() < g_typer.max) g_typer.buf += g_letter == 36 ? std::string(" ") : letters()[static_cast<size_t>(g_letter)];
        }));
        own(vm::button("Erase", "Takes the last letter off.", [] { if (!g_typer.buf.empty()) g_typer.buf.pop_back(); }, !g_typer.buf.empty()));
    }
    own(vm::button("Clear", "Empties the search.", [] { g_typer.buf.clear(); }, !g_typer.buf.empty()));
    std::string q = lower(g_typer.buf);
    while (!q.empty() && q.back() == ' ') q.pop_back();
    while (!q.empty() && q.front() == ' ') q.erase(q.begin());
    if (q.size() < 2) {
        own(vm::button("Type 2 Letters Or More", "The rows of every page whose name has what you type.", {}, false));
        return;
    }
    // Every word typed must be in the name; names that start with it first.
    std::vector<std::string> words;
    for (size_t a = 0; a < q.size();) {
        size_t b = q.find(' ', a);
        if (b == std::string::npos) b = q.size();
        if (b > a) words.push_back(q.substr(a, b - a));
        a = b + 1;
    }
    std::vector<const entry *> hits;
    std::set<std::pair<int, std::string>> once;
    for (const entry &e : g_index) {
        bool all = true;
        for (const auto &w : words) all &= e.low.find(w) != std::string::npos;
        if (all && once.insert({e.page, stem(e.label)}).second) hits.push_back(&e);
    }
    std::stable_sort(hits.begin(), hits.end(), [&](const entry *a, const entry *b) {
        return (a->low.rfind(words[0], 0) == 0) > (b->low.rfind(words[0], 0) == 0);
    });
    const size_t shown = std::min<size_t>(hits.size(), 60);
    std::map<int, std::vector<item>> built;
    size_t made = 0;
    for (size_t i = 0; i < shown; ++i) {
        item it;
        if (!copy_row(built, hits[i]->page, hits[i]->label, "On " + where(hits[i]->page) + ".", it)) continue;
        v.push_back(std::move(it));
        g_search_from.push_back({hits[i]->page, hits[i]->label});
        ++made;
    }
    if (!made) own(vm::button("No Matches", "No row's name has all of what you typed.", {}, false));
    else if (hits.size() > shown)
        own(vm::button(std::to_string(hits.size() - shown) + " More: Type More To Narrow", "Only the first 60 matches are listed.", {}, false));
}

inline void page_favs(std::vector<item> &v, bool, bool) {
    load_favs();
    g_favs_from.clear();
    if (g_favs.empty()) {
        v.push_back(vm::button("No Favourites Yet", "On any page, put the cursor on a row and press Insert (pad Y): it is pinned here. "
                               "Insert on a row here unpins it. Kept in vimenu.ini.", {}, false));
        g_favs_from.push_back({});
        return;
    }
    std::map<int, std::vector<item>> built;
    for (const auto &f : g_favs) {
        item it;
        if (!copy_row(built, f.page, f.label, "Pinned from " + where(f.page) + ". Insert (pad Y) unpins; F3 (pad X) goes there.", it)) {
            it = vm::button(stem(f.label) + " (Not There Now)", "Pinned from " + where(f.page) + ", but that page has no such row now "
                            "(it may show only at times). Insert (pad Y) unpins it.", {}, false);
        }
        v.push_back(std::move(it));
        g_favs_from.push_back(f);
    }
}

inline bool reg_pages = [] {
    vm::register_page(P_SEARCH, "Search", page_search);
    vm::register_page(P_FAVS, "Favourites", page_favs);
    return true;
}();
inline bool reg_main = vm::register_main([](std::vector<item> &v, bool, bool) {
    load_favs();
    v.push_back(vm::sub("Search", "Find any row on any page by its name (F3 or Ctrl+F from anywhere in the menu; pad X).", P_SEARCH));
    v.push_back(vm::sub("Favourites", std::to_string(g_favs.size()) + " pinned. Insert (pad Y) on any row pins it here.", P_FAVS));
});

// What vimenu.asi shows under the rows for a moment after a key of ours ("" when nothing).
inline std::string flash_text() { return !g_flash.empty() && GetTickCount() - g_flash_at < 2500 ? g_flash : std::string(); }

} // namespace vx::vi::ux
