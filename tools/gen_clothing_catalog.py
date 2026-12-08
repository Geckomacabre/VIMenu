"""Clothing item catalog for VI Menu, from the game's appearance tint database (build b99f876b).

Source: GTA6-dump/data/1af4b000.stored. The dump tool could not inflate it ("did not read; stored bytes"): the entry is
N zlib parts of 0x10000 bytes each, then the last part stored raw, aligned to the end of the entry. This script decodes it
in memory (nothing is written next to the dump).

The decoded file is a PSO ("PSIN" + LSCH schema). Its root (struct 0xA29CFCD8) holds two hash maps:
  map 1 at root+0x00: u32 item key -> struct 0xBD8EE89E (0x20 bytes), 11171 entries
      +0x00 u32  swatch colour, 0xAABBGGRR (the UI colour chip of this colourway)
      +0x08 u64  (0x3FB6F8A9) mostly 0
      +0x10 u64  pointer to a tint palette (struct 0x36ECFC5F, 0x58 bytes: 5 u64 texture hashes + 7 RGBA colours);
                 encoding (offset << 20) | block, 0 = no palette
      +0x18 u32  material / fabric key into map 2 (0 = none)
      +0x1C u32  flags enum (0x4B621302)
  map 2 at root+0x10: u32 material key -> struct 0x941A04BD (shader hash, kind, two floats), about 100 entries
The maps are swiss tables: blocks of 1024 (map 1) / 8 (map 2) groups, each group = 16 control bytes (key & 0x7F, 0x80 =
empty) + 16 slots. Home group = (key >> 7) & (groups - 1); full groups spill into the next ones.

The u32 key is the item half of the 8-byte appearance key {u32 item, u32 variant} that _0x702229C7017811F7 (add/replace
item in an appearance request) takes: 15 of the 22 item literals the scripts build with native.ysc.cs func_02151F are in
this map (0x30860462 and 0xB825F7B9 go straight to 702229C7), and so are all 11 store purchases and the 3 browsed store
items of the live capture (clothes2.md). Missing literals: 0x12CD39F1 0x3023C5CD 0x38FB6AFE 0x41102F7B 0x8B5C736E
0xA4D436FA 0xDDAD5194, so this is a tint table that covers most appearance items, not the full list (untinted pieces,
maybe hair, can be absent). 1926 keys have no swatch and 3706 no palette; not every key is proven to be clothing.
The variant half defaults to joaat("base") = 0x44E21C90 (func_02151F); the item's own variant list comes at run time from
_0x8A7A172421D89484(0, item) -> int array (first entry, else "base").

The data does not say which slot an item goes in or which model it fits: that table is in none of the decoded psin,
rbf or .stored entries (the 2037 data/*.bin entries are still undecoded and were not searched). Those columns are filled only where a live capture classified the item (KNOWN below); the menu has to ask the game
(_0xDD880D8F2B9452E2(item) -> slot hash, the joaat plural noun that _0xE046A2B252AF148F takes and worn records carry at
+8: scripts compare its result with masks 0x7505EF42 and bras 0xA997270C; _0x8822848B713C385E(ped, item) != 0 -> fits
that ped's model).

usage: python gen_clothing_catalog.py [dump_root] [out_tsv]
       python gen_clothing_catalog.py --hpp [in_tsv] [out_hpp]   (the menu's item list, vi_clothing_data.hpp, from the tsv)

vi_clothing_data.hpp is game-derived: it stays out of the public repo (VIMenu-public/.gitignore); vi_clothes.hpp builds
without it (the Clothing picker then says the list is missing).
"""
import os
import struct
import sys
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
HPP = len(sys.argv) > 1 and sys.argv[1] == '--hpp'
ARGS = sys.argv[2:] if HPP else sys.argv[1:]
TSV = os.path.join(HERE, '..', 'research', 'clothing_catalog.tsv')
if HPP:
    TSV = ARGS[0] if ARGS else TSV
    OUT = ARGS[1] if len(ARGS) > 1 else os.path.join(HERE, '..', 'vi_clothing_data.hpp')
else:
    DUMP = ARGS[0] if ARGS else 'GTA6-dump/'
    OUT = ARGS[1] if len(ARGS) > 1 else TSV

ENTRY = '1af4b000.stored'
BASE_VARIANT = 0x44E21C90  # joaat("base")


def joaat(s):
    h = 0
    for c in s.lower().encode():
        h = (h + c) & 0xFFFFFFFF
        h = (h + (h << 10)) & 0xFFFFFFFF
        h ^= h >> 6
    h = (h + (h << 3)) & 0xFFFFFFFF
    h ^= h >> 11
    return (h + (h << 15)) & 0xFFFFFFFF


# Items classified from the 2026-11-27 store capture (fork-review/clothes2/clothes2.md) and script literals.
KNOWN = {
    0x507530ED: ('hats', 'store capture: headwear flag 0xA40C2AD1 + head slot 0 set'),
    0x7641DBFB: ('upper', 'store capture: upper flag 0x6B1510E2'),
    0x9319F3EA: ('upper', 'store capture: upper flag 0x6B1510E2'),
    0x711EBC42: ('lower', 'store capture: lower flag 0x186C51D3'),
    0x88F03659: ('lower', 'store capture: lower flag 0x186C51D3'),
    0x8B4E776F: ('lower', 'store capture: lower flag 0x186C51D3'),
    0xC04B24AA: ('lower', 'store capture: lower flag 0x186C51D3'),
    0x30860462: ('', 'script literal {item, base} -> 702229C7 (0x71FB4CD86CA79011.ysc.cs:194576)'),
    0xB825F7B9: ('', 'script literal {item, base} -> 702229C7 (0x71FB4CD86CA79011.ysc.cs:194602)'),
}

COLOURS = [  # rough names for the swatch, so a menu row can say "Black" instead of a hash
    ('black', (20, 20, 20)), ('charcoal', (55, 55, 55)), ('grey', (128, 128, 128)), ('light grey', (190, 190, 190)),
    ('white', (240, 240, 240)), ('red', (190, 30, 30)), ('maroon', (110, 25, 30)), ('orange', (230, 120, 40)),
    ('yellow', (230, 200, 50)), ('mustard', (180, 150, 50)), ('olive', (110, 110, 50)), ('green', (50, 140, 60)),
    ('dark green', (30, 70, 40)), ('teal', (40, 120, 120)), ('blue', (40, 80, 180)), ('navy', (30, 40, 80)),
    ('light blue', (130, 170, 220)), ('purple', (110, 50, 140)), ('pink', (230, 140, 170)), ('brown', (110, 70, 40)),
    ('tan', (190, 150, 100)), ('beige', (215, 200, 170)),
]


def colour_name(abgr):
    if abgr >> 24 == 0:
        return 'none'
    r, g, b = abgr & 0xFF, (abgr >> 8) & 0xFF, (abgr >> 16) & 0xFF
    return min(COLOURS, key=lambda c: sum((x - y) ** 2 for x, y in zip((r, g, b), c[1])))[0]


def read_entry(root):
    tsv = os.path.join(root, 'data', '_entries.tsv')
    want = None
    for line in open(tsv, encoding='utf-8'):
        f = line.rstrip('\n').split('\t')
        if f[0] == ENTRY:
            want = int(f[4])
    if want is None:
        raise SystemExit(f'{ENTRY} not in {tsv}')
    b = open(os.path.join(root, 'data', ENTRY), 'rb').read()
    out = bytearray()
    pos = 0
    while pos < len(b) and len(out) < want:
        q = pos
        while q < len(b) and b[q] == 0 and q - pos < 16:
            q += 1
        d = zlib.decompressobj()
        try:
            chunk = d.decompress(b[q:q + 0x20000])
            if d.eof:
                out += chunk
                pos = q + min(0x20000, len(b) - q) - len(d.unused_data)
                continue
        except zlib.error:
            pass
        need = want - len(out)  # the last part is stored raw, aligned to the end of the entry
        out += b[len(b) - need:] if len(b) - pos >= need else b[pos:] + bytes(need - (len(b) - pos))
        break
    if len(out) != want or out[:4] != b'PSIN':
        raise SystemExit(f'decode failed: {len(out)} of {want} bytes')
    return bytes(out)


def psin_blocks(b):
    hdr, pos = [], 8
    while b[pos + 8:pos + 16] == b'\xaa' * 8:
        hdr.append(struct.unpack_from('<II', b, pos))
        pos += 16
    while b[pos] == 0x70:
        pos += 1
    blocks = []
    for t, size in hdr:
        pos = (pos + 15) & ~15
        blocks.append((t, pos, size))
        pos += size
    return blocks


def swiss(b, start, groups, slot_size):
    for g in range(groups):
        o = start + g * (16 + 16 * slot_size)
        ctl = b[o:o + 16]
        for k in range(16):
            if ctl[k] & 0x80:
                continue
            e = o + 16 + k * slot_size
            key = struct.unpack_from('<I', b, e)[0]
            assert key & 0x7F == ctl[k], hex(key)  # (group = home group, or a later one after probing)
            yield key, e


def main():
    b = read_entry(DUMP)
    blocks = {t: (pos, size) for t, pos, size in psin_blocks(b)}
    start, size = blocks[0x101]  # map 1 groups: 16 + 16 * 0x28 = 0x290 bytes
    items = []
    for key, e in swiss(b, start, size // 0x290, 0x28):
        colour, _z, extra, palette, material, flags = struct.unpack_from('<IIQQII', b, e + 8)
        items.append((key, colour, extra, palette, material, flags))
    items.sort()
    os.makedirs(os.path.dirname(os.path.abspath(OUT)), exist_ok=True)
    with open(OUT, 'w', encoding='utf-8', newline='\n') as w:
        w.write('# VI clothing/appearance item keys from GTA6-dump/data/1af4b000 (tint DB), build b99f876b. '
                'Generated by tools/gen_clothing_catalog.py.\n')
        w.write('# key for _0x702229C7017811F7 = u64 (item | variant << 32); fallback variant joaat("base") 0x44E21C90, '
                'item variants at run time: _0x8A7A172421D89484(0, item).\n')
        w.write('# slot/models are empty unless known from a capture: classify at run time: _0xDD880D8F2B9452E2(item) = slot hash (joaat plural noun), _0x8822848B713C385E(ped, item) != 0 = fits the model. Not the full item list (15 of 22 script literals found).\n')
        w.write('slot\titem\tfallback_variant\tvariants\tswatch_abgr\tswatch_name\ttint_palette\tmaterial\tflags\tname\tmodels\tnote\n')
        for key, colour, extra, palette, material, flags in items:
            slot, note = KNOWN.get(key, ('', ''))
            w.write('\t'.join([
                slot, f'0x{key:08X}', f'0x{BASE_VARIANT:08X}', 'runtime', f'0x{colour:08X}', colour_name(colour),
                'yes' if palette else 'no', f'0x{material:08X}' if material else '', str(flags), '', '', note,
            ]) + '\n')
    print(f'{len(items)} items -> {OUT}')


def write_hpp(tsv, out):
    """The menu's list: every item key with its swatch colour and colour name, in key order."""
    names = ['none'] + [c[0] for c in COLOURS]
    rows = []
    for line in open(tsv, encoding='utf-8'):
        if line.startswith('#') or line.startswith('slot\t'):
            continue
        f = line.rstrip('\n').split('\t')
        if len(f) < 6:
            continue
        rows.append((int(f[1], 16), int(f[4], 16), names.index(f[5]) if f[5] in names else 0))
    rows.sort()
    with open(out, 'w', encoding='utf-8', newline='\n') as w:
        w.write("// VI Menu clothing data: the appearance item keys of the game's tint database (build b99f876b) with their\n"
                '// swatch colour. Generated by tools/gen_clothing_catalog.py --hpp from research/clothing_catalog.tsv.\n'
                '// Game-derived: local only (kept out of the public repo). Slot and fit come from the game at run time.\n'
                '// SPDX-License-Identifier: GPL-3.0-or-later\n'
                '#pragma once\n#include <cstddef>\n#include <cstdint>\n'
                'namespace vx::vi::clothing_data {\n'
                '// key: the item half of the appearance key {u32 item, u32 variant}; swatch: 0xAABBGGRR (alpha 0 = none);\n'
                "// colour: index into colours (the swatch's nearest name).\n"
                'struct piece { uint32_t key; uint32_t swatch; uint8_t colour; };\n')
        w.write('inline constexpr const char *colours[] = {' + ', '.join('"%s"' % n for n in names) + '};\n')
        w.write('inline constexpr piece pieces[] = {\n')
        for key, sw, c in rows:
            w.write('    {0x%08Xu, 0x%08Xu, %d},\n' % (key, sw, c))
        w.write('};\n'
                'inline constexpr size_t piece_count = sizeof(pieces) / sizeof(pieces[0]);\n'
                '} // namespace vx::vi::clothing_data\n')
    print(f'{len(rows)} items -> {out}')


if __name__ == '__main__':
    if HPP:
        write_hpp(TSV, OUT)
    else:
        main()
