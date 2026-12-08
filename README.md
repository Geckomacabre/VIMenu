<div align="center">

# 🌴 VI Menu

**A trainer menu for GTA VI on PC, running on the larp emulator**

Press **F5** in game · ships in the [vimp](https://github.com/Geckomacabre/vimp) pack · GPL-3.0-or-later

</div>

---

## ✨ What's inside

| | Section | What you get |
|---|---|---|
| 🧍 | **Player** | Become any character (Jason, Lucia, the story cast, the game's people), saved peds, superpowers (force gun, ground slam, moon gravity, possess people), bodyguards, intoxication, criminal profile, height and body scale |
| 👕 | **Appearance** | Every clothing piece by slot (hats, tops, jackets, pants, shoes…), 210+ hairstyles, hair colour, **84 beards**, outfits, copy a look, undress and dress again |
| 🔫 | **Weapons** | Weapons and ammo, your own saved loadouts, the game's mission loadouts |
| 🚗 | **Vehicles** | Spawner (every vehicle by class), saved and personal vehicles, paint recipes, mods and tint, neon, lights, wheels, doors, windows, god mode by damage type, licence plate text |
| 🌦️ | **World** | Weather and time, time-lapse, game speed, bullet time, snow on the ground, blackout, traffic and people, gravity, sea level, reveal the map |
| 💥 | **Chaos** | Explode, launch, set on fire, freeze traffic, black hole, meteors, riots, particle effects |
| 💵 | **Money** | Add Money, set your cash, bank or stash to an exact amount (Experimental), the game's own cheat codes entered for you |
| 🎬 | **Filmmaker** | Freecam, target lock, saved shots, keyframed camera paths |
| 🧱 | **Prop Spawner** | Place, move, rotate and save sets of props |
| 💃 | **Emotes** | Every animation in the game, with search and favourites |
| 🚓 | **VX Patrol** | Police role-play: calls, traffic stops, arrests (off by default) |

> 🧪 New features sit behind **Experimental** (Menu Settings) until they've been seen working in game. Their help text says so.

## 🎮 Controls

| Key | Action |
|---|---|
| **F5** | Open / close the menu |
| ↑ ↓ | Move |
| ← → | Change a value |
| Enter | Select |
| Backspace | Back |

A controller can drive the open menu too. Set `ControllerDrivesMenu=1` in `vimenu.ini`. It's off by default so the controller keeps playing the game.

## ⚙️ Settings: `vimenu.ini`

Written beside `vimenu.asi` on first start.

```ini
[VIMenu]
OpenKey=F5                ; F1-F12, or a virtual-key number
ControllerDrivesMenu=0    ; 1: the D-pad, A and B drive the open menu
PadOpenButtons=0          ; a pad combo that opens it (none by default)
```

The pages keep their own files beside it (`VIMenu-World.ini`, `VIMenu-Clothing.ini`, …).

## 📦 Install

1. Run GTA VI with larp and Script Hook VI (`LARP_SHVI=1`).
2. Put `vimenu.asi` in Script Hook VI's `scripts` folder.
3. Start the game and press **F5**.

Using the vimp pack? It's already there, and `vimp-launcher.exe` keeps it up to date.

## 🛠️ Build and test

| | |
|---|---|
| **Build** | `build-peds.cmd` (MSVC 2022) → `build\vimenu-peds.asi` |
| **Test** | `asi\test\Run.cmd <ScriptHookVI.dll>`: an offline harness that walks every page and checks the defaults, with no game needed |

Game-derived data headers (`vi_clothing_data.hpp`, `vi_vehicle_data.hpp`, `emergency_data.hpp`) are made from your own game files by the scripts in `tools/` and are not in this repository.

<details>
<summary><b>🖥️ VX Overlay (ReShade add-on)</b></summary>

The same source also builds a ReShade 6.8 add-on (`Build.cmd`). It draws an in-game overlay from the shared block a VIctory host publishes with `VICTORY_OVERLAY_FEED=1`:

- **Controller panel:** sticks, triggers, bumpers, face buttons, d-pad, view/menu.
- **Dev status bar.**
- **Performance panel:** fps, frame-time graph, per-core CPU, VRAM, RAM, streaming.

F8 shows/hides all. Settings are in ReShade.ini, section `[VXOverlay]`.

</details>

<details>
<summary><b>🚓 VX Patrol: police role-play (v0.1, off by default)</b></summary>

Our own clean-room design (no code, data, text or audio from other police mods). Enable it in `ReShade.ini`:

```ini
[VXPolice]
Enabled=1
```

| Key | Action |
|---|---|
| F6 | The action for the moment: pull over, hold up, cuff, put in car, book in |
| F7 | Accept a call / release a stop |
| F10 | Mobile Data Terminal |

**Other settings:** `Callsign`, `CallMinSeconds`, `CallMaxSeconds`, `FleePercentCall`, `FleePercentRandom`, `SurrenderPercent`, `RecklessDriveStyle`, `RecklessSpeed`, `ClosestVehicleFlags`, `CopGroup`, `DropoffX/Y/Z`.

v0.1b adds ideas, re-made in our own code with nothing copied, from:
- **FirstResponseMP** (AGPL-3.0): ranks, the ped action list, callout cards, MDT pages.
- **ND_Police** (GPL-3.0): tackle-cuffing, gunshot residue, impound.

</details>

## 🙏 Credits

- **[Kerosene](https://github.com/ACDevkit/Kerosene)** (MIT, © 2026 ACDevkit and contributors, commit `2e42fa0f37b0`):
  - Snow On The Ground (`vi_world.hpp`).
  - Set Cash / Bank / Stash (`vi_wallet.hpp`).
  - The image checks (`vi_title.hpp`).
  - Kerosene's wallet in turn credits KillianG/gta6-mod-sdk (MIT) and VISE.
- **[VISE](https://github.com/letilav0/VISE)** (MIT, © 2026 letilav0, commit `b1b9fae46d15`):
  - The cash buckets.
  - Native names, hashes and handler RVAs for 1.0.2.1 (`natives_vise.hpp`).
- [Menyoo DX12](https://github.com/joeplenty/menyoo-dx12)
- Licences: `third_party/kerosene/LICENSE`, `third_party/vise/LICENSE`. ReShade 6.8.0 headers (BSD-3-Clause) and Dear ImGui (MIT) are in `third_party/`.
