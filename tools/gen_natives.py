import re, sys, json, os
wr = sys.argv[1]; out = sys.argv[2]
extra = sys.argv[3] if len(sys.argv) > 3 else None
pat = re.compile(r'public static \S+ ([A-Z0-9_]+)\(([^)]*)\) => Vm\.Native\(0x([0-9A-F]+)UL, 0x([0-9A-F]+)U, ([0-9]+)')
rows = {}
for line in open(wr, encoding='utf-8'):
    m = pat.search(line)
    if not m: continue
    name, params, h, rva, ret = m.groups()
    argc = len([p for p in params.split(',') if p.strip()])
    rows[name] = (int(h, 16), int(rva, 16), argc, int(ret), 'named')
if extra and os.path.exists(extra):
    for e in json.load(open(extra, encoding='utf-8')):
        n = e['name']
        if n in rows or not e.get('hash') or not e.get('rva'): continue
        h = int(str(e['hash']), 16) if isinstance(e['hash'], str) else int(e['hash'])
        r = int(str(e['rva']), 16) if isinstance(e['rva'], str) else int(e['rva'])
        rows[n] = (h, r, int(e.get('slots', 0)), int(e.get('ret', 0)), e.get('confidence', '?'))
with open(out, 'w', encoding='utf-8', newline='\n') as w:
    w.write('// Generated from the decompiled scripts\' native wrappers (name, hash, handler RVA, argument slots, return slots)\n')
    w.write('// and the identified unnamed natives (fork-review/natives/menu-natives.json). Title build b99f876b74d4a77f.\n')
    w.write('// SPDX-License-Identifier: GPL-3.0-or-later\n#pragma once\n#include <cstdint>\nnamespace vx::nat {\n')
    w.write('struct native { const char *name; uint64_t hash; uint32_t rva; uint8_t argc, ret; const char *source; };\n')
    w.write('inline constexpr native all[] = {\n')
    for n in sorted(rows):
        h, r, a, rt, src = rows[n]
        w.write(f'    {{"{n}", 0x{h:016X}ull, 0x{r:08X}u, {a}, {rt}, "{src}"}},\n')
    w.write('};\n}\n')
print(len(rows))
