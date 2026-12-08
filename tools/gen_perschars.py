"""perschars.hpp from fork-review/natives2/peds.json: every persistent character with a readable label and a category
(from its definition folder and name), sorted by category then label; plus the cutscene ped models (models2.json)."""
import collections
import json
import re
import sys

src = sys.argv[1] if len(sys.argv) > 1 else 'fork-review/natives2/peds.json'
out = sys.argv[2] if len(sys.argv) > 2 else './perschars.hpp'
models = 'fork-review/natives2/models2.json'

ORDER = ['Story Characters', 'Player Scenarios', 'Police & Military', 'Security & Guards', 'Criminals & Gangs', 'Dancers & Clubs',
         'Bar & Restaurant Staff', 'Shop Clerks', 'Hotel & Service Staff', 'Medical', 'Workers & Drivers', 'Residents & Ambient',
         'Animals', 'Other']


def has(n, *words):
    return any(re.search(r'(^|_)' + w + r'(s)?(_|\d|$)', n) for w in words)


def category(n, folders):
    f = ' '.join(folders)
    if n in ('player_jason', 'player_lucia'):
        return 'Story Characters'
    if 'player' in folders:
        return 'Player Scenarios'
    if 'unique' in folders or ('_' not in n and not has(n, 'dog', 'cat')):
        return 'Story Characters'
    if 'animals' in f or (has(n, 'dog', 'cat', 'animal', 'cow', 'horse', 'alligator', 'bird', 'pig', 'chicken', 'rooster', 'goat',
                               'flamingo', 'dolphin', 'shark', 'pen') and not has(n, 'staff', 'guard', 'clerk', 'worker', 'keeper')):
        return 'Animals'
    if 'military' in folders or 'coastguardstation' in folders or 'correctional' in folders or has(
            n, 'police', 'cop', 'sheriff', 'military', 'soldier', 'army', 'coastguard', 'swat', 'trooper', 'officer', 'marine', 'navy'):
        return 'Police & Military'
    if has(n, 'guard', 'security', 'bouncer', 'patrol', 'checkpoint', 'doorman'):
        return 'Security & Guards'
    if 'criminal' in f or 'cockfightingring' in folders or has(n, 'gang', 'dealer', 'thug', 'goon', 'cartel', 'smuggler', 'criminal',
                                                                'enforcer', 'hitman', 'prisoner', 'inmate', 'biker'):
        return 'Criminals & Gangs'
    if 'stripclub' in f or 'luv' in folders or 'vault_club' in folders or has(n, 'dancer', 'stripper', 'dj', 'club', 'stripclub'):
        return 'Dancers & Clubs'
    if 'bar_staff' in folders or has(n, 'bartender', 'barman', 'waiter', 'waitress', 'bar', 'chef', 'cook', 'restaurant', 'server'):
        return 'Bar & Restaurant Staff'
    if 'shop_clerks' in folders or has(n, 'clerk', 'cashier', 'vendor', 'kiosk', 'shopkeeper', 'store', 'shop'):
        return 'Shop Clerks'
    if has(n, 'doctor', 'nurse', 'paramedic', 'medic', 'surgeon') or 'hospital' in folders:
        return 'Medical'
    if 'hotel' in f or 'services' in folders or 'facilities_service' in folders or 'condos' in folders or has(
            n, 'concierge', 'receptionist', 'housekeeper', 'housekeeping', 'cleaner', 'cleaning', 'valet', 'attendant', 'staff', 'teller',
            'advisor', 'manager', 'desk', 'janitor', 'maid', 'hairdresser', 'artist', 'instructor', 'trainer'):
        return 'Hotel & Service Staff'
    if 'construction' in f or 'industrial' in f or 'trucks' in folders or 'airport_workers' in folders or 'warehouse' in f or has(
            n, 'worker', 'construction', 'digger', 'driver', 'mechanic', 'operator', 'foreman', 'farmer', 'pilot', 'captain', 'crew',
            'labourer', 'laborer', 'dockworker', 'engineer', 'mule', 'bus', 'train', 'trucker', 'fisherman', 'shoreman'):
        return 'Workers & Drivers'
    if 'residents' in folders or 'apartments' in folders or has(n, 'resident', 'hobo', 'homeless', 'nudist', 'patron', 'tourist',
                                                                 'customer', 'enthusiast', 'fan', 'spectator', 'guest', 'visitor', 'local'):
        return 'Residents & Ambient'
    return 'Other'


CODE = re.compile(r'^([a-z]{1,3}|[a-z]{1,4}\d+[a-z]?|\d+[a-z]?)$')


def label(name):
    toks = name.split('_')
    i = 0
    while i < min(3, len(toks) - 1) and CODE.match(toks[i].lower()) and toks[i].lower() not in ('dog', 'cat', 'bar', 'gym', 'cop', 'dj', 'bus', 'the', 'zoo', 'spa', 'van', 'car', 'pen', 'big', 'old', 'red', 'hot', 'ice', 'sun', 'sea', 'art', 'tow', 'tip', 'mud', 'fan'):
        i += 1
    code = '_'.join(toks[:i])
    words = [t if t.isupper() and len(t) > 1 else t.capitalize() for t in toks[i:] if t]
    return ' '.join(words) or name, code


d = json.load(open(src, encoding='utf-8'))
rows = []
for p in d['perschars']:
    if not p.get('name'):
        continue
    n = p['name']
    clean = ''.join(ch for ch in n if ch.isalnum() or ch in '_-. ')
    folders = [x.lower() for path in (p.get('paths') or []) for x in path.replace('\\', '/').split('/')[:-1]]
    used = sum((p.get('script_uses') or {}).values())
    cat = category(n.lower(), folders)
    lab, code = label(clean)
    rows.append([ORDER.index(cat), lab, clean, int(p['hash'], 16) & 0xFFFFFFFF, used, cat, code])
# the same label twice in a category: add the area code
seen = collections.Counter((r[0], r[1]) for r in rows)
for r in rows:
    if seen[(r[0], r[1])] > 1 and r[6]:
        r[1] = '%s (%s)' % (r[1], r[6].upper().replace('_', ' '))
rows.sort(key=lambda r: (r[0], r[4] == 0, r[1].lower()))
ORDER = [c for c in ORDER if any(r[5] == c for r in rows)]

m = json.load(open(models, encoding='utf-8'))
cs = [x for x in m.get('peds', []) if x['name'].lower().startswith('cs_')]

with open(out, 'w', encoding='utf-8', newline='\n') as o:
    o.write('// Persistent-character definitions (fork-review/natives2/peds.json): definition name, joaat32 of the lower-case name, script\n')
    o.write('// uses, readable label and category (tools/gen_perschars.py, from the definition folder and name). Sorted by category,\n')
    o.write('// script-used first, then label. SPDX-License-Identifier: GPL-3.0-or-later\n#pragma once\n#include <cstdint>\n')
    o.write('namespace vx::trainer { struct perschar { const char *name; uint32_t hash; int uses; const char *label; const char *category; };\n')
    o.write('inline constexpr const char *perschar_categories[] = {%s};\n' % ', '.join('"%s"' % c for c in ORDER))
    o.write('inline constexpr perschar perschars[] = {\n')
    for _, lab, n, h, u, cat, _ in rows:
        o.write('    {"%s", 0x%08Xu, %d, "%s", "%s"},\n' % (n, h, u, lab.replace('"', ''), cat))
    o.write('};\n')
    o.write('// Cutscene ped models (models2.json, medium confidence): model ids for SET_PLAYER_MODEL ("Become").\n')
    o.write('struct ped_model { const char *name; uint64_t id; const char *label; };\ninline constexpr ped_model cutscene_models[] = {\n')
    for x in cs:
        o.write('    {"%s", 0x%sull, "%s"},\n' % (x['name'], x['id'][2:].upper(), ' '.join(t.capitalize() for t in x['name'][3:].split('_'))))
    o.write('};\n}\n')
c = collections.Counter(r[5] for r in rows)
print(len(rows), [(k, c[k]) for k in ORDER], 'cutscene', len(cs))
for k in ORDER:
    print(k, '|', ' ; '.join(['%s <- %s' % (r[1], r[2]) for r in rows if r[5] == k][:6]))
