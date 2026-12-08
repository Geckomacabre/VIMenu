"""weapons.hpp from fork-review/natives2/weapons2.json: category and readable name from the WEAPONSPEC_<CLASS>_<MODEL>_<VARIANT> names."""
import json

CLASS = {
    'PISTOL': ('Handguns', 'Pistol'), 'REVOLVER': ('Handguns', 'Revolver'),
    'SMG': ('SMGs', 'SMG'), 'SHOTGUN': ('Shotguns', 'Shotgun'),
    'AUTORIFLE': ('Assault Rifles', 'Rifle'), 'TACRIFLE': ('Rifles', 'Rifle'),
    'SNIPER': ('Sniper Rifles', 'Sniper Rifle'), 'HEAVY': ('Heavy', ''), 'LAUNCHED': ('Launchers', ''),
    'THROWN': ('Throwables', ''), 'MELEE': ('Melee', ''), 'TOOL': ('Tools', ''), 'SPECIAL': ('Special', ''),
    'SPORTS': ('Special', ''),
}
ORDER = ['Handguns', 'SMGs', 'Shotguns', 'Assault Rifles', 'Rifles', 'Sniper Rifles', 'Heavy', 'Launchers', 'Throwables', 'Melee',
         'Tools', 'Special']
WORDS = {
    'PUMPACTION': 'Pump Action', 'COMBATPDW': 'Combat PDW', 'FIFTYCAL': '.50 Cal', 'GPMG': 'GPMG', 'COMBATMG': 'Combat MG',
    'COMPACTGL': 'Compact Grenade Launcher', 'RPG': 'RPG', 'SPEARGUN': 'Speargun', 'SBS': 'Short-Barrel', 'CROWBAR': 'Crowbar',
    'HAMMERLADY': 'Lady Hammer', 'SPADE': 'Spade', 'POOLCUE': 'Pool Cue', 'PIPEWRENCH': 'Pipe Wrench', 'GOLFCLUB': 'Golf Club',
    'KNUCKLE': 'Brass Knuckles', 'SWITCHBLADE': 'Switchblade', 'STUNGUN': 'Stun Gun', 'FISHINGROD': 'Fishing Rod', 'SEMIAUTO': 'Semi-Auto',
    'E75W': 'E75W', 'MOLOTOV': 'Molotov', 'FLASHBANG': 'Flashbang', 'GRENADE': 'Grenade', 'BOMB': 'Bomb', 'BULLPUP': 'Bullpup',
}
VARIANT = {'DEFAULT': '', 'SHORT': 'Short', 'ADV': 'Advanced', 'BURST': 'Burst', 'AUTO': 'Auto', 'HOMING': 'Homing', 'METAL': 'Metal',
           'FILLET': 'Fillet', 'FIXED': 'Fixed Blade', 'SWITCHBLADE': 'Switchblade', '01A': '', '01': ''}


def pretty(spec):
    parts = spec.split('_')[1:]
    cls = parts[0]
    cat, noun = CLASS.get(cls, (None, ''))
    if cat is None:
        return None, None
    model = parts[1] if len(parts) > 1 else ''
    variant = '_'.join(parts[2:])
    m = WORDS.get(model, model.title())
    if cls == 'LAUNCHED' and model == 'GRENADE':
        m, noun = 'Grenade Launcher', ''
    if cls == 'MELEE' and model == 'KNIFE':
        m = 'Knife'
    name = (m + (' ' + noun if noun and noun.lower() not in m.lower() else '')).strip()
    v = VARIANT.get(variant, variant.replace('_', ' ').title())
    if v:
        name += ' (' + v + ')'
    return cat, name


w = json.load(open('fork-review/natives2/weapons2.json', encoding='utf-8'))
uses = {int(x['hash'], 16) & 0xFFFFFFFF: sum((x.get('uses') or {}).values()) for x in w['script_weapons']}
names = {}
for x in w['catalogue_all_weaponspec_names']:
    names[int(x['hash'], 16) & 0xFFFFFFFF] = x['name']
for x in w['script_weapons']:
    if x.get('name'):
        names[int(x['hash'], 16) & 0xFFFFFFFF] = x['name']
rows = []
for h, spec in names.items():
    cat, name = pretty(spec)
    if cat:
        rows.append((ORDER.index(cat), name, h, cat, uses.get(h, 0)))
rows.sort()
with open('./weapons.hpp', 'w', encoding='utf-8', newline='\n') as o:
    o.write('// Weapons (joaat32("WEAPONSPEC_..."), fork-review/natives2/weapons2.json) by category, readable names made from the spec\n')
    o.write('// (tools/gen_weapons.py); animal attack weapons left out. SPDX-License-Identifier: GPL-3.0-or-later\n#pragma once\n#include <cstdint>\n')
    o.write('namespace vx::trainer { struct weapon_hash { uint32_t hash; int uses; const char *name; const char *category; };\n')
    o.write('inline constexpr const char *weapon_categories[] = {%s};\n' % ', '.join('"%s"' % c for c in ORDER))
    o.write('inline constexpr weapon_hash weapon_hashes[] = {\n')
    for _, name, h, cat, u in rows:
        o.write('    {0x%08Xu, %d, "%s", "%s"},\n' % (h, u, name, cat))
    o.write('};\n}\n')
print(len(rows))
for r in rows[:12]:
    print(r[3], '|', r[1])
