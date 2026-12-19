# Roadmap

🌐 **English** · [Português (BR)](ROADMAP.pt-BR.md)

Status of the native PES 2013 (`BLUS31029`, update 01.04) port to macOS/arm64
and what comes next. `[x]` = done and verified; `[ ]` = to do. The day-to-day
work list, in Portuguese, is [docs/O_QUE_FALTA.md](docs/O_QUE_FALTA.md).

## Status at a glance (2026-12-19, launcher 0.1.14)

- **Runs:** boot, logos, title, first-run setup, menus in Portuguese, team
  select, line-ups, anthem and full friendly matches with Data Pack 6 and an
  Option File. A friendly has been played to the end in a window.
- **Speed:** since 0.1.7 the toolkit is upstream ps3recomp `e85647a3` plus this
  port's patch, and the scenes the game draws at 30 fps (replays, cut-ins) are
  drawn at 60 (`PES_FPS60`, 0 turns it off). Headless match, quiet Mac: 57-60
  fps at 128-143% of a core, about 24% less CPU than 0.1.6 in the same walk.
  Memory flat over 22 minutes of a match.
- **Picture:** `PS3_RES_SCALE=auto` (the launcher's "Automatic") picks the
  largest quarter step that fits the screen the game is shown on, so a 1440p
  monitor gets 2 (1:1) instead of a soft 2.5; sharpen default 0.6. Since 0.1.8
  the blur behind close-ups and the pitch no longer show stripes above scale 1.
- **0.1.8 fixes:** a freeze as a match loads (the FIFO ring recycle lost a lap
  of commands, flips among them); hitches when HD pack textures first appear
  (now decoded ahead on a background thread, about 870 MB of RAM for the full
  pack set); crackle on the speakers (the audio queue depth and the late-block
  wait were lost in the move to e85647a: 32 holes in a headless match before, 1
  after).
- **0.1.12 fix:** a freeze on team select when switching clubs quickly
  (issue #7). The runtime's semaphore table had 256 slots; scrolling quickly
  went past that, creation failed silently and a file request was left with a
  "semaphore" id that was leftover memory. Now 8192, as for mutexes.
- **0.1.13 fix:** after about 1000 club changes on team select, the
  home club's 3D player stopped showing for good. PES starts a short-lived
  "saveDataLoad" thread for every kit and emblem it loads, and the runtime never
  gave a finished thread's stack back: after 3045 of them the 240 MB stack
  region was used up and new threads failed silently. Stacks are now reused
  (20 minutes of fast scrolling, 8147 threads: the model still loads).
- **0.1.14 (Android):** the Vulkan backend copies only the vertex-program
  constant rows each program reads (frames that missed the 30 fps cadence on the
  tablet: 18-23% -> 10-12%), and the on-screen controls are laid out like a
  mobile football game (auto sprint, attack/defence labels, swipe up for the L1
  version of a pass or shot). The release now has an Android source zip.
- **Not yet tested on the new toolkit:** a whole long match, the Master League,
  a physical controller.
- **Next:** the replay-start audio spike; a career mode test on the new toolkit.
- **Windows x64 (experimental, Vulkan):** menus, training and matches at 60 fps,
  internal resolution up to 4K, SMAA and CAS (2026-11-27). [Windows guide](docs/WINDOWS.md)
- **Android arm64 (experimental, Vulkan):** boots, reaches the menus and plays
  matches, tested on one device only (Lenovo Idea Tab Pro Gen 2, Adreno 825,
  2026-12-12). Close to full speed in matches: pipelines kept on disk (shader
  compiles 8.3 s -> 0.2 s on a second run), GPU waits per frame cut from about 7
  to 1-1.6, some frames still over 40 ms; short holes in the game's own sound
  mix at heavy moments; 720p with SMAA and 8x
  anisotropic filtering; texture packs; the Adreno shader-compiler crash is
  fixed and being confirmed; on-screen controls in a football layout, being tested. [Android](README.md#android-experimental)
- **Not yet:** Linux, online.

---

## What is missing to be 100% playable

### Blockers

- [ ] The one-frame spike (112-207 ms) when a replay starts or the scene
  changes, which is where the remaining audio gaps are. Not shader compiles
  (3 new shaders in a whole match). Profiled on 2026-11-06 (`PES_SPIKE_MS`,
  `PS3_FTRACE`): in the windows where audio falls behind, the spike is the title itself busy
  (130-535 ms without asking for a frame) and its audio mixer starved of CPU; not textures,
  shaders or pipelines. Two fixes ready, off until a measurement on an idle machine:
  `PS3_PPU_BOOST_BELOW=700` (higher priority for the title's audio threads) and
  `AUDIO_ELASTIC=12` (64 ms of queue instead of 43). The A/B run with other games open could
  not decide.
- [x] Crackle and hiss as a match starts (2026-11-14): the title's audio threads
  (`_cellsurMixerMain` and CRI's) lost the CPU to the loading threads, and the mixer waited for
  the late block until the Mac's queue was empty, without sending the event the title needs to
  write it. `tools/run.sh` now sets `PS3_PPU_BOOST_BELOW=450`, and the wait stops at half the
  queue. Headless match starts on a busy Mac: 49 and 22 holes in the mix before, 1 and 0 after.
  Not yet heard in a window.
- [x] Clicks in the match commentary and crowd (2026-11-08): the mixer sent blocks in bursts
  as CoreAudio freed room, and under match load the title wrote them out of order. Blocks
  now go out on the clock, 5.33 ms apart. Recorded mix of the same match: hundreds of seam
  jumps per 10 s before, 4 in 6 minutes after.
- [ ] Confirm in a window, with the final build, on a quiet machine: 60 fps in
  play and clean sound. Fixed on 2026-11-11, not tried in a window: with the window covered,
  minimized or on another Space, macOS held each frame for up to 1 s (`present` 525-1055 ms in the
  2026-11-08 log) and the sound broke with it; the frame is now drawn and only the present is
  skipped (`PS3_PRESENT_WHEN_HIDDEN=1` brings the wait back). The title's own spike (589 ms at a
  scene change) remains, beyond the audio's 43 ms margin. Other heavy processes on the Mac take it to 15-20 fps.
- [x] One headless test run ended at about 490 s with no crash report and no
  exit status recorded; the next run went past 590 s. Exit status is now
  recorded by the test scripts. On 2026-11-06, 9 headless matches (one of 15 min, the
  others 7-10 min) ended without a crash, only by the requested stop.

### Game modes

- [x] Master League in Latin America with the 2026 profile: create, save, load (2026-11-13,
  headless). It closed the game because the 2026 Libertadores pushed the Master League over its
  8000-player save; national squads now use club players (`tools/fix_national_squads_2026.py`).
- [x] Become a Legend: create, save, load (2026-11-15, headless).
- [x] Master League: matches to full time and back to the menu without hanging (2026-11-15: a
  destroyed semaphore made the game wait on another thread's one; 3 of 3 after the fix).
- [ ] Master League: play a whole season.
- [ ] Saving and loading an edited Option File from inside the game. Done on 2026-11-13,
  headless: Edit > Save writes the whole EDIT (7.9 MB), byte for byte what the tools write, and
  the game reads it back at every start. Not yet: saving after an edit made in the game.
- [x] Online modes fail cleanly offline (headless, 2026-11-11): Online Community > My
  communities goes back to the menu without a message, no hang. The network dialog answers
  "connected" and the game then sees PSN offline; a "not connected" answer would let it show
  its own message.
- [x] Trophies: the trophy context is created and registered, and the saved data loads, with
  no error. Unlocking one was not tried.

### Window

- [x] Clean exit: closing the window, Cmd-Q or SIGTERM ends the process (after a save in progress); it used to keep running with no window (2026-11-06, SIGTERM tested headless; the close button not yet seen).

### Controls

- [x] Keyboard (Enter = START, Space = CROSS) and DualSense through SDL.
- [x] DualSense in the match (2026-11-14): goal (light, three pulses, sound through the speaker
  over USB) and the half-time and full-time whistle, read from the game's score and clock. Seen
  headless: two goals and half time detected on time. Missing: the light in the player's team colour.
- [ ] Map the full PES control scheme in the launcher and test it in a window.
- [ ] Virtual keyboard: with a window, when the game asks for text (the profile's name, a
  player's), a macOS alert opens with the initial text filled in, and what is typed goes back to
  the game, accents included (2026-11-13). Headless, or with `PS3_OSK_TEXT`, the answer is
  automatic as before (seen in the first-run setup). The alert is not yet seen in a window.

### Video

- [ ] `.sfd` movies: the opening (`pes12ci.sfd`, the PES logo animation) and the menu background
  (`pes_topBG_*`) decode: frames recorded 2 s apart change (2026-11-13). The competitions' openings
  (`pes13cl_*`, `pes13el_*`, `pes13lb_*`), played when entering them, are not checked.

---

## After it is playable (improvements)

### Graphics and resolution

- [x] Internal resolution 1080p / 1440p / 4K (`PS3_RES_SCALE`): about 59 fps in play at 1x, 1.5x and 2x (headless)
- [x] Supersampling: an internal picture larger than the window is reduced into it with a
  Lanczos filter (`PS3_DOWNSCALE`, on by default; 2560x1440 into 1920x1080 seen in a window)
- [x] HD pitch: the game's two pitches seen in matches at 4096x2048 with grass grain (`gramado-hd`, seen at 2560x1440).
- [x] HD faces: 2026 faces at 512x1024 or 1024x2048 (`faces-2026`, 63 players).
- [ ] HD for the pitches of the other stadiums, the ball, the crowd and ad boards.
- [x] Window modes, window size, screen, vsync (2026-11-05, in the build; not yet seen in a window).
- [x] Picture filters: vibrance, contrast, vignette, grain, colour LUT and presets (unit-tested).
- [x] MetalFX spatial upscaling (unit-tested; not yet seen in a window).
- [x] Texture packs (`PS3_MODS`) and the texture dump (a test pack replaced title-screen textures headless).
- [ ] Ultrawide aspect (wider view, HUD kept 16:9): needs a projection patch for this game.
- [x] Anisotropic filtering 16x by default, FXAA, sharpening.

### Performance

- [x] Optimised build: `-O2` runtime, `-O1` lifted code.
- [x] Quiet log by default (`PS3_VERBOSE=0`).
- [x] Game threads on performance cores (QoS); 59.94 Hz vblank.
- [x] Shadow depth converted on the GPU (no GPU wait per frame).
- [x] Vertex constants staged by range, program memo, buffer pool, bind only
  changed state, whole-range vertex fetch.
- [ ] Replays at 60: the game itself paces them at 30; changing that risks
  running them at double speed. Investigate only after the rest.

### Brazil 2026

- [x] Read the Option File's rosters (players, teams, CRC) and write a test save.
- [x] Collect the 40 Série A/B clubs and the 2026 cup participants with sources.
- [x] Série A and B with 20 clubs each, names in every language, 2026 squads
  for the 40 clubs (2026-11-05, seen headless).
- [x] Libertadores 2026 (38 clubs) and the South American league (18
  Sudamericana clubs) with 2026 squads; crests from Wikimedia.
- [x] 2026 kits 1 and 2 for the 40 clubs, as a texture pack (seen in the team picker).
- [x] No player wears another player's face (14 own faces, the rest fictional).
- [x] Positions, playable positions, abilities, foot, weak foot, form, height,
  age, nationality written for all 2,265 renamed players (2026-11-06; seen in
  Edit > Players). Abilities calibrated to PES 2013's scale.
- [x] Of those, 977 of 2,265 have their eFootball 2026 card (all 89 clubs searched, 2026-11-11); the other
  1,288 have no card on eFootball (mostly Série B) and use a position template.
- [x] Real 2026 faces as a texture pack: 97 players of 17 clubs, at 2-4x the PS3
  resolution. All 97 in Edit (keys recaptured on 2026-11-07 and checked on screen for
  Flamengo); 95 of 97 in matches (2026-11-13), keyed from automatic friendlies with the bench players starting
  (2026-11-11). Some faces come out with different bytes from run to run; the pack carries
  each variant seen (alias keys).
- [ ] The last 2 faces in matches (Marçal, Allan: their match texture pairs with no Edit
  face). Felipe Anderson and Khellven were keyed on 2026-11-13 by starting them for Flamengo
  in a copy of the save. 14 linked faces get no texture of their own in Edit, even after a
  second unused special face (Arthur Dias, Gabriel Delfim, Jean Lucas, Everaldo...); 3 source
  files hold no usable face texture. Of the 54 files with no 2026 player, 4 are now matched
  by club and name (Dudu, Danilo, Nacho Sosa, Isidro Pitta) and wait on the same Edit problem.
- [x] The stadium creator's 20 stadiums renamed for 2026 (every Série A club
  has its stadium's name); only names, the looks stay.
- [ ] Kits for the foreign clubs: no 2026 source found.
- [ ] New 3D stadiums (Bombonera, Allianz Parque...): would need converting a
  whole stadium model; the game has only Maracanã, Morumbi, Vila Belmiro and
  the Monumental.
- [x] A match, Master League and a Libertadores played through with the profile (2026-11-15, headless).
- [x] Copa do Brasil 2026 as a Copa KONAMI with the 32 clubs of the 5th round:
  the 4 not in Séries A/B (Confiança, Jacuipense, Paysandu, Barra-SC) in unused
  slots, with CBF match-sheet squads, generic faces and their crests (13/11/2026).
  The cup itself is created by the player in game; not yet played through.
- [ ] Brazilian Portuguese commentary: inventoried, not replaced.

### App to install and play (launcher)

- [x] Tauri app adapted from the Resistance 2 launcher, with inFAMOUS 2 extras.
- [x] Option File profiles (default tree, copies, PS3 save folders, .zip).
- [x] Honest settings: a control whose variable is not in the build says so.
- [x] First launch of the game from the app, in a window (sessions from 2026-11-06 to 11-08 in the launcher logs).
- [ ] Release `.dmg`, install and rebuild from the app.
- [ ] RecompLauncher: the profile (`recomplauncher.json`), the launcher's
  headless `--prepare` / `--play` and `scripts/package-recomplauncher.sh` are
  in, and release v0.1.0 carries that zip; a full prepare on a clean Mac and the
  listing on recomplauncher.com are still to do (launcher README,
  "RecompLauncher").

### Other platforms

- [x] Windows x64 build: clang-cl, Vulkan backend, toolkit on sp00nznet/ps3recomp `e85647a3` with this port's changes (`patches/ps3recomp-e85647a-pes13-windows.patch`), scripts in `tools/windows/`. The toolkit's test title boots through the port's runner (2026-11-27).
- [x] Windows: boot the recompiled PES 2013 to the main menu (2026-11-27).
- [x] Windows: matches at 60 fps, at 1x and at 1440p/4K internal, with SMAA and CAS; audio with no gaps in training (2026-11-27).
- [x] Windows: internal resolution (`PS3_RES_SCALE`), 16x anisotropic, SMAA, CAS sharpening, vibrance and contrast on Vulkan (2026-11-27).
- [ ] Windows: a whole match, a long session and the controllers checked.
- [ ] Windows: broken kits with `VK_DRAW_BATCH_ASYNC`/`PES_SPLIT_PRESENT` (off by default; cause open).
- [x] Windows: texture packs (`PS3_MODS`, the dump, re-read while the game runs) and HD faces through Real-ESRGAN (2026-11-28).
- [ ] Windows: what is still Metal-only (FXAA, colour LUT, grain, MetalFX, on-screen keyboard, audio device choice) and the launcher.
- [x] Android arm64: native build on Vulkan with the scripts in `tools/android/` (NDK r27); boots, reaches the menus and plays matches on a Lenovo Idea Tab Pro Gen 2 (Snapdragon SM8735P, Adreno 825, Android 16), the only device tested (2026-12-12).
- [ ] Android: confirm the Adreno shader-compiler fix (SPIRV-Tools legalization and optimisation) over long sessions; per-register shader variables as lasting hardening.
- [x] Android: texture packs; 720p with SMAA and 8x anisotropic filtering by default; the picture comes back after the app returns from the background (fixed, being confirmed).
- [x] Android: Vulkan pipelines kept on disk (shader compiles on a second run 8.3 s -> 0.2 s); GPU waits per frame cut from about 7 to 1-1.6 (framebuffers destroyed once the GPU is done, scratch depth grown once, colour snapshots in the open batch); window capped at 1920x1200 (present 11 ms -> 2-7 ms); draws in a row into one target share a render pass (2026-12-12).
- [ ] Android: full speed in matches. Hold `PES_FPS=30` (2-14 frames over 40 ms per 10 s are left, the game's own work), then 60. Being measured: clears inside the next render pass; later, frames in flight instead of one wait per frame.
- [x] Android: the audio threads' priority boost works on Linux/Android (nice -16, confirmed on the device); the device never runs dry.
- [ ] Android: clean sound. Short holes are left in the game's own mix at heavy moments: CRI's sound renderer (SPU) takes about 4 ms of every 5.3 ms block on the tablet. It now wakes when the block is requested instead of on a 1 ms poll (being measured); next, make its work cheaper.
- [x] Android: vertex-program constants copied by the row range each program reads, as Metal already did (off-cadence frames 18-23% -> 10-12%, frames over 37 ms in the demo match 268-617 -> 72-118; 2026-12-18).
- [x] Android: on-screen controls in a football layout: auto sprint at the stick's rim, attack/defence labels inside the buttons, swipe up = L1 version, nearest-button hit test, layout editor (0.1.14).
- [ ] Android: on-screen controls confirmed by playing whole matches; other devices and GPUs (Mali, older Adreno). No APK in the releases: it holds code compiled from the game; the release has the source.
- [ ] Linux.

---

## Done and finished

### Boot and pipeline

- [x] Disc and update inventoried; 01.04 decrypted (NPDRM rev 0x19, free licence).
- [x] 23,462 PPU functions lifted; 9 SPU images and 2 SPURS jobs lifted.
- [x] `stop 0x110` (SPU receive event): the black screen at boot.
- [x] `PS3_HDD1_ROOT` for the system cache: the stuck loading screen.
- [x] Nested guest callbacks on their own stack: the exit after the title.
- [x] On-screen keyboard events: the stuck difficulty page.
- [x] Unlifted SPURS job loaded where the kernel does not clear it.

### Graphics

- [x] Far players and referee (surface table, main-memory write-back).
- [x] Fragment programs complete (NV308A inline upload).
- [x] Kits not striped (mip pitch).
- [x] Animation (SPURS `JOBLIST`).
- [x] Random match freeze (FIFO ring recycle needs 250 ms without progress).

### Toolkit

All of the above live in the shared toolkit and help the other ports too. They
are carried in `patches/` and applied by `tools/setup_toolkit.sh`.
