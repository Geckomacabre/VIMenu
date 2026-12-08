"""vehicles.hpp and objects.hpp from fork-review/natives3 (vehicles3.json: class from the game's own vehicle catalogue;
objects3.json: props with categories). Ids are re-checked with murmur3 (gen_models.py)."""
import collections
import json
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from gen_models import murmur3_x64_128_low  # noqa: E402

N3 = 'fork-review/natives3/'
OUT = './'

VCLASS = {
    'sedan': 'Sedans', 'coupe': 'Coupes', 'sports': 'Sports', 'super': 'Super', 'muscle': 'Muscle', 'SUV': 'SUVs',
    'pickup': 'Pickups', 'off-road': 'Off-Road', 'van': 'Vans', 'motorcycle': 'Motorcycles', 'cycle': 'Cycles',
    'quad / ATV': 'Off-Road', 'truck': 'Trucks', 'industrial': 'Industrial', 'industrial (farm)': 'Industrial',
    'utility': 'Utility', 'emergency': 'Emergency', 'military': 'Military', 'military (helicopter)': 'Military',
    'military (jet)': 'Military', 'military (tank)': 'Military', 'transport (bus)': 'Buses', 'boat': 'Boats',
    'boat (personal watercraft)': 'Boats', 'helicopter': 'Helicopters', 'plane': 'Planes', 'trailer': 'Trailers',
    'unknown': 'Other',
}
VORDER = ['Sedans', 'Coupes', 'Sports', 'Super', 'Muscle', 'SUVs', 'Pickups', 'Off-Road', 'Vans', 'Motorcycles', 'Cycles',
          'Trucks', 'Industrial', 'Utility', 'Emergency', 'Military', 'Buses', 'Boats', 'Helicopters', 'Planes', 'Trailers', 'Other']


def cstr(s):
    return s.replace('\\', '').replace('"', '')


# Names the catalogue guessed that are no model in VI (HAS_MODEL_LOADED never turns true). Police cars are base
# models with a police population set: the Police & Emergency page (tools/gen_emergency.py).
NOT_MODELS = {'police'}

v = json.load(open(N3 + 'vehicles3.json', encoding='utf-8'))
rows, bad = [], []
for x in v:
    name = x['name']
    if name.lower() in NOT_MODELS:
        continue
    vid = int(x['id'], 16)
    if murmur3_x64_128_low(name.lower().encode()) != vid:
        cand = x.get('model_name_candidate')
        if cand and murmur3_x64_128_low(cand.lower().encode()) == int(x.get('model_id_candidate', '0x0'), 16):
            name, vid = cand, int(x['model_id_candidate'], 16)
        else:
            bad.append(name)
            continue
    cls = VCLASS.get(x['class'], 'Other')
    high = str(x.get('id_confidence', '')).startswith('high')
    rows.append((VORDER.index(cls), (x.get('display_name') or name).strip(), name, vid, cls, high))
rows.sort(key=lambda r: (r[0], r[1].lower()))
VORDER = [c for c in VORDER if any(r[4] == c for r in rows)]
with open(OUT + 'vehicles.hpp', 'w', encoding='utf-8', newline='\n') as o:
    o.write('// Vehicle models (fork-review/natives3/vehicles3.json): id = low 64 bits of MurmurHash3_x64_128(lower-case name, seed 0),\n')
    o.write('// class from the game\'s vehicle catalogue (tools/gen_models3.py). SPDX-License-Identifier: GPL-3.0-or-later\n#pragma once\n#include <cstdint>\n')
    o.write('namespace vx::trainer { struct vehicle_model { const char *name; uint64_t id; bool high; const char *label; const char *category; };\n')
    o.write('inline constexpr const char *vehicle_categories[] = {%s};\n' % ', '.join('"%s"' % c for c in VORDER))
    o.write('inline constexpr vehicle_model vehicle_models[] = {\n')
    for _, label, name, vid, cls, high in rows:
        o.write('    {"%s", 0x%016Xull, %s, "%s", "%s"},\n' % (cstr(name), vid, 'true' if high else 'false', cstr(label), cls))
    o.write('};\n}\n')

OCAT = {
    'containers': 'Containers', 'furniture': 'Furniture', 'doors / gates / fences': 'Doors, Gates & Fences', 'electronics': 'Electronics',
    'tools / garden / farm': 'Tools, Garden & Farm', 'small items / clutter': 'Small Items', 'drinks / glassware': 'Drinks',
    'food': 'Food', 'lights': 'Lights', 'vehicle parts': 'Vehicle Parts', 'sport / gym': 'Sport & Gym', 'signs / street': 'Signs & Street',
    'kitchen': 'Kitchen',
}
OORDER = ['Furniture', 'Containers', 'Doors, Gates & Fences', 'Electronics', 'Lights', 'Food', 'Drinks', 'Kitchen', 'Small Items',
          'Tools, Garden & Farm', 'Sport & Gym', 'Signs & Street', 'Vehicle Parts', 'Other']
ob = json.load(open(N3 + 'objects3.json', encoding='utf-8'))
orows = []
for x in ob:
    if x.get('confidence') == 'low':
        continue
    oid = int(x['id'], 16)
    if murmur3_x64_128_low(x['name'].lower().encode()) != oid:
        bad.append(x['name'])
        continue
    cat = OCAT.get(x['category'], 'Other')
    import re
    words = x['name'].split('_')
    if words[:2] == ['prop', 'am']:
        words = words[2:]
    elif words[:1] == ['prop']:
        words = words[1:]
    var = words.pop() if words and re.fullmatch(r'\d+[a-z]?', words[-1]) else ''
    label = ' '.join(w.capitalize() for w in words)
    if var:
        label += ' ' + (var.lstrip('0') or '0').upper()
    orows.append((OORDER.index(cat), label, x['name'], oid, cat))
seen = collections.Counter((r[0], r[1]) for r in orows)
orows = [(a, b if seen[(a, b)] == 1 else '%s (%s)' % (b, n), n, i, c) for a, b, n, i, c in orows]
orows.sort(key=lambda r: (r[0], r[1].lower()))
OORDER = [c for c in OORDER if any(r[4] == c for r in orows)]
with open(OUT + 'objects.hpp', 'w', encoding='utf-8', newline='\n') as o:
    o.write('// Props (fork-review/natives3/objects3.json, high and medium confidence): murmur3 model id, readable name, category\n')
    o.write('// (tools/gen_models3.py). SPDX-License-Identifier: GPL-3.0-or-later\n#pragma once\n#include <cstdint>\n')
    o.write('namespace vx::trainer { struct object_model { const char *name; uint64_t id; const char *label; const char *category; };\n')
    o.write('inline constexpr const char *object_categories[] = {%s};\n' % ', '.join('"%s"' % c for c in OORDER))
    o.write('inline constexpr object_model object_models[] = {\n')
    for _, label, name, oid, cat in orows:
        o.write('    {"%s", 0x%016Xull, "%s", "%s"},\n' % (cstr(name), oid, cstr(label), cat))
    o.write('};\n}\n')
print('vehicles', len(rows), collections.Counter(r[4] for r in rows))
print('objects', len(orows), collections.Counter(r[4] for r in orows))
print('id mismatches skipped', bad)
