import json

M = (1 << 64) - 1


def rotl(x, r):
    return ((x << r) | (x >> (64 - r))) & M


def fmix(k):
    k ^= k >> 33
    k = (k * 0xFF51AFD7ED558CCD) & M
    k ^= k >> 33
    k = (k * 0xC4CEB9FE1A85EC53) & M
    k ^= k >> 33
    return k


def murmur3_x64_128_low(data: bytes, seed=0):
    c1, c2 = 0x87C37B91114253D5, 0x4CF5AD432745937F
    h1 = h2 = seed
    n = len(data) // 16
    for i in range(n):
        k1 = int.from_bytes(data[i * 16:i * 16 + 8], 'little')
        k2 = int.from_bytes(data[i * 16 + 8:i * 16 + 16], 'little')
        k1 = (k1 * c1) & M; k1 = rotl(k1, 31); k1 = (k1 * c2) & M; h1 ^= k1
        h1 = rotl(h1, 27); h1 = (h1 + h2) & M; h1 = (h1 * 5 + 0x52DCE729) & M
        k2 = (k2 * c2) & M; k2 = rotl(k2, 33); k2 = (k2 * c1) & M; h2 ^= k2
        h2 = rotl(h2, 31); h2 = (h2 + h1) & M; h2 = (h2 * 5 + 0x38495AB5) & M
    tail = data[n * 16:]
    k1 = k2 = 0
    t = len(tail)
    if t > 8:
        k2 = int.from_bytes(tail[8:], 'little')
        k2 = (k2 * c2) & M; k2 = rotl(k2, 33); k2 = (k2 * c1) & M; h2 ^= k2
    if t > 0:
        k1 = int.from_bytes(tail[:8], 'little')
        k1 = (k1 * c1) & M; k1 = rotl(k1, 31); k1 = (k1 * c2) & M; h1 ^= k1
    h1 ^= len(data); h2 ^= len(data)
    h1 = (h1 + h2) & M; h2 = (h2 + h1) & M
    h1 = fmix(h1); h2 = fmix(h2)
    h1 = (h1 + h2) & M
    return h1


if __name__ == '__main__':
    assert murmur3_x64_128_low(b'tailgater2') == 0x973E6181F0D879DD, hex(murmur3_x64_128_low(b'tailgater2'))
    m = json.load(open('fork-review/natives2/models2.json', encoding='utf-8'))
    bad = [v['name'] for v in m['vehicles'] if murmur3_x64_128_low(v['name'].lower().encode()) != int(v['id'], 16)]
    print('vehicles', len(m['vehicles']), 'mismatches', len(bad), bad[:5])
    rows = sorted(m['vehicles'], key=lambda v: (v.get('confidence') != 'high', v['name']))
    with open('./vehicles.hpp', 'w', encoding='utf-8', newline='\n') as o:
        o.write('// Vehicle model names (fork-review/natives2/models2.json): id = low 64 bits of MurmurHash3_x64_128(lower-case name, seed 0).\n')
        o.write('// High confidence first. SPDX-License-Identifier: GPL-3.0-or-later\n#pragma once\n#include <cstdint>\n')
        o.write('namespace vx::trainer { struct vehicle_model { const char *name; uint64_t id; bool high; };\ninline constexpr vehicle_model vehicle_models[] = {\n')
        for v in rows:
            o.write('    {"%s", 0x%sull, %s},\n' % (v['name'], v['id'][2:].upper(), 'true' if v.get('confidence') == 'high' else 'false'))
        o.write('};\n}\n')
    w = json.load(open('fork-review/natives2/weapons2.json', encoding='utf-8'))
    used = {int(x['hash'], 16) & 0xFFFFFFFF: x for x in w['script_weapons']}
    cat = {int(x['hash'], 16) & 0xFFFFFFFF: x['name'] for x in w['catalogue_all_weaponspec_names']}
    allh = list(used.keys()) + [h for h in cat if h not in used]
    with open('./weapons.hpp', 'w', encoding='utf-8', newline='\n') as o:
        o.write('// Weapons: joaat32("WEAPONSPEC_...") (fork-review/natives2/weapons2.json): the 62 the scripts use first, then the rest\n')
        o.write('// of the catalogue. SPDX-License-Identifier: GPL-3.0-or-later\n#pragma once\n#include <cstdint>\n')
        o.write('namespace vx::trainer { struct weapon_hash { uint32_t hash; int uses; const char *name; };\ninline constexpr weapon_hash weapon_hashes[] = {\n')
        for h in allh:
            x = used.get(h)
            uses = sum((x or {}).get('uses', {}).values()) if x else 0
            name = (x or {}).get('name') or cat.get(h) or ''
            pretty = name.replace('WEAPONSPEC_', '').replace('_', ' ').title() if name else '%08X' % h
            o.write('    {0x%08Xu, %d, "%s"},\n' % (h, uses, pretty))
        o.write('};\n}\n')
    print('weapons', len(allh), 'named', sum(1 for h in allh if (used.get(h) or {}).get('name') or cat.get(h)))
