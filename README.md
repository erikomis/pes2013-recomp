# PES 2013 — static recompilation for macOS, Windows and Android (experimental)

<a href="https://recomplauncher.com"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="Get it on RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="48"></picture></a>

🌐 **English** · [Português (BR)](README.pt-BR.md)

A native port of **Pro Evolution Soccer 2013** (PS3, US disc `BLUS31029`,
updated to 01.04) to **macOS/arm64** and **Windows x64**, built with static
recompilation: the game's PowerPC and SPU code is translated to C/C++ and
compiled into a native executable, with graphics on Metal on the Mac and on
Vulkan on Windows. It is not an emulator. An experimental native **Android arm64**
build (Vulkan) also runs; it has been tested on one tablet only
([Android](#android-experimental)).

**It boots, shows its menus in Portuguese and plays full matches**, at a steady
60 fps in gameplay (headless measurement on Apple silicon, the game's 1280×720),
with Data Pack 6 and an Option File loaded. A friendly has been played to the
end in a window.

| | |
| --- | --- |
| [<img src="docs/screenshots/01-gameplay-camera.jpg" width="420" alt="Gameplay camera, both teams on the pitch">](docs/screenshots/01-gameplay-camera.jpg)<br>Gameplay camera | [<img src="docs/screenshots/02-replay.jpg" width="420" alt="Replay close-up">](docs/screenshots/02-replay.jpg)<br>Replay |
| [<img src="docs/screenshots/03-goal-kick-shadows.jpg" width="420" alt="Goal kick with player shadows">](docs/screenshots/03-goal-kick-shadows.jpg)<br>Goal kick, shadows on the grass | [<img src="docs/screenshots/04-match-card.jpg" width="420" alt="Match card before kick-off">](docs/screenshots/04-match-card.jpg)<br>Match card |

<sub>Frames from the port itself (the RSX frame dump of a headless run) on an
Apple-silicon Mac, built from the player's own copy, at the game's 1280×720.
PES 2013 © Konami Digital Entertainment; club names and kits come from the
player's own Option File. Shown only to document the port.</sub>

Built on [ps3recomp](https://github.com/sp00nznet/ps3recomp) and on the
toolkit fixes made for the inFAMOUS, Resistance and Deadpool ports. See
[CREDITS.md](CREDITS.md).

> [!WARNING]
> **Alpha.** Runs on Apple-silicon macOS and, experimentally, on Windows x64
> ([Windows guide](docs/WINDOWS.md)) and on Android arm64, tested on a single
> tablet ([Android](#android-experimental)). Master League and Become a Legend have been
> tested headless on the Mac; a whole season, online modes and long sessions have
> not. What is missing is in [ROADMAP.md](ROADMAP.md).

> **This repository contains no game data, no firmware, no Sony keys and
> nothing translated from them.** Everyone generates all of that locally from
> their own legitimate copy. A fan project, not affiliated with Konami or Sony
> Interactive Entertainment.

## Project metadata

Project metadata for directories and tools lives in [`.recomp.json`](.recomp.json),
following the [recomp.board specification](https://recomp.fyi/spec). Keep it
updated when the project status, supported game version or target platforms change.

## Status

| | |
| --- | --- |
| Boot, logos, title screen, first-run setup, menus in Portuguese | ✅ |
| Update 01.04, Data Pack 6, Option File (1106 saves: kits, emblems, faces) | ✅ |
| Team select, line-ups, anthem, kick-off | ✅ |
| Full friendly match, in a window | ✅ played to the end by Erik |
| Players in the gameplay camera (kits, keepers, referee) | ✅ since 2026-11-04 |
| Gameplay at 60 fps | ✅ 60.0 fps, p95 17.6 ms, ~133% CPU (headless, quiet machine, 2026-11-05) |
| Replays | ✅ 30 fps, which looks like the game's own pacing (the render thread is half idle) |
| Sound (48 kHz, game mixer) | ✅; 🧪 one frame of 0.1-0.2 s at the start of a replay still drops a few audio blocks |
| Window modes (windowed, borderless, fullscreen), window size, screen, vsync, MetalFX | 🧪 in the build since 2026-11-05, not yet seen in a window |
| Image filters (vibrance, contrast, vignette, grain, colour LUT) and texture packs | 🧪 in the build since 2026-11-05: unit tests and headless runs (a test pack replaced title-screen textures) |
| Internal resolution 1080p / 1440p / 4K (`PS3_RES_SCALE`) | 🧪 about 59 fps in play at 1x, 1.5x and 2x (headless, 2026-11-13). Above the window's size the picture is reduced with a Lanczos filter (supersampling, `PS3_DOWNSCALE=0` turns it off), seen in a window on 2026-11-13. Ultrawide: ⏳ needs a projection patch |
| The app (launcher): play, graphics, controls, Option File profiles, saves | 🧪 built; not yet tested launching the game |
| Season 2026 profile: Série A and B with 20 clubs each, Libertadores and Sudamericana clubs, names, squads, kits, crests | 🧪 seen headless in menus and pickers; a match with it not played yet |
| 2026 positions and abilities | ✅ written for every renamed player; 🧪 977 from eFootball 2026 cards, the rest from a position template for now |
| HD pitch (4096x2048) | 🧪 the two pitches seen in matches, as a texture pack (`gramado-hd`) |
| Real 2026 faces | ✅ 97 players of 17 clubs as a texture pack, all in Edit, 93 in matches |
| Closing the window ends the game | ✅ since 2026-11-06 (it used to keep running with no window) |
| Master League, Become a Legend, saving a career | ✅ create, save, load and play matches to the end (macOS, headless, 2026-11-15); 🧪 a whole season not yet |
| Online, trophies | ❓ offline only, not tested |
| Windows x64 (Vulkan) | 🧪 menus, training and matches at 60 fps, internal resolution up to 4K, SMAA and CAS sharpening (2026-11-27). Texture packs and HD faces (2026-11-28); no launcher yet. [Windows build and run guide](docs/WINDOWS.md) |
| Android arm64 (Vulkan) | 🧪 boots, reaches the menus and plays matches, on one device only: Lenovo Idea Tab Pro Gen 2 (2026-12-12). Close to full speed in matches (GPU waits per frame cut from about 7 to 1-1.6; some frames still slow), sound with short holes at heavy moments; work under way. 720p with SMAA and 8x anisotropic filtering, texture packs, on-screen controls laid out like a mobile football game. A crash in Adreno's shader compiler is fixed and being confirmed. No ready APK: the release has the source to build one. [Android](#android-experimental) |
| Linux | ⏳ not planned yet |

Details and next steps in [ROADMAP.md](ROADMAP.md).

## What you need

- An Apple-silicon Mac (developed on 24 GB; the build needs about 25 GB free),
  or a Windows 10/11 x64 PC with a Vulkan GPU ([Windows guide](docs/WINDOWS.md)).
  Android (experimental): the Android NDK r27 to build it and the device; a game
  controller is optional ([Android](#android-experimental)).
- Your own copy of PES 2013: the US disc image (`BLUS31029`), the 01.04 update
  PKG and, if you want it, Data Pack 6 and an Option File in PS3 save format.
- Xcode Command Line Tools, CMake, Ninja, SDL2 (Homebrew), Python 3.12.

## Building from source

```sh
tools/setup_toolkit.sh                 # the toolkit in ../ps3recomp-pes-up
ln -s <folder with the .iso> game_iso  # your disc image, mounted read-only
# put EBOOT.BIN, PARAM.SFO, ICON0.PNG and PS3LOGO.DAT from the 01.04 PKG in game/
tools/rebuild.sh                       # decrypt, analyse, lift PPU/SPU/jobs, build
```

On Windows it is the scripts in `tools\windows\` (`install_deps.ps1`,
`setup_toolkit.ps1`, `rebuild.ps1`, `run.ps1`); step by step in
[docs/WINDOWS.md](docs/WINDOWS.md).

### Android (experimental)

A native Android arm64 build, with graphics on Vulkan. It boots, reaches the
menus and plays matches, but it has been tested on **one device only**: a Lenovo
Idea Tab Pro Gen 2 (TB390FU; Snapdragon SM8735P, Adreno 825 GPU, 12 GB RAM,
Android 16). Other phones and tablets are untested, and so are other GPUs
(Mali, older Adreno).

- **Frame rate:** close to full speed, not there yet. `PES_FPS=30` asks for
  every scene at 30 fps with two game steps per frame (the way the game plays
  its replays), so a match keeps its speed once 30 is held. In a match on
  2026-12-12 most frames made it, but 2-14 frames per 10 s still took over
  40 ms (more while a match loads its faces and kits); in those frames the time
  is the game's own work, no longer waits on the GPU. Measured on the tablet
  that day:
  - Vulkan pipelines are kept on disk between sessions: shader compiles on a
    second run went from 8.3 s to 0.2 s.
  - Waits on the GPU per frame went from about 7 to 1-1.6: framebuffers are
    destroyed once the GPU is done with them instead of after a wait, the
    scratch depth target grows once to the largest size, and colour snapshots
    join the open batch of draws.
  - The window is capped at 1920x1200: presenting a frame went from 11 ms to
    2-7 ms.
  - Draws in a row into the same target share one render pass, which a tiled
    mobile GPU needs.
  - New, being measured: clears go inside the next render pass instead of
    being separate commands, so the GPU clears its tiles on chip.
- **Vertex-program constants (0.1.14):** only the rows each vertex program
  reads are copied to the GPU, instead of the whole 8 KB block three times per
  draw. On the tablet (4 alternated runs of the attract mode, 2026-12-18):
  frames that missed the 30 fps cadence fell from 18-23% to 10-12%, and frames
  over 37 ms in the demo match from 268-617 to 72-118. `PS3RECOMP_VK_VPC_FULL=1`
  in `env.txt` turns it off.
- **Sound:** the device itself never runs dry; what is left are short holes in
  the game's own mix at heavy moments.
  - The game's audio threads (its mixer, the CRI sound threads and the CRI
    sound renderer on SPU) now get a higher host priority on Android (it used
    to do nothing there; confirmed on the device).
  - CRI's sound renderer uses about 77% of one core in a match, about 4 ms for
    every 5.3 ms audio block, and it was picking up each block with a 1 ms poll.
    It is now woken the moment the block is requested. New, being measured.
- **Picture:** 720p internal resolution, SMAA and 8x anisotropic filtering by
  default. Texture packs (faces, ball, pitch, kits, crests) load on Android too.
- **Fixed, being confirmed:** the picture did not come back after the app had
  been in the background (Android destroys the window surface); it is now
  recreated.
- **Fixed, being confirmed:** Adreno's shader compiler crashed on some effects
  (seen during replays). The SPIR-V now goes through SPIRV-Tools' legalization
  and optimisation first, which removes the register arrays that crashed it.
- **On-screen controls (being tested), laid out like a mobile football game
  (0.1.14):**
  - a floating movement stick: full speed at 70% of its throw; pushed to the
    rim it sprints by itself (R1 held), so the right thumb stays free for pass
    and shot;
  - the four face buttons in a diamond, each labelled inside with its attack
    and defence action (✕ Pass / Pressure, ○ Cross / Slide tackle, ...);
  - a swipe up from ✕, △ or □ is the same button with L1: one-two, lofted
    through ball, chip shot;
  - L1 (change player) above R2 on the right, R1, R2, L2, a round 8-way d-pad,
    START/SELECT and a "Dribbles" pad that works as the right stick (a quick
    swipe is a flick);
  - a touch that lands just off a button presses the nearest one, and a very
    quick tap is held long enough for the game to see it.
  
  The eye at the top hides them; holding it opens a layout editor (move, resize,
  opacity, auto sprint and swipes on or off). They show only while no physical
  controller is connected.
- **No ready APK in the releases:** an APK holds code compiled from the game, so
  it cannot be distributed. Since 0.1.14 the release has an Android source zip.
  The APK is built from it with the scripts in `tools/android/` (`build.sh`,
  `package_apk.sh`, `push_data.sh`), which need the Android NDK r27. As on macOS
  and Windows, you supply your own game files.

- The decryption keys live outside the repository, in
  `~/Library/Application Support/pes13-recomp/keys/`. `tools/env.sh` says what
  goes there.
- **Build only with `tools/build.sh` or `tools/rebuild.sh`.** They run one build
  at a time and stop on low memory or disk; uncontrolled parallel compiles of
  the lifted code have crashed a 24 GB Mac.
- Option File: `tools/install_savedata.py SAVEDATA rpcs3/dev_hdd0/home/00000001/savedata --keys <file>`
  decrypts the one protected file (`BLUS31029EEDIT/DATA.BIN`). The key file's
  format is at the top of the script.

## Playing

```sh
tools/run.sh > cache/boot-meu.log 2>&1
```

`run.sh` mounts the disc image read-only, assembles the game's file tree under
`rpcs3/` and starts the game. Pass settings as `VAR=value` after it.

| Setting | What it does |
| --- | --- |
| `PS3_LANG=PT` | Console language (default `PT`; `pt-br` or `17` for Brazil). The first-run setup still asks for the game language |
| `PS3_ANISO=16` | Anisotropic filtering (default 16; `0` = the game's own) |
| `PS3_AA=fxaa` or `smaa`, `PS3_SHARPEN=0..1`, `PS3_DISPLAY_GAMMA` | Anti-aliasing, sharpening, gamma at present |
| `AUDIO_ELASTIC=1` | A 43 ms audio queue that waits for a late block (default; `0` = 21 ms) |
| `PS3_AUDIO_VOLUME=0..100`, `PS3_AUDIO_MUTE=1`, `PS3_AUDIO_DEVICE=<name part>` | Host audio level, mute, output device |
| `PS3_WINDOW_MODE=windowed\|borderless\|fullscreen`, `PS3_WINDOW_SIZE=WxH`, `PS3_DISPLAY=<n or name>`, `PS3_VSYNC=0` | The window (Cmd+F toggles fullscreen) |
| `PS3_UPSCALE=metalfx` | MetalFX spatial upscaling to the window's pixel size |
| `PS3_VIBRANCE`, `PS3_CONTRAST`, `PS3_VIGNETTE`, `PS3_GRAIN`, `PS3_LUT=<png>`, `PS3_LUT_STRENGTH`, `PS3_LUT_PRESET=warm\|cool\|film\|vivid` | Picture filters (all off by default) |
| `PS3_MODS_DIR=<dir>`, `PS3_MODS=<pack,pack>`, `PS3_MODS_DUMP=<dir>` | Texture packs (`<16-hex key>.png`, first pack wins) and a texture dump to start one |
| `PS3RECOMP_METAL_FPS=1` | Frame-rate counter |
| `RSX_PACE_LOG=5`, `AUDIO_RATE=1` | Every 5 s: fps, frame-time percentiles, audio gaps (what to send with a report) |
| `PS3_VERBOSE=1` | The full runtime log (very large) |

Keyboard: Enter is START, Space is CROSS. A DualSense, DualShock 4 or Xbox
controller works through SDL.

A DualSense also reacts to the match (`port/pes_events.cpp` reads the score and the clock
from the game): on a goal the light bar flashes, the controller vibrates in three pulses
and, over USB, the goal is heard through its speaker; at half time and full time a long
vibration. Close Steam first: Steam Input takes the light bar and the speaker.
`PES_EVENTS=0` turns it off, `PS3_PAD_SPEAKER=0` keeps the speaker quiet,
`PS3_PAD_LIGHT=#rrggbb` sets the light bar's colour (`off` turns it off).

## Season 2026 profile

A test profile (a copy; the owner's saves are not touched) built with the
`tools/*_2026.py` scripts from public sources (CBF match sheets, ESPN rosters,
Wikipedia/Wikimedia crests, community kit and face packs):

- Série A and B 2026 with 20 clubs each (the stock Option File has 18 Série B
  slots; `port/pes_leagues.cpp` reads a 20-club layout).
- Club names in every game language; 2026 squads (names, shirt names, numbers)
  for the 40 Brazilian clubs and 49 Libertadores and Sudamericana clubs; the
  Libertadores list and the South American league replaced in place.
- 2026 home and away kits for the 40 clubs and crests for the clubs that were
  missing or sat in another club's slot, as texture packs.
- No player wears another player's face any more: 14 players got their own face
  back, the rest a fictional one; 63 more wear their real 2026 face from PES 2013
  PC face packs, as a texture pack (`faces-2026`).
- Positions, abilities, foot, height, age and nationality written for every
  renamed player, calibrated to PES 2013's scale: from eFootball's 2026 cards
  (pesdb.net) where collected, a position template elsewhere.
- The stadium creator's 20 stadiums carry 2026 names (only the names).

HD textures: a texture pack image may be larger than the texture it replaces
(the crest pack is 256x256 over 128x128), so kits, crests, faces and pitch
textures can go in at higher resolution from their sources. Faces from PES 2013
PC packs (same texture layout, 1024 or 2048) go in at 512x1024 or 1024x2048, two
to four times the PS3's 256x512.

## The app

[`launcher/`](launcher/README.md) is a desktop app (Tauri) that runs
`tools/run.sh` with your settings: Home, Graphics, Controls (labelled with
the football actions), Game, **Option File** (save profiles: the default
`rpcs3/` tree, copies, profiles installed from a PS3 save folder or a .zip)
and Advanced (rebuild, game log, debug mode). A control whose feature the
build does not have yet says so instead of doing nothing.

```sh
cd launcher && npm install && npm run tauri build
```

## Fixes made here

Most of the work is in the toolkit, shared with the other ports. Highlights:

- **Players invisible in the gameplay camera:** the far players' kits are baked
  into small main-memory render targets; the pixels stayed on the GPU, and the
  draw engine's surface table (64) filled up before kick-off and dropped draws
  silently. Write-back of small main-memory targets, and a 512-entry table.
- **Neon skin and black faces:** NV308A inline uploads stopped at 256 of 1792
  words, cutting every fragment program after 1 KB.
- **Striped kits:** linear mipmapped textures lost their pitch below level 0.
- **T-pose:** SPURS `JOBLIST` was not implemented, so animation never ran.
- **Exit after the title screen:** a vblank callback delivered inside another
  guest callback restarted at the top of the same stack.
- **Random freeze in a match:** the FIFO overrun fallback recycled the game's
  ring on a reading taken mid-update; now it needs 250 ms of no progress.
- **Performance (2026-11-05):** shadow depth converted on the GPU instead of
  two full GPU waits per frame; vertex constants staged by the rows a program
  reads; per-program memo; buffer pool; state bound only when it changes;
  thread QoS so the game stays on performance cores. From about 18 fps
  before this work to 60.

## Layout

| Folder | What it is |
| ------ | ---------- |
| `port/` | The CMake project: `main.cpp` (frame clock, vblank, QoS), `stubs.cpp`, `config.toml` |
| `tools/` | Build, run, lift, save installer, Option File and roster tools |
| [`launcher/`](launcher/README.md) | The desktop app |
| `docs/` | Inventory, compatibility, work list (pt-BR), Brazil 2026 data, screenshots |
| `patches/` | The toolkit changes this port needs, applied by `tools/setup_toolkit.sh` |

## License

Code in this repository: MIT ([LICENSE](LICENSE)). The toolkit is MIT by its
authors. Pro Evolution Soccer 2013 © Konami Digital Entertainment; this project
is not affiliated with Konami or Sony.
