# VI Menu

An in-game trainer menu for GTA VI running under larp, in the manner of vMenu. It is a Script Hook VI
plugin (`vimenu.asi`): it calls the game's natives on the game's own script thread and draws its menu
with larp's overlay.

This is an independent project. It is not affiliated with Rockstar Games, Take-Two or the vMenu
authors. It only follows vMenu's layout, so anyone who has used vMenu will feel at home.

## What it does

The main menu follows vMenu's order:

- **Player Related Options**: god mode, never wanted, invisibility, unlimited stamina, no ragdoll,
  heal, move and swim speed, Ped Models (become any person or animal of the game, or the person nearest you; spawn
  people beside you; back to your own character), appearance (Undress Me, Dress Me Again), saved
  peds, weapons and loadouts.
- **Vehicle Related Options**: spawning (by name or category), repair, god mode, doors, windows,
  extras, wheels and tyres, speed boost and limiter, handling, paint and styling (with the look data,
  see below).
- **World Related Options**: time and weather, gravity, waves, population.
- **Prop Spawner**: the game's props by category.
- **Teleport Options**: waypoint, saved positions, your own categories of places.
- **No Clip**: fly through everything. Pad: left stick moves where the camera looks, right stick
  turns, RT up, LT down, hold A for fast. Keys: W/S A/D, Space up, Ctrl down, Shift fast. In a
  vehicle, the vehicle flies.
- **Money & Cheats**: Add Money ($250,000) and the game's other cheat codes, entered for you. Cheats
  must be unlocked in your save; Check Money & Cheats tells you.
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
  - version 4: pad sticks and triggers, and keeping some of them from the game (No Clip on a pad).

## Install

Put `vimenu.asi` in Script Hook VI's `scripts` folder and start larp with `LARP_SHVI=1`. The menu's
settings file, `vimenu.ini`, and its other files are written beside it.

## Controls

- Open / close: **F5**, or **RB + D-pad Right** on a pad.
- Move: arrow keys / numpad 8 2 4 6, or the D-pad. Left / right change a value.
- Select: Enter / numpad 5, or A. Back: Backspace / numpad 0, or B.
- While the menu is open the game gets no input.

`vimenu.ini`, section `[VIMenu]`: `OpenKey` (F1 to F12, or a virtual-key number) and
`OpenPadButtons` (GameInput button bits as a number, 0 for none; RB + Right is `0xA00`).

## Build

Needs Visual Studio 2022 (MSVC, x64).

```
asi\Build.cmd
```

The result is `build\vimenu.asi`. The offline check (no game needed) loads it with a stand-in host
and walks every page:

```
asi\test\Run.cmd path\to\ScriptHookVI.dll
```

## Data kept on your machine

`vi_vehicle_data.hpp` (the map's named places with their coordinates, and the vehicle look recipe
names) is made from the game and is not in this repository. Without it the menu builds and runs,
without the Map place categories under Teleport and the vehicle paint, neon, tint and styling
lists. With it beside the other files, they come back.

## Credits

- [vMenu](https://github.com/TomGrobbe/vMenu): the menu layout this follows (no code taken).
- [chiev-vi](https://github.com/Lechefdev/chiev-vi) (GPL-3.0): the person and animal model list
  (`ped_models.inc`), and how a plugin can create things through the game's script wrappers.
- gta6-menu-base: native names and argument lists (`natives_more.hpp`) and prop names
  (`vi_world_data.hpp`).

## License

GPL-3.0-or-later. See `LICENSE`.
