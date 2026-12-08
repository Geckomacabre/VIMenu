# Generates natives_vise.hpp (the natives VI Menu's own tables do not have, named by VISE) and
# research/vise-name-conflicts.md (where VISE's names differ from ours, RVA differences, VISE's phase 1 crash list
# against the natives the menu calls by name, and a check of every RVA against the Ghidra C export).
# SPDX-License-Identifier: GPL-3.0-or-later
#
# VISE: github.com/letilav0/VISE (MIT). Inputs read from a VISE checkout:
#   profiles/natives.1.0.2.1.json            hash, NAMESPACE::NAME, handler rva (6,829)
#   docs/re-shards/*.md, docs/natives-verified-1.0.2.1.md   disassembly signatures (`h,i32,b->b`): argument/return cells
#   plugins/vise-menu/src/natives.hpp        "(Ped) -> i32 (2 -> 1)" comments: cells for the natives VISE's menu calls
#   docs/ragetools-prs/phase1-critical-45.json  natives that crash with GTA V-style arguments
#
# python -I tools/gen_natives_vise.py <VISE checkout> [<decomp folder with functions.tsv and c/>]
# (run from the repository root; writes natives_vise.hpp and research/vise-name-conflicts.md)
import collections, glob, json, os, re, subprocess, sys

vise_root = sys.argv[1]
decomp = sys.argv[2] if len(sys.argv) > 2 else None
UNKNOWN = 255

def commit_of(path):
    try:
        return subprocess.run(['git', '-C', path, 'rev-parse', 'HEAD'], capture_output=True, text=True, check=True).stdout.strip()
    except Exception:
        return 'unknown'

# ---- ours
ours = {}  # hash -> (name, rva, argc, ret, table)
by_name = collections.defaultdict(list)
row = re.compile(r'\{"([^"]+)", 0x([0-9A-Fa-f]+)ull, 0x([0-9A-Fa-f]+)u, (\d+), (\d+), "(.*)"\}')
for table in ('natives.hpp', 'natives_more.hpp'):
    for line in open(table, encoding='utf-8'):
        m = row.search(line)
        if not m: continue
        name, h, r, a, rt, _ = m.groups()
        h = int(h, 16)
        by_name[name].append(h)
        if h not in ours: ours[h] = (name, int(r, 16), int(a), int(rt), table)
# Natives the pages declare themselves (inline constexpr nat::native x = {...}).
decl = re.compile(r'nat::native \w+ = \{"([^"]+)", 0x([0-9A-Fa-f]+)ull, 0x([0-9A-Fa-f]+)u, (\d+), (\d+), "([^"]*)"\}')
code_files = [f for f in glob.glob('*.hpp') + glob.glob('*.cpp') + glob.glob('asi/*.cpp') + glob.glob('asi/*.h')
              if not os.path.basename(f).startswith('natives')]
code_text = {f: open(f, encoding='utf-8', errors='replace').read() for f in code_files}
for f, text in code_text.items():
    for m in decl.finditer(text):
        name, h, r, a, rt, src = m.groups()
        h = int(h, 16)
        if src in ('larp', 'vimenu') or int(r, 16) == 0: continue  # made-up hashes the hosts take themselves
        by_name[name].append(h)
        if h not in ours: ours[h] = (name, int(r, 16), int(a), int(rt), f)

# The natives the menu calls by name: string literals in the code that are names in our tables, and the hashes it
# writes out itself.
names_called = set()
lit = re.compile(r'"([A-Z_][A-Z0-9_]{2,})"')
for text in code_text.values():
    for m in lit.finditer(text):
        if m.group(1) in by_name: names_called.add(m.group(1))
hashes_called = {h for n in names_called for h in by_name[n]}
hexlit = re.compile(r'0x([0-9A-Fa-f]{16})ull')
hashes_in_code = {int(m.group(1), 16) for text in code_text.values() for m in hexlit.finditer(text)}

# ---- VISE
vj = json.load(open(os.path.join(vise_root, 'profiles', 'natives.1.0.2.1.json'), encoding='utf-8'))
vise = {}
for e in vj['natives']:
    vise[int(e['hash'], 16)] = (e['name'], int(e['rva'], 16))

SLOTS = {'h': 2, 'v3': 2, 'i32': 1, 'u32': 1, 'u64': 1, 'b': 1, 'f32': 1, 'u8': 1, 'u16': 1}
def cells(part):
    if part == '': return 0
    n = 0
    for t in part.split(','):
        m = re.fullmatch(r'struct\((\d+)B\)', t)
        if m and int(m.group(1)) % 8 == 0: n += int(m.group(1)) // 8; continue
        if t not in SLOTS: return None
        n += SLOTS[t]
    return n
sigs = {}  # hash -> (argc, ret, source)
sigcell = re.compile(r'`([a-z0-9_(),]*->[a-z0-9_(),]*)`')
for f in sorted(glob.glob(os.path.join(vise_root, 'docs', 're-shards', '*.md'))) + [os.path.join(vise_root, 'docs', 'natives-verified-1.0.2.1.md')]:
    for line in open(f, encoding='utf-8'):
        if not line.startswith('| `'): continue
        hm = re.search(r'`0x([0-9A-Fa-f]{16})`', line)
        if not hm: continue
        h = int(hm.group(1), 16)
        for c in [c.strip() for c in line.split('|')]:
            m = sigcell.fullmatch(c)
            if m:
                a, r = m.group(1).split('->', 1)
                if h not in sigs: sigs[h] = (cells(a), cells(r), os.path.basename(f))
                break
menu_hpp = os.path.join(vise_root, 'plugins', 'vise-menu', 'src', 'natives.hpp')
for line in open(menu_hpp, encoding='utf-8'):
    m = re.search(r'= 0x([0-9A-Fa-f]{16})ULL;\s*//.*?\((\d+) -> (\d+)', line)
    if m:
        h = int(m.group(1), 16)
        if h not in sigs or sigs[h][0] is None: sigs[h] = (int(m.group(2)), int(m.group(3)), 'plugins/vise-menu/src/natives.hpp')

def short(n): return n.split('::', 1)[1] if '::' in n else n

# ---- the RVA check against the Ghidra export: the handler FUN_14<rva> embeds the native's hash
# (`*(undefined8 *)*param_1 = 0x...`, written when it is called by hash).
rva_check = {}  # rva -> set of hex literals in the handler, or None if the export has no such function
if decomp:
    chunks = collections.defaultdict(list)
    want = {r for _, r in vise.values()} | {v[1] for v in ours.values()}
    for line in open(os.path.join(decomp, 'functions.tsv'), encoding='utf-8'):
        p = line.rstrip('\n').split('\t')
        if len(p) < 8 or not p[0].startswith('0x'): continue
        r = int(p[0], 16)
        if r in want: chunks[p[7]].append(r)
    for chunk, rvas in chunks.items():
        text = open(os.path.join(decomp, 'c', chunk), encoding='utf-8', errors='replace').read()
        for r in rvas:
            at = text.find('// ===== 0x%08x FUN_' % r)
            if at < 0: continue
            end = text.find('// ===== 0x', at + 10)
            body = text[at:end if end > 0 else at + 4000]
            rva_check[r] = {int(x, 16) for x in re.findall(r'0x([0-9a-f]{9,16})\b', body)}

def checked(h, r):
    if not decomp: return 'not checked'
    s = rva_check.get(r)
    if s is None: return 'no such function in the export'
    return 'hash in handler' if h in s else 'hash not in handler'

# ---- new entries
new = sorted((h for h in vise if h not in ours), key=lambda h: short(vise[h][0]))
os.makedirs('research', exist_ok=True)
vise_commit = commit_of(vise_root)
with open('natives_vise.hpp', 'w', encoding='utf-8', newline='\n') as w:
    w.write('// Generated by tools/gen_natives_vise.py: the natives VISE (github.com/letilav0/VISE, MIT License, Copyright (c) 2026\n')
    w.write('// letilav0) names for this build (profiles/natives.1.0.2.1.json, VISE %s) that VI Menu\'s own tables\n' % vise_commit[:12])
    w.write('// (natives.hpp, natives_more.hpp) do not have. Name (VISE\'s, namespace dropped; the namespace is kept in `ns`),\n')
    w.write('// hash, handler RVA (game image 1.0.2.1, b99f876b), argument and return cells from VISE\'s disassembly signatures\n')
    w.write('// (docs/re-shards, docs/natives-verified-1.0.2.1.md, plugins/vise-menu/src/natives.hpp; entity and vector = 2 cells),\n')
    w.write('// argc_unknown (255) where VISE gives none. VISE\'s count is the cells the handler reads: scripts may pass more (where\n')
    w.write('// natives.hpp\'s counts, from the script wrappers, differ from VISE\'s, ours are higher). Source "vise". For names (the\n')
    w.write('// log, research) only: nat::find_any does not index these, so no page calls one until it is moved into natives_more\n')
    w.write('// with its cells confirmed. Existing names are\n')
    w.write('// never changed here: research/vise-name-conflicts.md lists where VISE names a hash of ours differently.\n')
    w.write('// SPDX-License-Identifier: GPL-3.0-or-later\n#pragma once\n#include <cstdint>\n#include <unordered_map>\n#include "natives.hpp"\n')
    w.write('namespace vx::nat {\n')
    w.write('// No cell count known: never equal to a real call\'s (at most 24 cells), so a count check always refuses it.\n')
    w.write('constexpr uint8_t argc_unknown = 255;\n')
    w.write('struct native_vise { const char *name; uint64_t hash; uint32_t rva; uint8_t argc, ret; const char *source; const char *ns; };\n')
    w.write('inline constexpr native_vise vise[] = {\n')
    for h in new:
        full, r = vise[h]
        ns = full.split('::', 1)[0] if '::' in full else ''
        a, rt, _ = sigs.get(h, (None, None, None))
        w.write('    {"%s", 0x%016Xull, 0x%08Xu, %d, %d, "vise", "%s"},\n' % (short(full), h, r, UNKNOWN if a is None else a,
                                                                       UNKNOWN if rt is None else rt, ns))
    w.write('};\n')
    w.write('// A VISE name for a hash none of our tables has (the log names such calls with it); nullptr if none.\n')
    w.write('inline const char *vise_name(uint64_t hash) {\n')
    w.write('    static const std::unordered_map<uint64_t, const char *> index = [] {\n')
    w.write('        std::unordered_map<uint64_t, const char *> m;\n')
    w.write('        m.reserve(sizeof(vise) / sizeof(vise[0]));\n')
    w.write('        for (const auto &n : vise) m.emplace(n.hash, n.name);\n')
    w.write('        return m;\n    }();\n')
    w.write('    const auto it = index.find(hash);\n    return it == index.end() ? nullptr : it->second;\n}\n')
    w.write('} // namespace vx::nat\n')

# ---- the report
both = [h for h in vise if h in ours]
differs = [h for h in both if short(vise[h][0]) != ours[h][0]]
def kind(h):
    o, t = ours[h][0], short(vise[h][0])
    if re.fullmatch(r'_0x[0-9A-Fa-f]{16}', o): return 'ours is a hash placeholder'
    if re.fullmatch(r'_0x[0-9A-Fa-f]{16}', t): return 'theirs is a hash placeholder'
    if o.lstrip('_').upper() == t.lstrip('_').upper(): return 'leading underscore only'
    return 'another name'
kinds = collections.Counter(kind(h) for h in differs)
rva_diff = [h for h in both if vise[h][1] != ours[h][1]]
vise_names = collections.defaultdict(list)
for h, (n, _) in vise.items(): vise_names[short(n)].append(h)
same_name_other_hash = sorted({(n, h) for n, hs in by_name.items() for h in set(hs) if n in vise_names and h not in vise_names[n]})
sig_known = sum(1 for h in new if h in sigs and sigs[h][0] is not None)
agree = disagree = 0
disagree_rows = []
for h in both:
    if h in sigs and sigs[h][0] is not None and ours[h][4] == 'natives.hpp':
        if sigs[h][0] == ours[h][2]: agree += 1
        else:
            disagree += 1
            disagree_rows.append(h)
phase1 = json.load(open(os.path.join(vise_root, 'docs', 'ragetools-prs', 'phase1-critical-45.json'), encoding='utf-8'))['patches']
p1_hashes = {int(p['hash'], 16): p for p in phase1}
overlap = sorted(h for h in p1_hashes if h in hashes_called or h in hashes_in_code)
in_tables = sorted(h for h in p1_hashes if h in ours)

def menu_flag(h): return 'yes' if h in hashes_called or h in hashes_in_code else ''
def fmt_rva(r): return '0x%08X' % r

with open(os.path.join('research', 'vise-name-conflicts.md'), 'w', encoding='utf-8', newline='\n') as w:
    w.write('# VISE native names against VI Menu\'s (game image 1.0.2.1, b99f876b)\n\n')
    w.write('Generated by `tools/gen_natives_vise.py` from VISE (github.com/letilav0/VISE, MIT) at %s. For a human to review:\n' % vise_commit[:12])
    w.write('nothing of ours was renamed. "Menu calls it": the hash is one the menu asks for by name or writes out in its code.\n\n')
    w.write('## Counts\n\n')
    w.write('- VISE natives: %d. Ours: %d hashes (natives.hpp, natives_more.hpp and the pages\' own declarations).\n' % (len(vise), len(ours)))
    w.write('- In both: %d. Same name: %d. **Name differs: %d** (%s).\n' % (len(both), len(both) - len(differs), len(differs),
            ', '.join('%s %d' % kv for kv in sorted(kinds.items()))))
    w.write('  Of these the menu calls %d (marked below): their names here are the ones the menu uses, so a wrong one there is '
            'worth a look.\n' % sum(1 for h in differs if menu_flag(h)))
    w.write('- The menu calls %d natives by name (string literals in its code that name a native of our tables); its code also has %d '
            '16-digit hex constants (native hashes among them), checked against the phase 1 list too.\n' % (len(names_called), len(hashes_in_code)))
    w.write('- **Added to natives_vise.hpp: %d** (VISE hashes none of our tables has); cells known from VISE\'s signatures for %d, '
            'argc_unknown (255) for %d.\n' % (len(new), sig_known, len(new) - sig_known))
    w.write('- RVA differs for a hash in both: %d.\n' % len(rva_diff))
    w.write('- A name of ours that VISE gives to another hash: %d.\n' % len(same_name_other_hash))
    w.write('- Cell counts, natives.hpp (from the script wrappers) against VISE\'s signatures: %d agree, %d differ.\n' % (agree, disagree))
    w.write('- VISE phase 1 crash list (docs/ragetools-prs/phase1-critical-45.json): %d natives; %d in our tables; '
            '**%d the menu calls**.\n' % (len(p1_hashes), len(in_tables), len(overlap)))
    if decomp:
        cs = collections.Counter(checked(h, r) for h, (_, r) in vise.items())
        cn = collections.Counter(checked(h, vise[h][1]) for h in new)
        w.write('- Ghidra C export (FUN_14<rva> embeds the hash it is called by): all VISE entries: %s; the %d added: %s.\n' % (
            ', '.join('%s %d' % kv for kv in sorted(cs.items())), len(new), ', '.join('%s %d' % kv for kv in sorted(cn.items()))))
    w.write('\n## VISE phase 1 natives the menu calls\n\n')
    if overlap:
        w.write('| Hash | Ours | VISE | RVA | VISE\'s x64 signature | Note |\n| :-- | :-- | :-- | :-- | :-- | :-- |\n')
        for h in overlap:
            p = p1_hashes[h]
            w.write('| `0x%016X` | %s | %s::%s | %s | `%s` | %s |\n' % (h, ours[h][0] if h in ours else '-', p['namespace'], p['name'], p['rva'],
                    p.get('verified_x64_sig', ''), p.get('note', '').replace('|', '/')))
    else:
        w.write('None: no native the menu calls by name (or writes out by hash) is on the list.\n')
    w.write('\nPhase 1 natives that are in our tables but not called: %s.\n' % (', '.join('`%s` (0x%016X)' % (ours[h][0], h) for h in in_tables if h not in overlap) or 'none'))
    w.write('\n## Same hash, another name\n\n| Hash | Ours (table) | VISE | RVA | Kind | Menu calls it |\n| :-- | :-- | :-- | :-- | :-- | :-- |\n')
    for h in sorted(differs, key=lambda h: (kind(h), ours[h][0])):
        o = ours[h]
        rv = fmt_rva(o[1]) if o[1] == vise[h][1] else '%s ours / %s VISE' % (fmt_rva(o[1]), fmt_rva(vise[h][1]))
        w.write('| `0x%016X` | %s (%s) | %s | %s | %s | %s |\n' % (h, o[0], o[4], vise[h][0], rv, kind(h), menu_flag(h)))
    w.write('\n## Same hash, another RVA\n\n')
    if rva_diff:
        w.write('| Hash | Ours | RVA ours | RVA VISE | Export |\n| :-- | :-- | :-- | :-- | :-- |\n')
        for h in rva_diff:
            w.write('| `0x%016X` | %s | %s (%s) | %s (%s) | |\n' % (h, ours[h][0], fmt_rva(ours[h][1]), checked(h, ours[h][1]),
                    fmt_rva(vise[h][1]), checked(h, vise[h][1])))
    else:
        w.write('None.\n')
    w.write('\n## A name of ours that VISE gives to another hash\n\n')
    if same_name_other_hash:
        w.write('| Name | Our hash | VISE hash(es) with that name | Menu calls ours |\n| :-- | :-- | :-- | :-- |\n')
        for n, h in same_name_other_hash:
            w.write('| %s | `0x%016X` | %s | %s |\n' % (n, h, ', '.join('`0x%016X`' % x for x in vise_names[n]), menu_flag(h)))
    else:
        w.write('None.\n')
    w.write('\n## Cell counts that differ (natives.hpp against VISE\'s signature)\n\n')
    w.write('natives.hpp\'s counts come from the scripts\' native wrappers; VISE\'s from the cells the handler reads, so a handler '
            'that ignores trailing cells counts fewer there. Rows where VISE\'s count is higher (worth a look): %d.\n\n'
            % sum(1 for h in disagree_rows if sigs[h][0] > ours[h][2]))
    if disagree_rows:
        w.write('| Hash | Name | Ours | VISE | VISE source |\n| :-- | :-- | :-- | :-- | :-- |\n')
        for h in sorted(disagree_rows, key=lambda h: ours[h][0]):
            w.write('| `0x%016X` | %s | %d | %d | %s |\n' % (h, ours[h][0], ours[h][2], sigs[h][0], sigs[h][2]))
    else:
        w.write('None.\n')
    if decomp:
        bad = [h for h in new if checked(h, vise[h][1]) != 'hash in handler']
        w.write('\n## Added entries whose RVA the export does not confirm\n\n')
        if bad:
            w.write('| Hash | VISE | RVA | Export |\n| :-- | :-- | :-- | :-- |\n')
            for h in bad:
                w.write('| `0x%016X` | %s | %s | %s |\n' % (h, vise[h][0], fmt_rva(vise[h][1]), checked(h, vise[h][1])))
        else:
            w.write('None: every added RVA is a function of the export that embeds the native\'s hash.\n')
print('vise', len(vise), 'ours', len(ours), 'both', len(both), 'differs', len(differs), dict(kinds), 'new', len(new),
      'sig known', sig_known, 'rva diff', len(rva_diff), 'same name other hash', len(same_name_other_hash),
      'cells agree/differ', agree, disagree, 'phase1 overlap', len(overlap), 'phase1 in tables', len(in_tables))
