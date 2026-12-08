"""emergency_data.hpp: the Police & Emergency spawner's lists, from the game dump.

1. Styles (named, by force): every recipe combination in common/00449000.xml (CPaletteIndexedRecipeTintsArray)
   whose secondary recipes include a *_POLICE_* recipe, plus the emergency models' own brand / fire recipes. The
   menu spawns the base model and adds the recipes with _ADD_VEHICLE_RECIPE (hash = joaat of the name).
2. Police vehicle population sets (the game's own path): data/1acfc000.psin holds one table per jurisdiction of
   role hash -> population set hash. Role 0x970DA494 is what the game's scripts ask with
   _0x285428D440A82814(jurisdiction, 0x970DA494) before spawning a police car (shared.ysc.cs:3123447), and the set it
   returns is what goes to _CREATE_VEHICLE_ASYNC's request +0x08 (native.ysc.cs func_02CD4A).

Usage: python tools/gen_emergency.py  (writes emergency_data.hpp beside the tools folder).
"""
import os
import re
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from gen_models import murmur3_x64_128_low  # noqa: E402

DUMP = 'GTA6-dump/'
RECIPES_XML = DUMP + 'common/00449000.xml'
DISPATCH_PSIN = DUMP + 'data/1acfc000.psin'
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, 'emergency_data.hpp')
VEHICLES_HPP = os.path.join(ROOT, 'vehicles.hpp')

POLICE_VEHICLES_ROLE = 0x970DA494

# Force token (the part after <MODEL>_POLICE_) -> readable force name, in menu order.
FORCES = [
    ('VCPD', 'VCPD (Vice City Police)'),
    ('VICECITY', 'Vice City'),
    ('VICEBEACH', 'Vice Beach Police'),
    ('VICEDALE', 'Vice Dale County'),
    ('HIGHWAYPATROL', 'Highway Patrol'),
    ('KELLYCOUNTY', 'Kelly County'),
    ('LEONARDCOUNTY', 'Leonard County'),
    ('LUMMOXCOUNTY', 'Lummox County'),
    ('LUMMOXCOUNTYK9', 'Lummox County K9'),
    ('MARIANACOUNTY', 'Mariana County'),
    ('NOOSE', 'NOOSE'),
    ('NATIONALCOASTGUARD', 'National Coast Guard'),
    ('PORTGELLHORN', 'Port Gellhorn'),
    ('HAMLET', 'Hamlet'),
    ('AMBROSIA', 'Ambrosia'),
    ('BELVILLE', 'Belville'),
    ('CAPRI', 'Capri'),
    ('CAPRIPOLICE', 'Capri'),
    ('KEYLENTO', 'Keylento'),
    ('WATSONBAY', 'Watson Bay'),
    ('WANING_SANDS', 'Waning Sands'),
    ('UNMARKED', 'Unmarked'),
    ('TURRET', 'Police (turret)'),
    ('MAIN', 'Police (plain)'),
]
FORCE_NAME = dict(FORCES)
EMS = 'Ambulance & Medical'
FIRE = 'Fire Rescue'
COAST = 'Coast Guard'
EMERGENCY_MODELS = {'ambulance': EMS, 'ambulance2': EMS, 'firetruk2': FIRE, 'coastguard': COAST}


def joaat(s):
    h = 0
    for c in s.lower().encode():
        h = (h + c) & 0xFFFFFFFF
        h = (h + (h << 10)) & 0xFFFFFFFF
        h ^= h >> 6
    h = (h + (h << 3)) & 0xFFFFFFFF
    h ^= h >> 11
    return (h + (h << 15)) & 0xFFFFFFFF


def words(s):
    return ' '.join(w.capitalize() for w in s.split('_') if w)


def model_labels():
    labels = {}
    if os.path.exists(VEHICLES_HPP):
        for m in re.finditer(r'\{"([^"]+)", 0x[0-9A-F]+ull, (?:true|false), "([^"]+)"', open(VEHICLES_HPP, encoding='utf-8').read()):
            labels[m.group(1).lower()] = m.group(2)
    return labels


def styles():
    x = open(RECIPES_XML, encoding='utf-8').read()
    labels = model_labels()
    seen, out = set(), []
    pat = r'<Item>\s*<vehicleName>([^<]+)</vehicleName>\s*(?:<secondaryRecipes />|<secondaryRecipes>(.*?)</secondaryRecipes>)'
    for m in re.finditer(pat, x, re.S):
        model = m.group(1).strip().lower()
        recs = re.findall(r'<Item>([^<]+)</Item>', m.group(2) or '')
        recs = list(dict.fromkeys(r.strip() for r in recs))  # a recipe listed twice is applied once
        if not recs or len(recs) > 3:
            continue
        force, extra = None, []
        for r in recs:
            u = r.upper()
            p = re.match(r'[A-Z0-9]+_POLICE_(.+)$', u)
            if p:
                tok = p.group(1)
                star = re.search(r'_(\d)_STAR$', tok)
                base = re.sub(r'_\d_STAR$', '', tok)
                if base == 'MAIN':
                    force = force or 'MAIN'
                    continue
                force = base
                if star:
                    extra.append('%s-star' % star.group(1))
            elif model in EMERGENCY_MODELS and re.match(r'[A-Z0-9]+_(BRAND|FIRE)_', u):
                force = force or ('EMS:' + u)
                extra.append(words(re.sub(r'^[A-Z0-9]+_(BRAND|FIRE)_', '', u)))
            else:
                extra.append(words(re.sub(r'^' + re.escape(model.upper()) + '_', '', u)))
        if force is None:
            continue
        if force.startswith('EMS:'):
            group = EMERGENCY_MODELS[model]
        else:
            group = FORCE_NAME.get(force)
            if group is None:
                group = words(force)
        if model == 'coastguard' and group == 'Police (plain)':
            group = COAST
        key = (model, tuple(recs))
        if key in seen:
            continue
        seen.add(key)
        label = labels.get(model, words(model))
        if extra:
            label += ' (' + ', '.join(extra) + ')'
        out.append((group, label, model, murmur3_x64_128_low(model.encode()), recs))
    order = [n for _, n in FORCES]
    for g in (EMS, FIRE, COAST):
        order.append(g)
    out.sort(key=lambda r: (order.index(r[0]) if r[0] in order else len(order), r[0], r[1].lower()))
    return out


def police_sets():
    d = open(DISPATCH_PSIN, 'rb').read()
    sets = []
    key = struct.pack('<I', POLICE_VEHICLES_ROLE)
    i = d.find(key)
    while i != -1:
        if i % 8 == 0:  # the tables are 8-byte (role, set) pairs; jurisdictions can share a set
            v = struct.unpack_from('<I', d, i + 4)[0]
            if v not in sets:
                sets.append(v)
        i = d.find(key, i + 1)
    return sets


# What the live traces (larp-home/logs/full-trace.log, police-trace.log, 2026-12-07) showed the game do with a set.
SEEN = {
    0xE7E465F8: 'seen in game: Lowline and Montagne (jurisdiction 0x439D2706)',
    0x57AFA1C2: 'seen in game: Lowline (jurisdiction 0x0812EE80)',
    0xE4BA338E: 'seen in game: asked for jurisdiction 0x53D45990',
}


def cstr(s):
    return s.replace('\\', '').replace('"', '')


def main():
    st = styles()
    ps = police_sets()
    groups = list(dict.fromkeys(r[0] for r in st))
    with open(OUT, 'w', encoding='utf-8', newline='\n') as o:
        o.write('// VI Menu: Police & Emergency spawner data. Generated by tools/gen_emergency.py from the game dump; do not edit.\n')
        o.write('// styles: base model (id = murmur3 low 64 of the lower-case name) + the recipe combination the game\'s\n')
        o.write('// CPaletteIndexedRecipeTintsArray lists (common/00449000.xml); looks = joaat of the recipe names, applied in order.\n')
        o.write('// police_sets: population sets the dispatch data (data/1acfc000.psin) gives each jurisdiction for role\n')
        o.write('// 0x970DA494 (police vehicles); the game passes one at _CREATE_VEHICLE_ASYNC request +0x08. Game-derived: local only.\n')
        o.write('// SPDX-License-Identifier: GPL-3.0-or-later\n#pragma once\n#include <cstdint>\n')
        o.write('namespace vx::vi::vehicle::emergency {\n')
        o.write('struct style { const char *force; const char *label; const char *model; uint64_t id; uint32_t looks[3]; const char *recipes; };\n')
        o.write('inline constexpr const char *forces[] = {%s};\n' % ', '.join('"%s"' % cstr(g) for g in groups))
        o.write('inline constexpr style styles[] = {\n')
        for g, label, model, mid, recs in st:
            looks = [joaat(r) for r in recs] + [0] * (3 - len(recs))
            o.write('    {"%s", "%s", "%s", 0x%016Xull, {0x%08Xu, 0x%08Xu, 0x%08Xu}, "%s"},\n'
                    % (cstr(g), cstr(label), model, mid, looks[0], looks[1], looks[2], ' + '.join(recs)))
        o.write('};\n')
        o.write('inline constexpr uint32_t police_vehicles_role = 0x%08Xu;\n' % POLICE_VEHICLES_ROLE)
        o.write('struct pop_set { uint32_t set; const char *seen; };\n')
        o.write('inline constexpr pop_set police_sets[] = {\n')
        for s in ps:
            o.write('    {0x%08Xu, "%s"},\n' % (s, SEEN.get(s, 'unverified in game')))
        o.write('};\n}\n')
    print('%d styles in %d groups, %d police sets -> %s' % (len(st), len(groups), len(ps), OUT))


if __name__ == '__main__':
    main()
