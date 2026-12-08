"""cheats.hpp from fork-review/natives3/cheats.json: the game's 61 cheats (id = joaat(name)), readable name, pad sequence."""
import json
d = json.load(open('fork-review/natives3/cheats.json', encoding='utf-8'))['cheats']
NAMES = {'playercash': 'Add Money ($250,000)', 'playerammoall': 'Player Ammo All', 'playerammoinfinite': 'Player Ammo Infinite',
         'playerbodyarmor': 'Player Body Armor', 'playerparachute': 'Player Parachute', 'playerrocketlauncher': 'Player Rocket Launcher',
         'worldboombottles': 'World Boom Bottles', 'vehicle_spawn_carbonrs': 'Vehicle Spawn Carbon RS',
         'vehicle_spawn_p996_lazer': 'Vehicle Spawn P-996 Lazer', 'vehicle_spawn_speeder_700gt': 'Vehicle Spawn Speeder 700GT',
         'world_anim_postfx_mod_0': 'Screen Effect 0'}
for i in range(1, 16):
    NAMES['world_anim_postfx_mod_%d' % i] = 'Screen Effect %d' % i
rows = []
for c in d:
    seq = ''.join({'UP': 'U', 'DOWN': 'D', 'LEFT': 'L', 'RIGHT': 'R'}.get(s, '?') for s in (c.get('pad_sequence') or []))
    exact = c.get('sequence_status') == 'exact' and seq and '?' not in seq
    label = NAMES.get(c['name'], ' '.join(w.capitalize() for w in c['name'].split('_')))
    rows.append((c['name'] != 'playercash', not exact, c.get('category') or '', label, c['name'], int(c['id'], 16), seq, exact))
rows.sort()
with open('./cheats.hpp', 'w', encoding='utf-8', newline='\n') as o:
    o.write('// The game\'s own cheats (fork-review/natives3/cheats.json): entered with the phone out, LB+RB held, then the D-pad\n')
    o.write('// sequence (U/D/L/R). tools/gen_cheats.py. SPDX-License-Identifier: GPL-3.0-or-later\n#pragma once\n#include <cstdint>\n')
    o.write('namespace vx::trainer { struct cheat { const char *name; uint32_t id; const char *label; const char *category; const char *seq; bool exact; };\n')
    o.write('inline constexpr cheat cheats[] = {\n')
    for _, _, cat, label, name, cid, seq, exact in rows:
        o.write('    {"%s", 0x%08Xu, "%s", "%s", "%s", %s},\n' % (name, cid, label, cat, seq, 'true' if exact else 'false'))
    o.write('};\n}\n')
print(len(rows), sum(r[7] for r in rows))
for r in rows[:8]: print(r[3], r[6], r[7])
