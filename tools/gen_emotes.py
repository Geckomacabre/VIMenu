"""Makes vimenu_emote_names.txt (VI Menu > Emotes, by name) from vimenu_anims.txt.

usage: python gen_emotes.py <vimenu_anims.txt> <out: vimenu_emote_names.txt>

The game names its animations by where they come from ("ambient@scenarios@lean@railing@onright@cellphone@male_a@
average@base"). This picks the ones that make an emote (the poses people hold in the world, item use, dances,
gestures) and gives each a plain name ("Lean On Railing, Phone (Right Side, Male)") and a category. Output: one emote
a line, "category<TAB>name<TAB>dictionary<TAB>clip", categories in menu order, names sorted in each. Made from game
data: keep the result on your own machine, beside vimenu.asi.
"""
import re
import sys
from collections import OrderedDict, defaultdict

CATEGORIES = [
    "Dancing", "Gestures", "Leaning", "Sitting", "Lying Down", "Kneeling & Crouching", "Smoking", "Drinking",
    "Eating", "Phone & Camera", "Exercise", "Reading & Devices", "Carrying & Tools", "Scared", "Drunk & Passed Out",
    "Holding Items", "Other Poses", "Animals",
]

# ---------------------------------------------------------------- words for the '@' parts of a pose's name

VERB = {
    "lean": "Lean", "sit": "Sit", "sitting": "Sit", "lying": "Lie", "kneel": "Kneel", "cower": "Cower",
    "stand": "Stand", "standing": "Stand", "crouch": "Crouch", "perched": "Perch", "rest": "Rest",
}
PLACE = {
    "bar": "Bar", "railing": "Railing", "rail": "Railing", "wall": "Wall", "counter": "Counter", "booth": "Booth",
    "stage": "Stage", "chair": "Chair", "bench": "Bench", "barstool": "Bar Stool", "sofa": "Sofa",
    "beachchair": "Beach Chair", "beachchair_noarms": "Beach Chair", "cabanabed": "Cabana Bed", "ground": "Ground",
    "steps": "Steps", "table": "Table", "armchair": "Armchair", "ledge": "Ledge", "on_ledge": "Ledge",
    "post": "Post", "chainlinkfence": "Fence", "coffeetable": "Coffee Table", "chairmuskoka": "Deck Chair",
    "bus": "Bus Stop", "vehicle": "Car", "warehouseshelf": "Shelf", "tyre": "Tyre", "couch": "Couch",
    "rest_couch": "Couch", "stool": "Stool", "car": "Car", "hood": "Car Hood", "fence": "Fence",
}
# How the pose is held: shown in brackets after the name.
HOW = {
    "leanback": "Leaning Back", "leanforward": "Leaning Forward", "legscrossed": "Legs Crossed",
    "feettogether": "Feet Together", "facedown": "Face Down", "faceup": "Face Up", "on_back": "On Back",
    "onleft": "Left Side", "onright": "Right Side", "handsontable": "Hands On Table", "flat": "Flat",
    "gangvibe": "Gang Style", "interested": "Interested", "happy": "Happy", "exhausted": "Exhausted",
    "injured": "Injured", "homeless": "Homeless", "vip": "VIP", "aggressive": "Aggressive", "agitated": "Agitated",
    "backonwall": "Back To Wall", "withback": "With Back", "lkneeup": "Knee Up", "elongated": "Stretched Out",
    "heldatside": "At Side", "atbar": "At Bar", "attable": "At Table", "lside": "Left Side", "rside": "Right Side",
    "sexy": "Sexy", "drunk": "Drunk", "forward": "Leaning Forward",
}
# What the person does: joined after the place.
DO = {
    "cellphone": "Phone", "voicecall": "Phone Call", "voicecallurgent": "Urgent Call", "texting": "Texting",
    "selfie": "Selfie", "camera": "Camera", "photograph": "Take Photo", "drink": "Drink", "smoke": "Smoke",
    "eat": "Eat", "read": "Read", "sunbathe": "Sunbathe", "sunning": "Sunbathe", "sleep": "Sleep",
    "sleeping": "Sleep", "dance": "Dance", "bicyclecrunches": "Bicycle Crunches", "situps": "Sit-Ups",
    "pushups": "Push-Ups", "plank": "Plank", "hipthrusts": "Hip Thrusts", "stretch": "Stretch",
    "vomit": "Vomit", "urinate": "Pee", "makeitrain": "Make It Rain", "pickup": "Pick Up", "putdown": "Put Down",
    "carry": "Carry", "weld": "Weld", "dig": "Dig", "digging": "Dig", "inspect": "Inspect", "browse": "Browse",
    "scan": "Scan", "passedout": "Passed Out", "intoxicateddrugunresponsive": "Overdosed",
    "notification": "Check Phone", "begging": "Beg", "hanging": "Hang", "graze": "Graze", "bathe": "Bathe",
}
THING = {
    "cigarette": "Cigarette", "cigar": "Cigar", "ecigarette": "Vape", "vapemod": "Vape", "weed": "Joint",
    "joint": "Joint", "bong": "Bong", "waterbottle": "Water Bottle", "bottle": "Bottle", "wine": "Wine",
    "can": "Can", "coffeetogocup": "Coffee", "travelmug": "Travel Mug", "mug": "Mug", "cafecito": "Cafecito",
    "tumblerstraw": "Tumbler", "tumblerwstraw": "Tumbler", "cocktailglass": "Cocktail", "cocktail": "Cocktail",
    "fastfoodcup": "Soda", "tequila": "Tequila", "shotglass": "Shot", "hurricane": "Hurricane",
    "champagne": "Champagne", "proteinshaker": "Protein Shake", "glass": "Glass", "beer": "Beer",
    "icecreamcone": "Ice Cream", "sandwich": "Sandwich", "donut": "Donut", "taco": "Taco", "pizza": "Pizza",
    "handheldfood": "Snack", "bowl": "Bowl", "onstick": "Food On A Stick", "bar": "Snack Bar", "small": "Snack",
    "mutantstrawberry": "Strawberry", "moneystack": "Cash", "fob": "Key Fob", "book": "Book",
    "magazine": "Magazine", "laptop": "Laptop", "tablet": "Tablet", "box": "Box", "sack": "Sack", "rake": "Rake",
    "pushbroom": "Broom", "strawbroom": "Broom", "broomwithdustpan": "Broom & Dustpan", "jackhammer": "Jackhammer",
    "scanner": "Scanner", "clipboard": "Clipboard", "golfclub": "Golf Club", "golfball": "Golf Ball",
    "hammer": "Hammer", "drill": "Drill", "leafblower": "Leaf Blower", "hedgetrimmer": "Hedge Trimmer",
    "hedgeclipper": "Hedge Clipper", "weedwacker": "Weed Wacker", "wateringcan": "Watering Can",
    "trashbag": "Trash Bag", "spraybottlerag": "Spray & Rag", "anglegrinder": "Angle Grinder", "rag": "Rag",
    "grabberarm": "Grabber", "bag": "Bag", "pillow": "Pillow", "garbage": "Garbage", "dumbbell": "Dumbbell",
    "rock": "Rock", "hiphop": "Hip-Hop", "techno": "Techno", "twerk": "Twerk", "stripperpole": "Pole Dance",
    "baggie": "Baggie", "receipt": "Receipt", "shippingnote": "Shipping Note", "photo": "Photo",
    "documents": "Papers", "walkietalkie": "Walkie-Talkie", "helmet": "Helmet", "earbuds": "Earbuds",
    "portrait": "", "landscape": "Landscape", "speaker": "Speaker", "concrete": "", "keys": "Keys",
}
FIT = 39  # menu width 42, less " #2"
GENDER = re.compile(r"^(?:he_)?(male|female)(?:_[a-z])?$")
DROP = {
    "ambient", "scenarios", "iteminteraction", "base", "average", "storyped", "generic", "misc", "itemuse", "lite",
    "front", "back", "med", "mid", "high", "low", "xhigh", "near", "far", "center", "left", "right", "end",
    "middle", "noback", "noarmrest", "handsofftable", "joh", "prop", "interior", "multibite", "regular", "1h",
    "2h", "rh", "lh", "rhand", "lhand", "righthand", "lefthand", "overhandgrip", "betweenfingers", "f01", "f02",
    "pose_a", "pose_b", "1", "4x6", "frame", "withproprhand", "smallwcore", "container", "from_hip", "onbar",
    "ontable", "onback", "botharms", "leftarm", "rightarm", "armsonarmrest", "inspection", "cart", "x-large",
    "jason_safehouse", "aftermath_keys_stash_recovery", "dolores_eggs", "spectate", "loco", "he_sit",
}
NOISE = re.compile(r"(hand|elbow|thigh|knee|foot|feet|arm|leg|lf|rf)")


def words(tokens):
    """Name, category hints and the how-held list for a pose's '@' parts."""
    verb, place, gender = None, [], None
    how, do, thing, unknown = [], [], [], []
    seen = set()
    for t in tokens:
        if t in seen:
            continue
        seen.add(t)
        g = GENDER.match(t)
        if g:
            gender = gender or g.group(1).title()
            continue
        if t in DROP:
            continue
        if t in VERB and t not in PLACE:
            verb = verb or VERB[t]
        elif t in PLACE and not (t == "bar" and verb is None and do and do[-1] == "Eat"):
            if PLACE[t] not in place:
                place.append(PLACE[t])
        elif t in DO:
            do.append(DO[t])
        elif t in THING:
            if THING[t]:
                thing.append(THING[t])
        elif t in HOW:
            if HOW[t] not in how:
                how.insert(0, HOW[t]) if t == "drunk" else how.append(HOW[t])
        elif not NOISE.search(t) and not t.isdigit():
            unknown.append(t.replace("_", " ").title())
    return verb, place, gender, how, do, thing, unknown


def pose_name(tokens):
    verb, place, gender, how, do, thing, unknown = words(tokens)
    if "Beach Chair" in place and verb is None:
        verb = "Sit"
    head = verb or ""
    extra = []
    if place and verb:
        head += " On " + " & ".join(place[:2])
    elif place:
        extra = place[:1]  # picking up from the ground, putting down on a table: where, in the brackets
    acts = []
    for d in do:
        if d not in acts:
            acts.append(d)
    if "Pick Up" in acts or "Put Down" in acts:
        acts = [a for a in acts if a != "Carry"]
    if set(acts) & {"Phone Call", "Urgent Call", "Check Phone", "Texting", "Selfie"}:
        acts = [a for a in acts if a != "Phone"]
    if "Dance" in acts and thing:
        style = [t for t in thing if t in ("Rock", "Hip-Hop", "Techno", "Twerk")]
        acts = [a for a in acts if a != "Dance"]
        thing = [t for t in thing if t not in style]
        acts.insert(0, "Dance" + (" " + style[0] if style else ""))
    if "Pole Dance" in thing:
        acts.insert(0, "Pole Dance")
        thing = [t for t in thing if t != "Pole Dance"]
    tail = " ".join(x for x in (" & ".join(acts), " ".join(thing + unknown)) if x)
    if not head:
        name = tail or "Pose"
    else:
        name = head + (", " + tail if tail else "")
    # The menu is 42 characters wide and a repeat adds " #2": how it is held is left out, last first, until it fits.
    how = how[:2]
    while True:
        brackets = extra + how + ([gender] if gender else [])
        full = name + (" (" + ", ".join(brackets) + ")" if brackets else "")
        if len(full) <= FIT or not how:
            break
        how.pop()
    if len(full) > FIT and gender:
        full = name + " (" + ", ".join(extra + [gender[0]]) + ")"
    return full, verb, do + thing


def pose_category(tokens, verb, stuff):
    s = set(stuff)
    if s & {"Dance", "Pole Dance", "Twerk"} or "dance" in tokens:
        return "Dancing"
    if s & {"Smoke", "Cigarette", "Cigar", "Vape", "Joint", "Bong"}:
        return "Smoking"
    if "Drink" in s or s & {"Wine", "Beer", "Can", "Coffee", "Cocktail", "Shot", "Soda", "Water Bottle", "Tumbler"}:
        return "Drinking"
    if "Eat" in s:
        return "Eating"
    if s & {"Phone", "Phone Call", "Urgent Call", "Texting", "Selfie", "Camera", "Take Photo", "Check Phone"}:
        return "Phone & Camera"
    if s & {"Carry", "Pick Up", "Put Down"}:
        return "Carrying & Tools"
    if s & {"Bicycle Crunches", "Sit-Ups", "Push-Ups", "Plank", "Hip Thrusts", "Stretch", "Dumbbell"}:
        return "Exercise"
    if s & {"Read", "Book", "Magazine", "Laptop", "Tablet"}:
        return "Reading & Devices"
    if s & {"Passed Out", "Overdosed", "Vomit"} or "drunk" in tokens:
        return "Drunk & Passed Out"
    if s & {"Weld", "Dig", "Scan"} or verb is None and s & set(THING.values()):
        return "Carrying & Tools"
    if verb == "Cower" or "cower" in tokens:
        return "Scared"
    if verb == "Lean":
        return "Leaning"
    if verb == "Sit" or "beachchair" in tokens or "beachchair_noarms" in tokens:
        return "Sitting"
    if verb == "Lie":
        return "Lying Down"
    if verb in ("Kneel", "Crouch"):
        return "Kneeling & Crouching"
    return "Other Poses"


# ---------------------------------------------------------------- animals

def animal_name(tokens):
    # ambient@scenarios@creatures@land@mammal@dog@small@roll_ground@base
    rest = [t for t in tokens[3:] if t not in ("land", "air", "water", "mammal", "bird", "reptile", "fish", "base")]
    if not rest:
        return None
    animal = rest[0].replace("_", " ").title()
    size = [t for t in rest[1:] if t in ("small", "medium", "large", "x-large", "xxl")]
    acts = [t for t in rest[1:] if t not in size and not t.startswith("pose_")]
    acts = [re.sub(r"^" + re.escape(rest[0]) + r"_", "", a) for a in acts]
    act = " ".join(a.replace("_", " ").replace("-", " ").title() for a in acts) or "Idle"
    return f"{animal}: {act}" + (f" ({size[0].replace('x-large', 'XL').replace('xxl', 'XXL').title()})" if size else "")


# ---------------------------------------------------------------- gestures (from the clip's own name)

GEST_ACT = OrderedDict([
    ("laughpoint", "Laugh And Point"), ("midfinger", "Middle Finger"), ("bird", "Middle Finger"),
    ("pointback", "Point Behind"), ("pointdown", "Point Down"), ("pointself", "Point At Self"),
    ("pointing", "Point"), ("point", "Point"), ("dismiss", "Dismiss"), ("dismis", "Dismiss"), ("greet", "Greet"),
    ("cheer", "Cheer"), ("shrug", "Shrug"), ("stop", "Stop"), ("appease", "Calm Down"), ("defuse", "Calm Down"),
    ("defusepunct", "Calm Down"), ("calmdown", "Calm Down"), ("claphands", "Slow Clap"), ("laugh", "Laugh"),
    ("chuckle", "Chuckle"), ("wave", "Wave"), ("touchface", "Facepalm"), ("coverface", "Cover Face"),
    ("headshake", "Shake Head"), ("nod", "Nod"), ("lookaround", "Look Around"), ("lookup", "Look Up"),
    ("lookover", "Look Over"), ("beckon", "Come Here"), ("callout", "Call Out"), ("handsup", "Hands Up"),
    ("openarm", "Open Arms"), ("openarms", "Open Arms"), ("arms_up", "Arms Up"), ("arm_pump", "Fist Pump"),
    ("fisthold", "Fist"), ("fists", "Fists"), ("plead", "Plead"), ("breath", "Deep Breath"),
    ("breathin", "Deep Breath"), ("touchnose", "Touch Nose"), ("touchchest", "Hand On Heart"),
    ("taphands", "Tap Hands"), ("blahblah", "Blah Blah"), ("imitate", "Imitate"), ("disagree", "Disagree"),
    ("rollhand", "Hurry Up"), ("retreat", "Back Off"), ("insult", "Insult"), ("nearear", "Can't Hear"),
    ("fistpunct", "Fist Shake"), ("mock", "Mock"), ("shout", "Shout"), ("punct", "Talk With Hands"),
])
GEST_MOOD = {
    "pos": "Happy", "hap": "Happy", "happy": "Happy", "neg": "Annoyed", "ang": "Angry", "agg": "Aggressive",
    "frustr": "Frustrated", "frust": "Frustrated", "scar": "Scared", "sca": "Scared", "con": "Confused",
    "def": "Defensive", "surp": "Surprised", "desp": "Desperate", "rel": "Relieved", "stern": "Stern",
    "firm": "Firm", "ann": "Annoyed", "disg": "Disgusted", "emb": "Embarrassed", "exc": "Excited",
    "cur": "Curious", "bored": "Bored", "brave": "Brave", "coke": "High", "phone": "On The Phone",
}
REACTS = {"annoyed": "Annoyed", "shocked_high": "Shocked", "shocked_low": "Startled", "dismissive": "Dismissive",
          "negative": "Disapprove"}


def gesture_name(clip):
    toks = clip.split("_")
    joined = clip
    act = None
    for key, name in GEST_ACT.items():
        if "_" in key:
            if key in joined:
                act = name
                break
        elif key in toks:
            act = name
            break
    if act is None:
        return None
    mood = None
    for t in toks[:3]:
        if t in GEST_MOOD:
            mood = GEST_MOOD[t]
            break
    if mood and mood.split()[0].lower() in act.lower():
        mood = None
    return act + (f" ({mood})" if mood else "")


# ---------------------------------------------------------------- the list

def main(src, out):
    dicts = []
    with open(src, encoding="utf-8") as f:
        for line in f:
            line = line.rstrip("\r\n")
            if not line or line.startswith("//"):
                continue
            parts = line.split("\t")
            dicts.append((parts[0], [c for c in parts[1:] if c]))
    rows = []  # (category, name, dict, clip)

    def add(cat, name, d, c):
        rows.append((cat, name, d, c))

    for d, clips in dicts:
        if d.startswith("#") or "@lod" in d:
            continue
        toks = d.split("@")
        cs = set(clips)
        # Poses people hold in the world: the loop of each scenario.
        if d.startswith("ambient@scenarios@") and toks[-1] == "base" and "base" in cs:
            if toks[2] == "creatures":
                n = animal_name(toks)
                if n:
                    add("Animals", n, d, "base")
                continue
            name, verb, stuff = pose_name(toks[2:-1])
            add(pose_category(toks[2:-1], verb, stuff), name, d, "base")
            continue
        if d.startswith("ambient@iteminteraction@scenarios@") and "base" in cs:
            name, verb, stuff = pose_name(toks[3:])
            add(pose_category(toks[3:], verb, stuff), name, d, "base")
            continue
        # Using an item while standing: drink, smoke, eat, money, phone. The right hand, one height, so a few each.
        if d.startswith("ambient@iteminteraction@") and toks[2] in ("drink", "smoke", "eat", "misc", "cellphone"):
            if "lefthand" in toks or "lh" in toks or any(t in ("low", "high", "xhigh", "breakout") for t in toks):
                continue
            name, verb, stuff = pose_name(toks[2:])
            if toks[2] == "cellphone":
                if "base" in cs:
                    add("Phone & Camera", name, d, "base")
                continue
            action = next((c for c in ("drag_a", "chug_a", "bite_a") if c in cs), None)
            if action:
                add(pose_category(toks[2:], verb, stuff), name, d, action)
            if "base" in cs:
                _, _, gender, _, _, thing, unknown = words(toks[2:])
                what = " ".join(thing + unknown) or {"drink": "Drink", "smoke": "Cigarette", "eat": "Food"}.get(toks[2], "Item")
                add("Holding Items", f"Hold {what}" + (f" ({gender})" if gender else ""), d, "base")
            continue
        # The playable characters' dances (idle loop and moves) and other dance idles.
        m = re.match(r"gameplay@locomotion@(?:fe)?male_character@(\w+)@special@dance@([\w-]+)@solo@standing@(idle@stance_neutral(?:@oneshot)?|var)$", d)
        if m:
            who, style = m.group(1).title(), {"edm": "EDM", "hiphop": "Hip-Hop"}.get(m.group(2), m.group(2).title())
            for c in clips:
                if c.endswith("_rf"):
                    continue
                cc = re.sub(r"_lf$", "", c)
                if cc == "idle":
                    add("Dancing", f"Dance {style} ({who})", d, c)
                elif cc == "idle_highvibe":
                    add("Dancing", f"Dance {style}, High Energy ({who})", d, c)
                else:
                    mm = re.match(r"idle_oneshot_([a-z])$", cc)
                    if mm:
                        add("Dancing", f"Dance {style} Move {mm.group(1).upper()} ({who})", d, c)
            continue
        # Gestures: the standing sets of each kind of person (not the left/right-arm or look-behind layers).
        if d.startswith("gameplay@gestures@amb@") and toks[-1] == "standing" and "target_behind" not in toks:
            who = toks[3]
            who = {"male": "Male", "female": "Female"}.get(who, who.title())
            for c in clips:
                n = gesture_name(c)
                if n:
                    add("Gestures", n + f" [{who}]", d, c)
            continue
        if d.startswith("gameplay@gestures@amb@") and "reacts" in toks and toks[-1] in REACTS:
            who = {"male": "Male", "female": "Female"}.get(toks[3], toks[3].title())
            for c in clips:
                add("Gestures", f"{REACTS[toks[-1]]} [{who}]", d, c)
            continue

    # Gestures: "Point (Angry) [Female]" -> "Point (Angry, Female)"; at most 3 of each name.
    fixed = []
    for cat, name, d, c in rows:
        if cat == "Gestures":
            m = re.match(r"^(.*?)(?: \((.*)\))? \[(.*)\]$", name)
            base, mood, who = m.group(1), m.group(2), m.group(3)
            name = base + " (" + ", ".join(x for x in (mood, who) if x) + ")"
        fixed.append((cat, name, d, c))
    rows = fixed

    # Same name twice: numbered (#2, #3...); gestures kept to three of a name, the rest are the same move again.
    by = defaultdict(list)
    for r in rows:
        by[(r[0], r[1])].append(r)
    final = []
    for (cat, name), rs in by.items():
        rs.sort(key=lambda r: (r[2], r[3]))
        if cat == "Gestures":
            rs = rs[:3]
        for i, (_, _, d, c) in enumerate(rs):
            final.append((cat, name if i == 0 else f"{name} #{i + 1}", d, c))
    order = {c: i for i, c in enumerate(CATEGORIES)}
    final.sort(key=lambda r: (order.get(r[0], len(order)), r[1].lower()))
    with open(out, "w", encoding="utf-8", newline="\n") as f:
        f.write("// VI Menu emote names (tools/gen_emotes.py): category<TAB>name<TAB>dictionary<TAB>clip\n")
        for r in final:
            f.write("\t".join(r) + "\n")
    counts = defaultdict(int)
    for r in final:
        counts[r[0]] += 1
    print(f"{len(final)} emotes:", ", ".join(f"{c} {counts[c]}" for c in CATEGORIES if counts[c]))


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    main(sys.argv[1], sys.argv[2])
