# VX Overlay (ReShade 6.8 add-on for VIctory hosts)

GPL-3.0-or-later. Draws an in-game overlay from the shared block a VIctory host publishes with
`VICTORY_OVERLAY_FEED=1` (victory-gpu `src/overlay_feed.rs`, layout in `feed.h`).

Panels: Controller (sticks, triggers, bumpers, face buttons, d-pad, view/menu as the title reads them, keyboard-as-pad
included), Dev status bar, Performance (fps, frame-time graph, per-core CPU, VRAM, RAM, streaming).
F8 (changeable) shows/hides all; per-panel switches and sizes in the add-on's tab of the ReShade menu; drag panels
while the ReShade menu is open. Settings: ReShade.ini, section [VXOverlay].

Build: `Build.cmd` (MSVC 2022). third_party/: ReShade 6.8.0 include/ (BSD-3-Clause, crosire/reshade v6.8.0) and
Dear ImGui imgui.h/imconfig.h at 3912b3d9 (MIT), the versions ReShade 6.8.0 pins.

## VX Patrol (police role-play, v0.1, off by default)

`police.hpp`, `police_data.hpp`; F5 menu page "VX Patrol (Police)". Our own clean-room design (no code, data, text or
audio from other police mods). Nothing runs unless `ReShade.ini` has:

    [VXPolice]
    Enabled=1

Keys (ReShade.ini `ActionKey` / `CallKey`, F-keys): F6 = the action for the moment (pull over the car ahead, hold up the
person you aim at, cuff, put in car, book in), F7 = accept a call / release a stop. Other settings: `Callsign`,
`CallMinSeconds`, `CallMaxSeconds`, `FleePercentCall`, `FleePercentRandom`, `SurrenderPercent`, `RecklessDriveStyle`,
`RecklessSpeed`, `ClosestVehicleFlags`, `CopGroup`, `DropoffX/Y/Z` (set from the menu).
Natives still to confirm in game: see fork-review/police\probes.md (spawning, loadout and the game's
wanted switch run only with the menu's Experimental on).

v0.1b adds ideas (re-made in our own code, nothing copied) from FirstResponseMP and FirstResponseMP.Interface
(AGPL-3.0: unit rank and status, the ped action list with breath and drug tests, the callout card, the MDT pages) and
ND_Police (GPL-3.0: tackle-cuffing that can fail, gunshot residue, impound). F10 (MdtKey) opens the Mobile Data Terminal.
Notes: fork-review/police\ideas.md.

## Credits and third-party code (VI Menu)

Ported into VI Menu (vimenu.asi and the add-on's F5 menu) from projects for the same game image (Xbox 1.0.2.1, larp's
larp-image-b99f876b74d4a77f.dll). Their MIT licences are in third_party/kerosene/LICENSE and third_party/vise/LICENSE.

- Kerosene, github.com/ACDevkit/Kerosene (MIT, Copyright (c) 2026 ACDevkit and the Kerosene contributors), commit
  2e42fa0f37b0: World Related Options > Snow On The Ground (src/weather.cpp, research/weather/NOTES.md: the snow level
  override, `vi_world.hpp` snow_*), Money > Set Cash To / Set Bank To / Set Stash To (src/wallet.cpp: `vi_wallet.hpp`),
  and the image checks (`vi_title.hpp`). Kerosene's wallet in turn credits KillianG/gta6-mod-sdk (src/game/wallet.cpp,
  MIT) and VISE.
- VISE, github.com/letilav0/VISE (MIT, Copyright (c) 2026 letilav0), commit b1b9fae46d15: the cash buckets and
  set_cash_bucket (plugins/vise-menu/src/scarlett_runtime.cpp), checked against Kerosene's; the native names, hashes
  and handler RVAs of profiles/natives.1.0.2.1.json with cell counts from its disassembly notes (docs/re-shards,
  docs/natives-verified-1.0.2.1.md) in `natives_vise.hpp` (tools/gen_natives_vise.py); its phase 1 crash list
  (docs/ragetools-prs/phase1-critical-45.json) and name differences in research/vise-name-conflicts.md.
