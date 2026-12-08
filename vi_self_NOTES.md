# vi_self: Jason, strip, and what the coordinator should test

Image: the Xbox build `b99f876b`. RVAs are relative to the decrypted image (base 0x140000000). "Scripts" = the decompiled
.ysc.cs files; each script wrapper reads `Vm.Native(hash, rva, rets, args...)`, and that is where the slot counts below come from.
None of this has run in the game yet: these are the sequences to test.

## 1. Become Jason (`vx::vi::self::become_jason()`, Ped Models > Story Characters > Jason)

| step | native | args (8-byte slots) | expected |
|---|---|---|---|
| 1 | `0xCFF4391AEED220A9` get persistent character (rva 0x04BD3B00, 1 in, 2 out) | `0x072B3FF4` (Player_Jason definition) | 2-slot perschar handle |
| 1b | if 0: `_CREATE_PERSISTENT_CHARACTER` | `0x072B3FF4` | handle |
| 2 | `_GET_PERSCHAR_PED_INDEX` | perschar (2) | Jason's ped (2) or 0 |
| 3 | if 0: `_FORCE_SPAWN_PERSCHAR`, then poll step 2 every 300 ms (one retry at 7 s); new ped moved 1.5 m next to you with `SET_ENTITY_COORDS` | perschar (2) | ped |
| 4 | `CHANGE_PLAYER_PED` `0x0AB768C90340657C` (rva 0x044FCEA0, 6 in, 1 out) | `GET_PLAYER_INDEX()`, ped (2), 0, 1, 0 | low bit 1 = switched |
| 5 | `CLEAR_PED_TASKS_IMMEDIATELY` | ped (2), 0, 1 | |
| fallback | `trainer::become(model)`: `REQUEST_MODEL` → `HAS_MODEL_LOADED` → `SET_PLAYER_MODEL(player, model, 0)` | model `0xFBF1DAE41545B75D` = model_id("player_story000_01") | |

Evidence: native.ysc.cs:35587 calls `0xCFF4391A(0x72B3FF4)` then `_GET_PERSCHAR_PED_INDEX`; the protagonist switch in
0x15642DA03CFECE9E.ysc.cs:1942 calls `CHANGE_PLAYER_PED(GET_PLAYER_INDEX(), ped, 0, 1, 0)` (menubase uses `(0, ped, 0, 0, 0)`).
Jason model hash checked with murmur3. Lucia: def `0xD058819F`, model `0x6B13B6B43F959856`.
Confidence: medium-high for steps 1-2 and 4 when Jason already exists in the world; medium for force-spawn (timing unknown).
If CHANGE_PLAYER_PED returns 0 the menu falls back to the model swap and says so in the Status row.

## 2. Strip (`vx::vi::self::strip_me()`, Player Appearance > Strip (Undress To Body))

Saves the current look first (for Dress Again), then applies the body-only look:

| step | native | args | notes |
|---|---|---|---|
| save a | `_CREATE_APPEARANCE_REQUEST` `0xF3C87E2F9F2FF6B1` (rva 0x03E8F4A0, **0 in**, 1 out) | none | request id (low 16 bits 0xFFFF = none free) |
| save b | `0xB50C7619AE6B8700` capture mode 2, full look (rva 0x03E83710, 3 in, 1 out) | me (2), req | kept, not released |
| 1 | `_CREATE_APPEARANCE_REQUEST` | none | req |
| 2 | `0xC4A66B60B1AB2291` capture mode 0, body only (rva 0x03E835F0, 3 in, 1 out) | me (2), req | bool |
| 3 | `_FINALIZE_APPEARANCE_REQUEST` `0x7CB2C44217AD78A0` (rva 0x03E840E0, **3 in**, 1 out) | req, 0 (token), 34231 (call site) | Task |
| 4 | wait until byte at task+0x28 != 0, or 4 s | | Task completion detection is a guess |
| 5 | `0xCB938A84ADA7AA53` apply request to ped async (rva 0x03E829C0, **5 in**, 1 out) | me (2), req, 0, 34231 | Task |
| 6 | wait (task+0x28 or 8 s), then `_RELEASE_APPEARANCE_REQUEST` `0x8D7FC24751107432` (1 in) | req | |
| Dress Again | steps 3-6 on the saved request | | |

Evidence: the three capture natives all jump to one engine function `0x141AD8E10(ped object, req, mode)` with mode 0, 1, 2
(disassembled). The shower script (0x1479ADC58CAF229C.ysc.cs:55415) captures the player with `0xC4A66B60` (mode 0); menubase
(PS5) strips with its own mode-0 capture. Apply flow from 0xF706853AE7000F12.ysc.cs:11987 and 2654-2763 (create, B50C on
PLAYER_PED_ID, finalize await, CB93 await, release).
Confidence: medium. Mode 0 = "body without clothing" is inferred (shower + menubase), not seen in game. What to check:
does step 2 return 1; does the Status row reach "done"; is the ped visibly undressed after step 6; if the apply does nothing,
try longer waits in step 4 (the request may need to finish streaming).

Jason naked (`jason_naked()`, Story Characters > Jason (Undressed)): become_jason, then when `g_me.ped` changes (+1.5 s) or
after 4 s, strip_me.

## 3. Other findings

- **natives_more.hpp has wrong slot counts** for the appearance natives (scripts disagree):
  `_CREATE_APPEARANCE_REQUEST` 1 → **0**, `_FINALIZE_APPEARANCE_REQUEST` 1 → **3**, `_APPLY_APPEARANCE_REQUEST_TO_PED` 4 → **5**.
  vi_self.hpp declares its own `nat::native` constants with the script counts.
- **trainer_menu.hpp `ped_outfit()` never applies the outfit**: it fires the `0x0D705C30D6E46F42` Task and stops. The library
  (native.ysc.cs func_00E5A3, line 35682) then reads 12 bytes at task+0x28 and calls `0x33E80177B03DA5B6(ped, look(2), 0)`
  and `0x73D9CF64D8561193(look(2))`. vi_self's `outfit_runner` does that (Player Appearance > Outfits). The script library refuses
  the Jason/Lucia peds itself; the native only checks for a null ped.
- `_GIVE_WEAPON_COLLECTION_TO_PED(ped, collection, 0x066532DD)`: 21 collection hashes from the scripts, names unknown (Game Loadouts).
- No native found for: weapon tints/components, remove all weapons (only by GUID), armour, player stats, per-piece clothing removal.

## 4. Experimental-gated (needs `x`) and why

Derived from natives_more (unverified counts): Set Wanted Level 1-5 (`SET_PLAYER_WANTED_LEVEL`), Unlimited Ammo (`SET_PED_INFINITE_AMMO`).
Untested sequences / risk of a bad ped handle: Jason/Lucia/any character, Spawn Ped By Name, every Strip/Dress/Copy Look, Outfits,
hat off, Possess / Return, Bodyguards, Saved Peds spawn, Weapon give paths (async give Task), Equip Loadout, animations
(pointer to a parameter block), Super Jump / Beast Mode / Force Gun / Ground Slam / Moon Gravity, Everyone Ignore Player
(first arg type unsure: player ped vs player index).

## 5. Clothing picker (`vi_clothes.hpp`, Player Appearance > Clothing, 2026-12-07, not run yet)

| step | native | args | notes |
|---|---|---|---|
| fit | `_0x8822848B713C385E` (rva 0x03E86040, 3 in, 1 out) | me (2), item | the item's variant for your model, 0 = none (handler disassembled in clothes2.md); the game builds its wear key from it (native.ysc.cs func_02BB39 -> func_02151F) |
| slot | `_0xDD880D8F2B9452E2` (rva 0x03E862D0, 1 in, 1 out) | item | slot hash (joaat plural noun); asked only for pieces that fit |
| wear | create, capture mode 2, `_0x702229C7017811F7` (rva 0x03E82810, 2 in, 1 out), finalize, apply, release | req, item \| variant << 32 | the key layout of a request's item list (0x5A0F5200818021F8.ysc.cs:11641-11660) |

The items are the 11171 keys of the tint database (vi_clothing_data.hpp, game-derived, not public). Reads run 16 a tick
when the Clothing page is opened, once per model, kept in VIMenu-Clothing.ini; one "vimenu: clothing: read model ..." line
sums them up (per-slot counts, unnamed slots by hash). Each wear logs one "vimenu: clothing: wear <slot> <n> (item,
variant, slot): request, capture, 702229C7 answer, finalize, apply" line. Not called: `_0x8A7A172421D89484(0, item)` (the
variant list) returns a script array made in the caller's heap; the version choice is the model's variant or "base".
What to check: does a piece show after "done"; does 702229C7 answer 1; are the slot counts plausible (Hats, Shirts...);
if a piece does not show, try Version = Base.
Names offline (RageForge index, 2026-12-07): Jason's 97 piece meshes are named (hatcapcasual_mr1_000, hoodiezip_mr1_000,
pantscargo_mr1_000...), but joaat of all 2031 '_'-joined fragments of those names matched none of the 11171 catalog keys,
so piece names and slots cannot be attached offline yet (murmur3 not tried); the picker reads slot and fit from the game.
