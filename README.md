# VI Menu

An in-game trainer menu for GTA VI running under larp, in the manner of vMenu. It is a Script Hook VI
plugin (`vimenu.asi`): it calls the game's natives on the game's own script thread and draws its menu
with larp's overlay.

This is an independent project. It is not affiliated with Rockstar Games, Take-Two or the vMenu
authors. It only follows vMenu's layout, so anyone who has used vMenu will feel at home.

## What's new

- **Add Money that works.** Story cash is the inventory item `currency_cash`, and the game's item give can't
  create it. Add Money (Money & Cheats) asks larp to run the game's own $250,000 money cheat code, then reads your
  balance before and after. Tried in game: $9 -> $20,000. The carried-cash counter seems capped at $20,000, so one
  press fills it. This needs a larp with the cash call, started with `LARP_SHVI_CASH=1`.
- **One Money & Cheats page.** Add Money, Read Balance, pickups and drugs are on one page, with the game's
  cheat codes one step in (Cheat Codes).
- **Controller switch on the main menu.** It's also still in Misc Settings, and it takes effect at once, even
  while the menu is open.
- **New, not yet tried in game:** bring the other character to you or go to them, and Explosive Bullets (both
  Experimental); Follow PC Clock (Weather & Time). These are ideas from
  [ViceHook](https://github.com/0x000NULL/vicehook) (MIT).
- **Vehicle looks** (paint, tint, neon colours) are applied with the game's recipe natives, as its scripts do.
  Liveries, plates, rims, tyre smoke and extras have no setter in VI and are marked "Not In This Game". Not yet
  confirmed in game.
- **Controller support, and a switch for it.** RB + D-pad Right opens the menu, the D-pad moves, A selects and B
  goes back. Misc Settings > **Controller Controls The Menu** (`Controller=` in `vimenu.ini`, on by default) turns
  that off: then only the keyboard opens and drives the menu, and the controller keeps playing the game while it is
  open.
- **No missed keys at low frame rates.** Keys are read by a thread of their own every 2 ms instead of once a game
  frame, so a short tap at 20-30 fps is never lost and a held arrow repeats (faster the longer it is held).
- **Toggles that really turn off.** God Mode now holds the game's damage flag and gives it back when it goes off;
  Freeze Player, Invisible, collision and Everyone Ignore Player are undone under the same game script that set them
  (the game keeps those per script); Unlimited Ammo, No Reload and Everyone Ignore Player are set back when switched
  off. The results are read back and written to the log.
- **Fixed:** Commit Suicide (God Mode off first, then the kill the game's scripts use, forced if you are still alive);
  Fast Run and Fast Swim (1.15, the highest move rate the game takes, held every frame; it ignored 1.49); Super Jump and
  Beast Mode (on the jump button, A or Space, with no damage from the landing); the population sliders (every frame).
- **Drawn in vMenu's look** (banner, subtitle bar, white selected row, tick boxes, description box) on a larp that
  gives plugins its drawing calls; an older larp still gets the text panel.
- **New pages:** Emotes (every animation of the game, see below), Criminal Profile, Clothing (one piece off at a
  time), Police & Emergency vehicles, Animal Attack (B while you are an animal you became from the menu). Wear Outfit
  and weapon giving work through larp's outfit and give wrappers.
- **vimp multiplayer:** with vimp loaded and joined, the vehicles you spawn are shared with the other players.

## What it does

The main menu follows vMenu's order:

- **Player Related Options**: god mode, never wanted, invisibility, unlimited stamina, no ragdoll,
  heal, move and swim speed, super jump, Criminal Profile (see and set Jason's and Lucia's), Ped Models (become any
  person or animal of the game, or the person nearest you; spawn people beside you; back to your own character; an
  animal you became can attack), appearance (Undress Me, Dress Me Again, Clothing one piece at a time, outfits), saved
  peds, weapons and loadouts.
- **Emotes**: every animation of the game, laid out after rpemotes: Cancel Emote, Search, Categories (dances,
  gestures, leaning, sitting, smoking, ...), Every Animation by name, Favorites and Recently Played. It needs the
  animation list (see "Data kept on your machine").
- **Vehicle Related Options**: spawning (by name or category, and Police & Emergency: this area's police car as the
  game picks it, or a force's styled vehicles), repair, god mode, doors, windows,
  extras, wheels and tyres, speed boost and limiter, handling, paint and styling (with the look data,
  see below).
- **World Related Options**: time and weather, gravity, waves, population.
- **Prop Spawner**: the game's props by category.
- **Teleport Options**: waypoint, saved positions, your own categories of places.
- **No Clip**: fly through everything. Pad: left stick moves where the camera looks, right stick
  turns, RT up, LT down, hold A for fast. Keys: W/S A/D, Space up, Ctrl down, Shift fast. In a
  vehicle, the vehicle flies.
- **Money & Cheats**: Add Money with your balance read back, pickups, drugs, and the game's other cheat
  codes entered for you (Cheat Codes). Cheat codes must be unlocked in your save; Check Cheats Unlocked
  tells you.
- **Filmmaker**, **Display Settings**, **Misc Settings**, **Developer Features**, **About**, and
  **Classic Pages** (the earlier pages: cheats, outfits, camera, old spawners).
- **VX Patrol (Police)**: an optional police role-play mode, off unless `[VXPolice] Enabled=1` is in
  `vimenu.ini`.

Rows whose natives are not yet confirmed in game are marked Experimental and stay greyed out unless
Experimental is on (Misc Settings). The game's asynchronous natives (creating peds, vehicles and
objects, changing a look) are never called directly: the menu asks larp to run the game's own
script wrappers for them.

## Requirements

- A larp build with the Script Hook VI host (`LARP_SHVI=1`). The host is not part of upstream larp.
- [Script Hook VI](https://github.com/Geckomacabre/Script-Hook-VI) (`ScriptHookVI.dll`) and its
  `natives.txt`, made from your own copy of the game.
- larp's menu API for plugins (`larp_set_host`, `asi/larp_api.h`). The menu checks its version and
  turns off what an older larp lacks:
  - version 1: the menu panel, the HUD panel, holding input while open, pad buttons;
  - version 2: spawning and appearance changes through the game's script wrappers;
  - version 3: pressing pad buttons for the game (Add Money and the other cheat codes);
  - version 4: pad sticks and triggers, and keeping some of them from the game (No Clip on a pad);
  - version 5: keeping only the keyboard from the game, so the controller keeps playing while the menu is driven
    from the keyboard (Controller off).
  - Add Money: larp's cash call (script call `0xFFFFFF09`, which runs the game's playercash cheat body), on when larp
    is started with `LARP_SHVI_CASH=1`. Without it Add Money says so and changes nothing.

  Wear Outfit and weapon giving need a larp with the outfit and give wrappers; an older one refuses them and the page
  says so. The vMenu-look drawing needs the Script Hook VI drawing calls (`shvi_plugin_load`); without them the menu is
  a text panel.

## Install

Put `vimenu.asi` in Script Hook VI's `scripts` folder and start larp with `LARP_SHVI=1`. The menu's
settings file, `vimenu.ini`, and its other files (saved places and vehicles, emote favorites in `vimenu_emotes.txt`)
are written beside it. For Emotes, put `vimenu_anims.txt` (and, for plain names, `vimenu_emote_names.txt`) there too.

## Controls

- Open / close: **F5**, or **RB + D-pad Right** on a pad.
- Move: arrow keys / numpad 8 2 4 6, or the D-pad. Left / right change a value. Held arrows repeat.
- Select: Enter / numpad 5, or A. Back: Backspace / numpad 0, or B.
- With Controller on (the default), the game gets no input while the menu is open. With Controller off, the pad does
  not open or move the menu, and only the keyboard is kept from the game (larp API version 5; an older larp keeps all
  input from it).
- Super Jump and Beast Mode (Experimental) jump on A or Space, with the menu closed.

`vimenu.ini`, section `[VIMenu]`: `OpenKey` (F1 to F12, or a virtual-key number),
`OpenPadButtons` (GameInput button bits as a number, 0 for none; RB + Right is `0xA00`) and `Controller` (1: the
controller opens and drives the menu too; 0: keyboard only). The Misc Settings row changes `Controller` and saves it.

## Build

Needs Visual Studio 2022 (MSVC, x64).

```
asi\Build.cmd
```

The result is `build\vimenu.asi`. The offline check (no game needed) loads it with a stand-in host
and walks every page, presses the fixed toggles and checks the calls they make, and opens Emotes with the small
animation list in `asi\test`:

```
asi\test\Run.cmd path\to\ScriptHookVI.dll
```

## Data kept on your machine

These are made from the game's files and are not in this repository. The menu builds and runs without
any of them; the tools that make them are not included.

- `vi_vehicle_data.hpp` (the map's named places with their coordinates, and the vehicle look recipe
  names). Without it there are no Map place categories under Teleport and no vehicle paint, neon, tint and
  styling lists. With it beside the other files, they come back.
- `emergency_data.hpp` (Police & Emergency: the police forces, each force's styled vehicles as a base model plus
  its look recipes, and the police population sets). Without it the page has only Police Car For This Area, which
  the game picks itself. With it beside the other files, the forces and sets come back. Its namespace is
  `vx::vi::vehicle::emergency`, with `forces`, `styles` and `police_sets`; the stand-in in `vi_vehicle.hpp` shows
  their shapes.
- `vimenu_anims.txt`, read at run time from beside `vimenu.asi`: the game's animations for Emotes, one clip
  dictionary a line, `dictionary<TAB>clip<TAB>clip...`; a dictionary known only by its hash is written
  `#xxxxxxxx`. Lines starting with `//` are skipped. Without it Emotes says the list is missing.
- `vimenu_emote_names.txt`, beside it too (optional): plain names, `category<TAB>name<TAB>dictionary<TAB>clip`.
  Without it Emotes shows the game's own names and sorts by keyword.

Criminal Profile reads and writes the game's own record at addresses found for one build of the game. It first
checks that build is the one running; on any other the page says it is not available.

## Credits

- [vMenu](https://github.com/TomGrobbe/vMenu): the menu layout this follows (no code taken).
- rpemotes-reborn: the Emotes page's layout (no code taken).
- [chiev-vi](https://github.com/Lechefdev/chiev-vi) (GPL-3.0): the person and animal model list
  (`ped_models.inc`), and how a plugin can create things through the game's script wrappers.
- gta6-menu-base: native names and argument lists (`natives_more.hpp`) and prop names
  (`vi_world_data.hpp`).

## License

GPL-3.0-or-later. See `LICENSE`.
