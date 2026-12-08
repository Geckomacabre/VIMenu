// VI Menu: Emotes. Every animation of the game in a menu, laid out after rpemotes-reborn (cancel, categories,
// search, favourites, recent; its layout only, no code taken).
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The list is vimenu_anims.txt beside the plugin: one clip dictionary a line, "dictionary<TAB>clip<TAB>clip...".
// A dictionary known only by its hash is written "#xxxxxxxx". tools/gen_anims.py makes the file from the game's own
// animation archive (game data, so it is not in the repository). Without the file the page says so and nothing else
// changes. vimenu_emote_names.txt (tools/gen_emotes.py, from the list) names the ones that make an emote in plain words
// ("Lean On Railing, Phone (Male)") with a category each; Categories, Search, Favorites and Recent show those names, and
// Every Animation keeps the game's own. Animations play through the Player Scenarios player (vi_self.hpp, PLAY_ENTITY_SCRIPTED_ANIM), so they need
// Experimental on until that call is confirmed in game.
#pragma once
#include <windows.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <string>
#include <unordered_map>
#include <vector>
#include "vmenu.hpp"
#include "vi_self.hpp"
#include "vi_vehicle.hpp"

namespace vx::vi::emotes {

namespace vm = vx::vmenu;
namespace sf = vx::vi::self;
namespace vh = vx::vi::vehicle;
using vm::item;

// ---------------------------------------------------------------- page ids (1000-1099)

enum page : int {
    P_EMOTES = 1000, P_CATS = 1001, P_CAT = 1002, P_CLIPS = 1003, P_SEARCH = 1004, P_FAVS = 1005, P_RECENT = 1006,
    P_DCATS = 1007, P_NCAT = 1008,
    P_TREE = 1020, // + depth: one page id a level, so each level keeps its own selection
};
constexpr int kTreeLevels = 40;
constexpr int kPageRows = 150; // rows a long list shows at once (Next / Previous Page for the rest)
constexpr const wchar_t *kListFile = L"vimenu_anims.txt";
constexpr const wchar_t *kFavFile = L"vimenu_emotes.txt";
constexpr const wchar_t *kNameFile = L"vimenu_emote_names.txt";
inline const char *const arrow = "\xE2\x86\x92";

// ---------------------------------------------------------------- the list

struct dict_rec {
    std::string name;     // "a@b@c", or "#xxxxxxxx" when only the hash is known
    uint32_t hash = 0;
    uint32_t first = 0;   // its clips: clips[first, first + count)
    uint32_t count = 0;
};
struct node {
    std::string seg;      // one '@' part of the name
    int parent = -1;
    std::vector<int> kids;
    int dict = -1;        // the dictionary whose name ends here
    uint32_t clips = 0;   // clips at and below this node
};
struct store {
    std::vector<dict_rec> dicts;
    std::vector<std::string> clips;
    std::vector<node> nodes;
};
inline store g_db;
inline int g_state = 0; // 0 not read yet, 2 read, 3 no file

inline uint32_t hash_of(const std::string &dict) {
    if (!dict.empty() && dict[0] == '#') return static_cast<uint32_t>(std::strtoul(dict.c_str() + 1, nullptr, 16));
    return vx::trainer::joaat(dict.c_str());
}

// Reads vimenu_anims.txt once, the first time a page needs it (a few hundred ms for the whole game's list).
inline void load() {
    if (g_state) return;
    g_state = 3;
    const DWORD t0 = GetTickCount();
    FILE *f = nullptr;
    if (_wfopen_s(&f, vh::addon_file(kListFile).c_str(), L"rb") != 0 || !f) return;
    std::string buf;
    std::fseek(f, 0, SEEK_END);
    const long size = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);
    if (size > 0) {
        buf.resize(static_cast<size_t>(size));
        buf.resize(std::fread(buf.data(), 1, buf.size(), f));
    }
    std::fclose(f);
    store db;
    db.nodes.push_back({});
    std::unordered_map<std::string, int> at; // parent id + '\1' + part -> node
    auto child = [&](int parent, const std::string &seg) {
        std::string key = std::to_string(parent);
        key += '\1';
        key += seg;
        auto it = at.find(key);
        if (it != at.end()) return it->second;
        const int id = static_cast<int>(db.nodes.size());
        node n;
        n.seg = seg;
        n.parent = parent;
        db.nodes.push_back(std::move(n));
        db.nodes[static_cast<size_t>(parent)].kids.push_back(id);
        at.emplace(std::move(key), id);
        return id;
    };
    size_t pos = 0;
    while (pos < buf.size()) {
        size_t end = buf.find('\n', pos);
        if (end == std::string::npos) end = buf.size();
        std::string line = buf.substr(pos, end - pos);
        pos = end + 1;
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        if (line.empty() || line.rfind("//", 0) == 0) continue;
        dict_rec d;
        size_t col = line.find('\t');
        d.name = line.substr(0, col);
        if (d.name.empty()) continue;
        d.hash = hash_of(d.name);
        d.first = static_cast<uint32_t>(db.clips.size());
        while (col != std::string::npos) {
            const size_t next = line.find('\t', col + 1);
            std::string c = line.substr(col + 1, next == std::string::npos ? std::string::npos : next - col - 1);
            if (!c.empty()) db.clips.push_back(std::move(c));
            col = next;
        }
        d.count = static_cast<uint32_t>(db.clips.size()) - d.first;
        const int di = static_cast<int>(db.dicts.size());
        // Its place in the tree: the '@' parts of the name; hash-only dictionaries under one branch of their own.
        int n = 0;
        if (d.name[0] == '#') {
            n = child(child(0, "(name not known)"), d.name);
        } else {
            size_t a = 0;
            for (;;) {
                const size_t b = d.name.find('@', a);
                n = child(n, d.name.substr(a, b == std::string::npos ? std::string::npos : b - a));
                if (b == std::string::npos) break;
                a = b + 1;
            }
        }
        db.nodes[static_cast<size_t>(n)].dict = di;
        db.dicts.push_back(std::move(d));
    }
    // Clip counts upwards (a child always comes after its parent), then each level in name order.
    for (size_t i = db.nodes.size(); i-- > 1;) {
        node &n = db.nodes[i];
        if (n.dict >= 0) n.clips += db.dicts[static_cast<size_t>(n.dict)].count;
        db.nodes[static_cast<size_t>(n.parent)].clips += n.clips;
    }
    // Each level in name order, the hash-only branch last.
    auto before = [&](int a, int b) {
        const std::string &sa = db.nodes[static_cast<size_t>(a)].seg, &sb = db.nodes[static_cast<size_t>(b)].seg;
        const bool la = !sa.empty() && (sa[0] == '(' || sa[0] == '#'), lb = !sb.empty() && (sb[0] == '(' || sb[0] == '#');
        return la != lb ? lb : sa < sb;
    };
    for (auto &n : db.nodes) std::sort(n.kids.begin(), n.kids.end(), before);
    if (db.dicts.empty()) return;
    g_db = std::move(db);
    g_state = 2;
    if (sf::g_note_log) {
        char b[128];
        sprintf_s(b, "emotes: %zu animations in %zu dictionaries read in %lu ms", g_db.clips.size(), g_db.dicts.size(),
                  static_cast<unsigned long>(GetTickCount() - t0));
        sf::g_note_log(b);
    }
}
inline bool ready() { load(); return g_state == 2; }

// ---------------------------------------------------------------- plain names (vimenu_emote_names.txt)

struct named { std::string name, low, dict, clip; };
struct named_cat { std::string label; std::vector<int> rows; };
inline std::vector<named> g_named;
inline std::vector<named_cat> g_ncats;
inline std::unordered_map<std::string, int> g_name_at; // dictionary + '\t' + clip -> g_named
inline int g_nstate = 0; // 0 not read yet, 2 read, 3 no file

inline std::string pick_key(const std::string &dict, const std::string &clip) { return dict + '\t' + clip; }
inline void load_names() {
    if (g_nstate) return;
    g_nstate = 3;
    for (auto &r : vh::read_rows(kNameFile)) {
        if (r.size() < 4 || r[0].empty() || r[1].empty() || r[2].empty() || r[3].empty() || r[0].rfind("//", 0) == 0) continue;
        const int i = static_cast<int>(g_named.size());
        auto c = std::find_if(g_ncats.begin(), g_ncats.end(), [&](const named_cat &k) { return k.label == r[0]; });
        if (c == g_ncats.end()) c = g_ncats.insert(g_ncats.end(), named_cat{r[0], {}});
        c->rows.push_back(i);
        g_name_at.emplace(pick_key(r[2], r[3]), i);
        g_named.push_back({r[1], vh::lower(r[1]), r[2], r[3]});
    }
    if (!g_named.empty()) g_nstate = 2;
}
inline bool names_ready() { load_names(); return g_nstate == 2; }
// The plain name of a clip, or the clip's own name when it has none.
inline const std::string &name_of(const std::string &dict, const std::string &clip) {
    if (names_ready()) {
        auto it = g_name_at.find(pick_key(dict, clip));
        if (it != g_name_at.end()) return g_named[static_cast<size_t>(it->second)].name;
    }
    return clip;
}

// The end of a long dictionary name, for a row: "...@c@d@e".
inline std::string short_name(const std::string &n, size_t parts = 4) {
    size_t at = n.size();
    for (size_t k = 0; k < parts; ++k) {
        const size_t b = at ? n.rfind('@', at - 1) : std::string::npos;
        if (b == std::string::npos) return n;
        at = b;
    }
    return "..." + n.substr(at);
}

// A row label of at most 36 characters: a long one keeps its start and its end ("ambient@scen...@rock@med").
inline std::string fit(const std::string &s, size_t n = 36) {
    if (s.size() <= n) return s;
    const size_t head = (n - 3) / 2, tail = n - 3 - head;
    return s.substr(0, head) + "..." + s.substr(s.size() - tail);
}

// ---------------------------------------------------------------- playing, recent, favourites

struct pick { std::string dict, clip; };
inline std::deque<pick> g_recent;
inline std::vector<pick> g_favs;
inline bool g_favs_read = false;
inline pick g_last;

inline void favs_read() {
    if (g_favs_read) return;
    g_favs_read = true;
    for (auto &r : vh::read_rows(kFavFile))
        if (r.size() >= 2 && !r[0].empty() && !r[1].empty()) g_favs.push_back({r[0], r[1]});
}
inline void favs_write() {
    std::string out;
    for (const auto &f : g_favs) out += f.dict + "\t" + f.clip + "\n";
    vh::write_text(kFavFile, out);
}

inline void play(const std::string &dict, const std::string &clip) {
    sf::g_anim.play_hash(hash_of(dict), vx::trainer::joaat(clip.c_str()), name_of(dict, clip));
    g_last = {dict, clip};
    g_recent.erase(std::remove_if(g_recent.begin(), g_recent.end(), [&](const pick &p) { return p.dict == dict && p.clip == clip; }),
                   g_recent.end());
    g_recent.push_front(g_last);
    if (g_recent.size() > 25) g_recent.pop_back();
}
inline void cancel() { sf::stop_scenario(); }

// One row that plays a clip. Animations need Experimental (the play call is not confirmed in game yet).
// Its label is the plain name when it has one (the game's names stay in the description).
inline item clip_row(const std::string &dict, const std::string &clip, bool p, bool x, std::string label = {}) {
    if (label.empty()) label = name_of(dict, clip);
    return vm::button(label == clip ? fit(label) : label, clip + " in " + dict + (x ? "" : vm::exp_note), [dict, clip] { play(dict, clip); }, p && x);
}

// A row that opens a page (shown with the arrow, as sub-pages are).
inline item open_row(std::string label, std::string desc, std::function<void()> go) {
    item it = vm::button(std::move(label), std::move(desc), std::move(go));
    it.right = arrow;
    return it;
}

// Next / Previous Page rows around a long list. Returns the first row to show.
inline int g_off[2048] = {};
inline void paged(std::vector<item> &v, int id, int total, const std::function<void(int)> &row) {
    int &off = g_off[id];
    if (off >= total) off = 0;
    if (off > 0)
        v.push_back(vm::button("Previous Page", "", [id] { g_off[id] = std::max(0, g_off[id] - kPageRows); vm::g.sel[id] = 0; }));
    const int end = std::min(total, off + kPageRows);
    for (int i = off; i < end; ++i) row(i);
    if (end < total) {
        char b[64];
        sprintf_s(b, "Next Page (%d-%d of %d)", end + 1, std::min(total, end + kPageRows), total);
        v.push_back(vm::button(b, "", [id] { g_off[id] += kPageRows; vm::g.sel[id] = 0; }));
    }
}
inline void open(int id) {
    g_off[id] = 0;
    vh::open_page(id);
}

inline std::vector<int> g_path{0}; // the node each level of Every Animation shows
inline int g_dict = -1; // the dictionary P_CLIPS shows
inline void open_dict(int di) {
    g_dict = di;
    open(P_CLIPS);
}

// ---------------------------------------------------------------- categories (after rpemotes' Emotes / Dances / ...)

struct category {
    const char *label;
    const char *desc;
    std::vector<const char *> words; // any of them in the dictionary's name
    std::vector<int> dicts;          // found the first time it opens
    bool found = false;
};
inline std::vector<category> &categories() {
    static std::vector<category> c = {
        {"Dances", "Dancing, from the clubs to the strip clubs.", {"dance", "twerk", "stripperpole", "lapdance"}},
        {"Gestures", "Hand and body gestures: waves, points, shrugs, insults.", {"gesture"}},
        {"Sitting", "Sitting on chairs, benches, steps and the ground.", {"@sit@", "@sit_", "@seat", "sitting", "@chair", "@bench", "@couch", "@sofa"}},
        {"Leaning", "Leaning on walls, bars and railings.", {"@lean"}},
        {"Smoking", "Cigarettes, cigars, joints and vapes.", {"smok", "cigar", "vape", "joint", "@bong"}},
        {"Drinking & Eating", "Drinks, food and coffee.", {"drink", "@eat", "food", "coffee", "@beer", "@bottle"}},
        {"Phone", "Calls, texting and selfies.", {"phone", "selfie", "texting"}},
        {"Exercise", "Workouts, yoga, push-ups and stretches.", {"workout", "yoga", "pushup", "push_up", "situp", "sit_up", "exercise", "stretch", "@gym"}},
        {"Reactions", "Shock, fear, cheering and other reactions.", {"react", "shock", "cower", "cheer", "panic", "celebrat"}},
        {"Waiting & Idles", "Standing around, waiting, bored.", {"@idle", "idles@", "@wait", "bored", "@stand@"}},
        {"Jason", "Jason's own animations.", {"jason"}},
        {"Lucia", "Lucia's own animations.", {"lucia"}},
        {"Props & Items", "Picking up, carrying and using things.", {"interaction_prop", "iteminteraction"}},
        {"Fights & Combat", "Fighting, grappling and combat moves.", {"@combat", "ai_combat", "grapple", "@grab@"}},
        {"Sports", "Sports and games.", {"@sports@"}},
        {"Vehicles", "Getting in and out, driving, riding.", {"@vehicles@"}},
        {"Animals", "Animals (most only play on an animal, so become one first).", {"creature", "animal", "@dog", "@cat@", "@bird", "alligator", "@deer", "@horse", "@fish"}},
    };
    return c;
}
inline int g_cat = 0;
inline void find_cat(category &c) {
    if (c.found) return;
    c.found = true;
    for (int i = 0; i < static_cast<int>(g_db.dicts.size()); ++i) {
        const std::string &n = g_db.dicts[static_cast<size_t>(i)].name;
        for (const char *w : c.words)
            if (n.find(w) != std::string::npos) { c.dicts.push_back(i); break; }
    }
}

// ---------------------------------------------------------------- search

inline vh::typer g_typer;
inline std::string g_searched;
inline std::vector<std::pair<int, int>> g_found; // dictionary, clip index
inline std::vector<int> g_nfound;                // g_named
inline int g_found_total = 0;
constexpr int kFoundMax = 300;
inline void search(const std::string &q) {
    g_searched = q;
    g_found.clear();
    g_nfound.clear();
    g_found_total = 0;
    std::vector<std::string> words;
    for (size_t a = 0; a < q.size();) {
        const size_t b = q.find(' ', a);
        const std::string w = q.substr(a, b == std::string::npos ? std::string::npos : b - a);
        if (!w.empty()) words.push_back(w);
        if (b == std::string::npos) break;
        a = b + 1;
    }
    if (words.empty() || q.size() < 2) return;
    // Plain names first ("lean phone"), then the game's own names.
    if (names_ready())
        for (int i = 0; i < static_cast<int>(g_named.size()); ++i) {
            const named &n = g_named[static_cast<size_t>(i)];
            bool all = true;
            for (const auto &w : words)
                if (n.low.find(w) == std::string::npos) { all = false; break; }
            if (all && ++g_found_total <= kFoundMax) g_nfound.push_back(i);
        }
    for (int di = 0; di < static_cast<int>(g_db.dicts.size()); ++di) {
        const dict_rec &d = g_db.dicts[static_cast<size_t>(di)];
        for (uint32_t k = 0; k < d.count; ++k) {
            const std::string &c = g_db.clips[d.first + k];
            bool all = true;
            for (const auto &w : words)
                if (d.name.find(w) == std::string::npos && c.find(w) == std::string::npos) { all = false; break; }
            if (!all) continue;
            if (names_ready() && g_name_at.count(pick_key(d.name, c))) continue; // found by its plain name already
            if (++g_found_total <= kFoundMax) g_found.emplace_back(di, static_cast<int>(k));
        }
    }
}

// ---------------------------------------------------------------- the pages

inline void missing(std::vector<item> &v) {
    v.push_back(vm::button("No animation list", "vimenu_anims.txt is not beside vimenu.asi. Make it with tools/gen_anims.py "
                           "from the game's animation archive, then open this page again.", {}, false));
    v.push_back(vm::button("Read The List Again", "After putting vimenu_anims.txt beside vimenu.asi.", [] { g_state = 0; }));
}

inline void page_emotes(std::vector<item> &v, bool p, bool x) {
    if (!sf::g_note.empty()) v.push_back(sf::status_row());
    v.push_back(vm::button("Cancel Emote", "Stops the animation you are playing.", [] { cancel(); }, p));
    v.push_back(vm::check("Loop", "Play the animation again and again until you cancel it.", &sf::g_anim.loop));
    if (!x)
        v.push_back(vm::button("Animations need Experimental", "Turn on Experimental Features in Misc Settings: the call that "
                               "plays an animation is not confirmed in game yet and may crash it.", {}, false));
    if (!ready()) { missing(v); return; }
    v.push_back(open_row("Search", "Type words of an emote's name, in any order (\"lean phone\", \"dance\", \"smoke bench\").", [] {
        g_typer.buf.clear();
        g_searched.clear();
        g_found.clear();
        g_nfound.clear();
        g_found_total = 0;
        open(P_SEARCH);
    }));
    v.push_back(vm::sub("Categories", "Dancing, gestures, leaning, sitting, smoking, drinking, phone, animals and more.", P_CATS));
    if (!names_ready())
        v.push_back(vm::button("No emote names", "vimenu_emote_names.txt is not beside vimenu.asi (make it with tools/gen_emotes.py "
                               "from vimenu_anims.txt): emotes show the game's own names.", {}, false));
    char b[160];
    sprintf_s(b, "All %zu animations of the game in %zu dictionaries, by their names.", g_db.clips.size(), g_db.dicts.size());
    v.push_back(open_row("Every Animation", b, [] {
        g_path.assign(1, 0);
        open(P_TREE);
    }));
    favs_read();
    sprintf_s(b, "Favorites (%zu)", g_favs.size());
    v.push_back(vm::sub(b, "The animations you kept.", P_FAVS));
    v.push_back(vm::sub("Recently Played", "The last 25 animations you played.", P_RECENT));
    v.push_back(vm::button("Add Last Played To Favorites", g_last.clip.empty() ? "Play an animation first." : name_of(g_last.dict, g_last.clip), [] {
        favs_read();
        for (const auto &f : g_favs)
            if (f.dict == g_last.dict && f.clip == g_last.clip) { sf::note("already a favorite"); return; }
        g_favs.push_back(g_last);
        favs_write();
        sf::note("added to favorites: " + name_of(g_last.dict, g_last.clip));
    }, !g_last.clip.empty()));
}

// Categories: the named emotes' categories, then the game's dictionaries by keyword. Without the names, only those.
inline int g_ncat = 0;
inline void dict_cats(std::vector<item> &v) {
    auto &cs = categories();
    for (int i = 0; i < static_cast<int>(cs.size()); ++i)
        v.push_back(open_row(cs[static_cast<size_t>(i)].label, cs[static_cast<size_t>(i)].desc, [i] {
            g_cat = i;
            find_cat(categories()[static_cast<size_t>(i)]);
            open(P_CAT);
        }));
}
inline void page_cats(std::vector<item> &v, bool, bool) {
    if (!ready()) { missing(v); return; }
    if (!names_ready()) { dict_cats(v); return; }
    for (int i = 0; i < static_cast<int>(g_ncats.size()); ++i) {
        const named_cat &c = g_ncats[static_cast<size_t>(i)];
        char r[32];
        sprintf_s(r, "%zu %s", c.rows.size(), arrow);
        item it = vm::button(c.label, "", [i] { g_ncat = i; open(P_NCAT); });
        it.right = r;
        v.push_back(it);
    }
    v.push_back(vm::sub("By Animation File", "The game's animation files by keyword, with the game's own names.", P_DCATS));
}
inline void page_dcats(std::vector<item> &v, bool, bool) {
    if (!ready()) { missing(v); return; }
    dict_cats(v);
}
inline void page_ncat(std::vector<item> &v, bool p, bool x) {
    if (!sf::g_note.empty()) v.push_back(sf::status_row());
    if (!names_ready() || g_ncat < 0 || g_ncat >= static_cast<int>(g_ncats.size())) return;
    const named_cat &c = g_ncats[static_cast<size_t>(g_ncat)];
    v.push_back(vm::button("Cancel Emote", "", [] { cancel(); }, p));
    paged(v, P_NCAT, static_cast<int>(c.rows.size()), [&](int i) {
        const named &n = g_named[static_cast<size_t>(c.rows[static_cast<size_t>(i)])];
        v.push_back(clip_row(n.dict, n.clip, p, x, n.name));
    });
}

inline void page_cat(std::vector<item> &v, bool, bool) {
    if (!ready()) { missing(v); return; }
    auto &cs = categories();
    if (g_cat < 0 || g_cat >= static_cast<int>(cs.size())) return;
    category &c = cs[static_cast<size_t>(g_cat)];
    find_cat(c);
    if (c.dicts.empty()) { v.push_back(vm::button("None in this game's list", "", {}, false)); return; }
    paged(v, P_CAT, static_cast<int>(c.dicts.size()), [&](int i) {
        const int di = c.dicts[static_cast<size_t>(i)];
        const dict_rec &d = g_db.dicts[static_cast<size_t>(di)];
        char r[32];
        sprintf_s(r, "%u %s", d.count, arrow);
        item it = vm::button(fit(short_name(d.name)), d.name, [di] { open_dict(di); });
        it.right = r;
        v.push_back(it);
    });
}

inline void page_clips(std::vector<item> &v, bool p, bool x) {
    if (!sf::g_note.empty()) v.push_back(sf::status_row());
    if (!ready() || g_dict < 0 || g_dict >= static_cast<int>(g_db.dicts.size())) return;
    const dict_rec &d = g_db.dicts[static_cast<size_t>(g_dict)];
    v.push_back(vm::button("Cancel Emote", "", [] { cancel(); }, p));
    if (!d.count) v.push_back(vm::button("No clips", d.name, {}, false));
    paged(v, P_CLIPS, static_cast<int>(d.count), [&](int i) { v.push_back(clip_row(d.name, g_db.clips[d.first + static_cast<uint32_t>(i)], p, x)); });
}

inline void page_search(std::vector<item> &v, bool p, bool x) {
    if (!ready()) { missing(v); return; }
    g_typer.poll();
    vh::typed_line(v, g_typer, "Search");
    const std::string q = vh::lower(vh::trim(g_typer.buf));
    if (q != g_searched) search(q);
    if (q.size() < 2) { v.push_back(vm::button("Type at least two letters", "", {}, false)); return; }
    if (g_found.empty() && g_nfound.empty()) { v.push_back(vm::button("Nothing found", "", {}, false)); return; }
    if (g_found_total > kFoundMax) {
        char b[96];
        sprintf_s(b, "%d found: the first %d shown", g_found_total, kFoundMax);
        v.push_back(vm::button(b, "Type more to narrow it down.", {}, false));
    }
    for (int i : g_nfound) {
        const named &n = g_named[static_cast<size_t>(i)];
        v.push_back(clip_row(n.dict, n.clip, p, x, n.name));
    }
    for (const auto &f : g_found) {
        const dict_rec &d = g_db.dicts[static_cast<size_t>(f.first)];
        v.push_back(clip_row(d.name, g_db.clips[d.first + static_cast<uint32_t>(f.second)], p, x));
    }
}

inline void page_favs(std::vector<item> &v, bool p, bool x) {
    if (!sf::g_note.empty()) v.push_back(sf::status_row());
    favs_read();
    if (g_favs.empty()) v.push_back(vm::button("No favorites yet", "Play one, then Add Last Played To Favorites.", {}, false));
    for (const auto &f : g_favs) v.push_back(clip_row(f.dict, f.clip, p, x));
    if (!g_favs.empty())
        v.push_back(vm::button("Remove Last Played", g_last.clip.empty() ? "Play the favorite to remove first." : name_of(g_last.dict, g_last.clip), [] {
            const auto before = g_favs.size();
            g_favs.erase(std::remove_if(g_favs.begin(), g_favs.end(),
                                        [](const pick &f) { return f.dict == g_last.dict && f.clip == g_last.clip; }), g_favs.end());
            if (g_favs.size() == before) { sf::note("the last played is not a favorite"); return; }
            favs_write();
            sf::note("removed from favorites: " + name_of(g_last.dict, g_last.clip));
        }, !g_last.clip.empty()));
}

inline void page_recent(std::vector<item> &v, bool p, bool x) {
    if (g_recent.empty()) v.push_back(vm::button("Nothing played yet", "", {}, false));
    for (const auto &r : g_recent) v.push_back(clip_row(r.dict, r.clip, p, x));
}

// Every Animation: the dictionaries by the '@' parts of their names, one level a page. A level with a single way on
// is joined to the next ("a@b@c"), so the walk down stays short.
inline void page_tree(int level, std::vector<item> &v, bool p, bool x) {
    if (!ready()) { missing(v); return; }
    if (static_cast<int>(g_path.size()) <= level) return;
    const int at = g_path[static_cast<size_t>(level)];
    const node &n = g_db.nodes[static_cast<size_t>(at)];
    if (n.dict >= 0) {
        const dict_rec &d = g_db.dicts[static_cast<size_t>(n.dict)];
        char b[48];
        sprintf_s(b, "Clips (%u)", d.count);
        const int di = n.dict;
        item it = vm::button(b, d.name, [di] { open_dict(di); });
        it.right = arrow;
        v.push_back(it);
        if (!sf::g_note.empty()) v.push_back(sf::status_row());
    }
    const int id = P_TREE + level;
    paged(v, id, static_cast<int>(n.kids.size()), [&](int i) {
        int k = n.kids[static_cast<size_t>(i)];
        std::string label = g_db.nodes[static_cast<size_t>(k)].seg;
        while (g_db.nodes[static_cast<size_t>(k)].dict < 0 && g_db.nodes[static_cast<size_t>(k)].kids.size() == 1) {
            k = g_db.nodes[static_cast<size_t>(k)].kids[0];
            label += "@" + g_db.nodes[static_cast<size_t>(k)].seg;
        }
        const node &c = g_db.nodes[static_cast<size_t>(k)];
        // A dictionary with nothing under it opens its clips straight away.
        const bool leaf = c.kids.empty() && c.dict >= 0;
        char r[32];
        sprintf_s(r, "%u %s", c.clips, arrow);
        item it = vm::button(fit(label), leaf ? g_db.dicts[static_cast<size_t>(c.dict)].name : std::string("Animations under ") + label + ".",
                             [level, k, leaf, di = c.dict] {
                                 if (leaf) { open_dict(di); return; }
                                 if (level + 1 >= kTreeLevels) return;
                                 g_path.resize(static_cast<size_t>(level) + 1);
                                 g_path.push_back(k);
                                 open(P_TREE + level + 1);
                             });
        it.right = r;
        v.push_back(it);
    });
    (void)p;
    (void)x;
}

// ---------------------------------------------------------------- registration

inline bool reg_pages = [] {
    using vm::register_page;
    register_page(P_EMOTES, "Emotes", page_emotes);
    register_page(P_CATS, "Categories", page_cats);
    register_page(P_CAT, "Emotes", page_cat);
    register_page(P_DCATS, "By Animation File", page_dcats);
    register_page(P_NCAT, "Emotes", page_ncat);
    register_page(P_CLIPS, "Animations", page_clips);
    register_page(P_SEARCH, "Search Emotes", page_search);
    register_page(P_FAVS, "Favorites", page_favs);
    register_page(P_RECENT, "Recently Played", page_recent);
    for (int level = 0; level < kTreeLevels; ++level)
        register_page(P_TREE + level, "Every Animation", [level](std::vector<item> &v, bool p, bool x) { page_tree(level, v, p, x); });
    return true;
}();

inline bool reg_main = vm::register_main([](std::vector<item> &v, bool, bool) {
    v.push_back(vm::sub("Emotes", "Every animation of the game: categories, search, favorites (after rpemotes).", P_EMOTES));
});

} // namespace vx::vi::emotes
