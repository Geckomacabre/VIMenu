"""ped_models.inc regrouped from the game's own metadata (tools/gen_ped_groups.py).

Keys, models and labels are the ones ped_models.inc already has (chiev-vi's list, each key = model_id(name), 847
models). Only the groups change, and each group comes from the game, not from a guess:
- player_story000_00 / _01: the player models (RageForge category "Player"; body fr1 = Lucia, mr1 = Jason).
- cs_*: cutscene characters. Men or women by the body type their pieces are made for (mr1/mb1/mo1/mk1 male,
  fr1/fb1/fo1 female): RageForge's assembled peds (tools/rageforge_peds.tsv), else the piece names in its index
  (tools/cs_bodies.tsv: the head piece's body type). A cs_ model with no piece in the index goes to "Cutscene
  Characters (Not Sorted)" rather than being guessed from its name.
- Every other person model carries its sex in its own name (_m_NN / _f_NN, the game's naming), and a family prefix
  (ie_, com_, cmp_, csc_, css_, ho_, fro_, ag_, ex_, cti_, ft_, sfh_, aft_, ci_): mission, encounter and activity
  people, by sex.
- Animals by the class in their name: crm mammals, crb birds, crf fish, crc crustaceans, crr reptiles, cra
  amphibians, cri insects and spiders; the five a_c_ models by their species word.
The game's model table has no multiplayer (mp_) ped models, so there is no such group.

    py -I tools/gen_ped_groups.py      (from the repository root; rewrites ped_models.inc)
"""
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
INC = os.path.join(ROOT, 'ped_models.inc')
RF = os.path.join(ROOT, 'tools', 'rageforge_peds.tsv')
CS = os.path.join(ROOT, 'tools', 'cs_bodies.tsv')

# (label, description). The order is the menu's; animals last (ANIMALS_FROM is the first animal group).
GROUPS = [
    ('Story: Jason & Lucia', "Jason's and Lucia's player models."),
    ('Cutscene Characters: Men', 'Named story characters from the cutscenes (cs_), men by their body pieces.'),
    ('Cutscene Characters: Women', 'Named story characters from the cutscenes (cs_), women by their body pieces.'),
    ('Cutscene Characters (Not Sorted)',
     'Cutscene characters (cs_) with no body piece in the game index we read, so their sex is not known here.'),
    ('Mission & Encounter People: Men', 'People of missions, encounters and activities (ie_, com_, cmp_, csc_, ...), men.'),
    ('Mission & Encounter People: Women', 'People of missions, encounters and activities (ie_, com_, cmp_, csc_, ...), women.'),
    ('Mammals', 'Animals: mammals (crm_).'),
    ('Birds', 'Animals: birds (crb_).'),
    ('Fish', 'Animals: fish (crf_).'),
    ('Crabs & Crustaceans', 'Animals: crabs, crawfish and lobsters (crc_).'),
    ('Reptiles', 'Animals: alligators, snakes, turtles and lizards (crr_).'),
    ('Frogs & Toads', 'Animals: amphibians (cra_).'),
    ('Insects & Spiders', 'Animals: insects and spiders (cri_).'),
]
ANIMALS_FROM = 6
ANIMAL_PREFIX = {'crm': 6, 'crb': 7, 'crf': 8, 'crc': 9, 'crr': 10, 'cra': 11, 'cri': 12}
# The a_c_ models by their species word (the name says what it is).
A_C = {'a_c_bat_01': 6, 'a_c_goosecanada_01': 7, 'a_c_parrot_01': 7, 'a_c_turkeywild_01': 7, 'a_c_crawfish_01': 9,
       'a_c_alligator_01': 10}
MALE_BODY = {'mr1', 'mb1', 'mo1', 'mk1'}
FEMALE_BODY = {'fr1', 'fb1', 'fo1'}

ROW = re.compile(r'^\s*\{(0x[0-9A-F]+ull), "((?:[^"\\]|\\.)*)", "([a-z0-9_]+)", (\d+)\},\s*$')


def group_of(model, body):
    if model.startswith('player_'):
        return 0
    if model in A_C:
        return A_C[model]
    prefix = model.split('_', 1)[0]
    if prefix in ANIMAL_PREFIX:
        return ANIMAL_PREFIX[prefix]
    if prefix == 'cs':
        b = body.get(model, '')
        return 1 if b in MALE_BODY else 2 if b in FEMALE_BODY else 3
    if re.search(r'_m_\d+$', model):
        return 4
    if re.search(r'_f_\d+$', model):
        return 5
    sys.exit('no group for ' + model)


def main():
    body = {}
    for line in open(RF, encoding='utf-8'):
        if line.startswith('#') or not line.strip():
            continue
        f = line.rstrip('\n').split('\t')
        body[f[0]] = f[2] if len(f) > 2 else ''
    for line in open(CS, encoding='utf-8'):
        if line.startswith('#') or not line.strip():
            continue
        f = line.rstrip('\n').split('\t')
        if not body.get(f[0]):
            body[f[0]] = f[1]
    lines = open(INC, encoding='utf-8').read().split('\n')
    rows = []
    for line in lines:
        m = ROW.match(line)
        if m:
            rows.append((m.group(1), m.group(2), m.group(3)))
    if len(rows) < 800:
        sys.exit('ped_models.inc: only %d rows read' % len(rows))
    out = [(group_of(model, body), label, key, model) for key, label, model in rows]
    # Story first, then by group; inside a group mission people by family prefix, everything else by label.
    out.sort(key=lambda r: (r[0], r[3].split('_', 1)[0] if r[0] in (4, 5) else '', r[1].lower(), r[3]))
    with open(INC, 'w', encoding='utf-8', newline='\n') as o:
        o.write('// Every person and animal model of build 1794606036 with its 64-bit model key (all keys = model_id(name)).\n')
        o.write('// Keys, models and labels: chiev-vi (github.com/Lechefdev/chiev-vi, GPL-3.0) commit d74da52,\n')
        o.write('// samples/trainer/trainer_ped_models.inc (from nativedb/db/1794606036/names/ped_models.tsv).\n')
        o.write('// Groups: tools/gen_ped_groups.py, from the game\'s own metadata (see there). Generated: do not edit.\n')
        o.write('#pragma once\n#include <cstdint>\n')
        o.write('inline constexpr const char* kPedGroups[] = {%s};\n' % ', '.join('"%s"' % g[0] for g in GROUPS))
        o.write('inline constexpr const char* kPedGroupDesc[] = {%s};\n' % ', '.join('"%s"' % g[1].replace('"', '\\"') for g in GROUPS))
        o.write('inline constexpr int kPedFirstAnimalGroup = %d;\n' % ANIMALS_FROM)
        o.write('struct PedModelPick { std::uint64_t key; const char* name; const char* model; std::uint8_t group; };\n')
        o.write('inline constexpr PedModelPick kPedModels[] = {\n')
        for g, label, key, model in out:
            o.write('    {%s, "%s", "%s", %d},\n' % (key, label, model, g))
        o.write('};\n')
    counts = [sum(1 for r in out if r[0] == i) for i in range(len(GROUPS))]
    for (name, _), n in zip(GROUPS, counts):
        print('%-36s %d' % (name, n))
    print('total', len(out))


if __name__ == '__main__':
    main()
