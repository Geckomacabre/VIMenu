"""Makes vimenu_anims.txt (VI Menu > Emotes) from the game's animation archive, already unpacked.

usage: python gen_anims.py <unpacked anim.rpf folder> <out: vimenu_anims.txt>

The folder is anim.rpf unpacked one nested archive a folder (*_rpf), each with an _entries.tsv listing its files
(name, ..., name_hash, ...). Each file is a clip dictionary. Its name is a string inside it whose joaat is the entry's
name_hash; its clips are the "pack:/<clip>.clip" strings. A dictionary whose name is not found is written by its hash,
"#xxxxxxxx". Dictionaries without clips are left out. Output: one dictionary a line, "dictionary<TAB>clip<TAB>clip...",
sorted. Game data: keep the result on your own machine.
"""
import csv
import glob
import os
import re
import sys
import time


def joaat(s: str) -> int:
    h = 0
    for c in s.encode():
        h = (h + c) & 0xFFFFFFFF
        h = (h + (h << 10)) & 0xFFFFFFFF
        h ^= h >> 6
    h = (h + (h << 3)) & 0xFFFFFFFF
    h ^= h >> 11
    return (h + (h << 15)) & 0xFFFFFFFF


NAME = re.compile(rb"[a-z0-9_][a-z0-9_@\-.]{3,}")
CLIP = re.compile(rb"pack:/([^\x00]{1,200}?)\.clip\x00")


def dict_name(data: bytes, want: int):
    for m in NAME.finditer(data):
        s = m.group().decode()
        if "@" not in s and "_" not in s:
            continue
        # The match can start a character early ("@name"): try it, then without leading '@'.
        for k in range(len(s)):
            if joaat(s[k:]) == want:
                return s[k:]
            if s[k] != "@":
                break
    return None


def main() -> int:
    if len(sys.argv) != 3:
        print(__doc__)
        return 2
    root, out = sys.argv[1], sys.argv[2]
    t0 = time.time()
    dicts = {}
    files = named = 0
    for tsv in glob.glob(os.path.join(root, "*", "_entries.tsv")):
        folder = os.path.dirname(tsv)
        with open(tsv, newline="") as f:
            for row in csv.DictReader(f, delimiter="\t"):
                if not row.get("name_hash") or not row["name"].endswith(".bin"):
                    continue
                path = os.path.join(folder, row["name"])
                if not os.path.exists(path):
                    continue
                want = int(row["name_hash"], 16)
                with open(path, "rb") as g:
                    data = g.read()
                files += 1
                name = dict_name(data, want)
                named += name is not None
                clips = {m.group(1).decode("ascii", "replace") for m in CLIP.finditer(data)}
                dicts.setdefault(name or "#%08x" % want, set()).update(clips)
                if files % 5000 == 0:
                    print(f"{files} files, {named} named, {time.time() - t0:.0f} s", flush=True)
    kept = {d: c for d, c in dicts.items() if c}
    with open(out, "w", encoding="utf-8", newline="\n") as f:
        f.write("// VI Menu animation list (tools/gen_anims.py): dictionary<TAB>clip<TAB>clip..., #xxxxxxxx = name not known\n")
        for d in sorted(kept):
            f.write(d + "\t" + "\t".join(sorted(kept[d])) + "\n")
    print(f"{files} files, {named} named; {len(kept)} dictionaries with {sum(map(len, kept.values()))} clips written "
          f"to {out} in {time.time() - t0:.0f} s")
    return 0


if __name__ == "__main__":
    sys.exit(main())
