# ROLLER for Amiga · Demo RC13

Race on **track 5** with **2, 5, 8 or 16 cars**. The same Amiga executable runs the software renderer and experimental OpenGL. This is an independent AmigaOS 3.x port of [ROLLER](https://github.com/FatalDecomp/ROLLER) for *Fatal Racing*, released in North America as *Whiplash*. Amiga port by DrUiD / HaCra.

[Download Demo RC13](https://github.com/DrUiD-of-HaCra/Roller-FatalRacing-Whiplash-68k/releases/tag/demo-rc13) · [Installation](#installation) · [Controls](#controls) · [Tests](#tests-and-limitations) · [Build](#build-on-a-pc)

[ROLLER on itch.io](https://druids-cave.itch.io/roller-for-amiga-68k) · [RC13 devlog and replay guide](https://druids-cave.itch.io/roller-for-amiga-68k/devlog/1901645/roller-for-amiga-rc13-take-over-a-replay-and-try-that-corner-again) · [Compare RC2, RC6 and RC13](https://druid-of-hacra.github.io/devlog/roller-amiga-rc2-to-rc13/)

## SDL runtime

RC13 uses the SDL 1.2.15-RTG r11 SDK and shared SDL12RTG.library 1.12. The startup log reports both the SDL version and the resident Amiga library revision. The minimum revision check remains 1.10 for software rendering. Use the supplied 1.12 library for OpenGL. With the r11 import libraries and the older 1.10 runtime, MiniGL initialization failed on glPushMatrix and Auto selected software. Check for `Renderer=opengl` in the startup log. For a matching rebuild, pass the unpacked r11 MiniGL SDK to `build.py --sdk`.

## RC13 opening and menus

Run the importer into a fresh directory. The US demo shows two logos followed by a 16-car demonstration lasting about 50 seconds. Press a key or click to skip the current stage. The main menu replays the race after 30 seconds of inactivity or on F11. Use `Track5Cars attract full auto` to skip the movie and start the race demonstration. Use `Track5Cars menu full auto` to go straight to the menu.

Esc or CD32 Play during a race opens Configuration. Continue resumes the race. Quit Race returns to the front end. Sound and Controls offer volume and gearbox options. Exit to Workbench asks for confirmation. F10 opens the main menu directly.

Press **G** for Graphical Detail. Use up/down to select and left/right to edit. Choose Done to apply and save, or Esc to cancel. The 16 rows follow the DOS order. Display changes output resolution. Screen Size changes the view from 50% to 100% in five steps. Perspective Correction is switchable in software and fixed on the GPU. Use **S** for Amiga Settings.

## Race setup

Use arrows and Enter to choose an item. Space starts the race from the main page. Esc backs out one level and resumes play from the main menu. Select Quit to exit. F2 opens the compact race setup and S opens Amiga Settings. In Driver, type up to 12 letters or digits and press Enter to save.

The menu uses the original palettes, a rotating car mesh and an elevation preview from the track. The upper-right FPS counter is on by default. Change Show FPS in Amiga Settings > Display and press Enter to save. H switches instruments and F1 shows the separate profiler. The map tracks the field and the starting grid shows driver labels. The chase camera follows the road during takeoff. Moving ramps account for surface flags and landing damage also applies to rivals. At the finish Enter cycles results, podium and applicable cup standings. Space continues.

The interface is adapted to 320x200. Rival names are placeholders. Camera motion, AI and impacts still need side-by-side testing against DOS. The diagnostic command `Track5Cars frontcheck auto` saves 24 BMPs in a disposable game directory and simulates a finish. In OpenGL the race BMPs contain the overlay only.

## Earlier features

This single-player release includes the Amiga executable, importer and matching SDL SDK. Supply the original US Whiplash demo and import it into a new directory. Older installations lack the additional engine, gearshift and race samples.

The Workbench launchers open the main menu. Choose Race Setup for a circuit outline, team preview, grid, mode and sound levels. Choose Time Trial for five solo laps. Tab in the menu shows the best clean laps. Recovery invalidates the current lap. Playback and practice are excluded from the records.

| Control | Action |
| --- | --- |
| Q / E / A | Shift down / up / return to automatic |
| Hold V / Backspace | Look back / recover the car |
| K | Save settings outside the menu |
| [ and ] | Select one of four local replay slots |
| N / J | Save to the selected slot / play it |
| Tab / period / Home during playback | Pause or resume / advance 10 ms while paused / restart |
| D while paused in a replay | Take over the car for practice. Save separately with N. |

The first usable SDL joystick is opened at startup. Left and right steer. Up or red accelerates, down or blue brakes. On CD32 pads, Play opens the menu, green cycles cameras, yellow recovers and the shoulders shift gears. In menus use directions, red to confirm, blue to go back and green for records. Blue also opens setup from the intro. The controller tests simulate button states. Physical CD32 hardware still needs testing.

Collision, jump and AI behaviour still need comparison with DOS. The menu is adapted for Amiga. Network play and split screen are out of scope for this build.

## Installation

Use a **68060 with FPU**, RTG and AHI unit 0. OpenGL requires MiniGL 29.1 or later and a compatible 3D driver. The Software launcher also works without MiniGL.

1. Extract the **ROLLER-Demo.zip** or **ROLLER-Demo.lha** release asset on a PC. GitHub's automatic source download requires a separate build.
2. Open a terminal inside ROLLER-Demo. Use Python 3.10 or later and the original US Whiplash demo. Choose a new output directory. RC13 imports the menu artwork and additional sound effects.

~~~text
python build/demo/install.py --source whipdemo.zip --out FatalDemo
~~~

Alternatively, the importer can download the archive from Internet Archive and check its SHA-256 digest.

~~~text
python build/demo/install.py --download --out FatalDemo
~~~

3. Transfer FatalDemo to the Amiga with all subdirectories and .info files. Keep this installation private. The converted files contain original game data.
4. Back up your existing SDL12RTG.library and quit SDL programs. Copy the supplied **Libs/SDL12RTG.library** to **LIBS:**. Reboot to clear older resident versions. Run `Version LIBS:SDL12RTG.library FILE` to check for **1.12**. RC6 shipped with 1.10.
5. Configure AHI unit 0 and open FatalDemo. Double-click one of the icons below. They use C:IconX. In AmigaShell, change to FatalDemo and run `Execute Start` for Auto.

| Workbench icon | When to use it |
| --- | --- |
| ROLLER Auto | Try OpenGL first and fall back to software if the context cannot open. |
| ROLLER Software | Force the 68060 renderer, including on machines with 3D drivers. |
| ROLLER OpenGL | Require MiniGL. A setup error ends the program and prints a diagnostic. |

**Optional music** requires NumPy and a local helper built from `tools/Music.cpp` with libADLMIDI. Add `--music Music.exe` to either import command. Sound effects work without music.

## Amiga Settings

Press **S** in the main menu or during pause. Select a row with up/down, change with left/right and switch tabs with Tab or green. Mouse clicks toggle boxes, drag sliders and select tabs. Enter or red applies and saves all three pages to Video.cfg. Escape or blue discards the draft. Close setup with F10 to resume the same race.

| Page | Settings |
| --- | --- |
| Display | Fullscreen, view preset, depth, terrain, light UV, roof UV, renderer, FPS |
| Renderer | Left and right walls, cars, scenery, car and scenery distances, distant car models, LOD distance, profiler |
| Mipmaps | Mip depth, global cap and four individual texture caps |

The header shows the current renderer. Change Renderer on Display during a race. Auto tries OpenGL and falls back to software on initialization failure. Software forces CPU rendering. OpenGL requires MiniGL. The header identifies QuarkTex NG when the loaded library reports it. The launcher's renderer argument takes precedence at startup. Starting without a renderer argument restores the saved selection. MiniGL uses its own texture and depth handling. The page labels CPU raster settings when using OpenGL. The global cap shows CUSTOM when individual limits differ. Reducing the mip depth can raise the minimum texture widths. Changing a cap can enable mipmapping.

Normal launches restore Video.cfg before opening the display. An explicit command line size overrides the saved size and window mode. K outside the menu also saves live video settings. Rename Video.cfg to reset video overrides. Benchmark runs use command line options. Run `Track5Cars videocheck opengl` from a test installation to exercise five mode changes and a cancelled edit. This test writes qaVideo.cfg and BMP files. `Track5Cars frontcheck software` checks 38 menu and driving states and saves a screenshot of each. Use a disposable installation.

## Video and texture settings

The launchers start at 320×200. For a different mode use AmigaShell. These examples use bare renderer defaults. To keep the icon preset at a different resolution, append `640` or `800` to the Track5Cars line in a copy of the launcher.

~~~text
Stack 2097152
Track5Cars 5 software 320
Track5Cars 5 opengl 640
Track5Cars 5 auto 800
~~~

The three choices are 320×200, 640×400 and 800×600. Larger modes need more video memory. The intro and sky use a 320×200 source. Software races still project onto the original coordinate grid. The OpenGL path draws race geometry through MiniGL.

At 640×400 the menus, pause screen, settings, HUD text and results use the original DOS font from `menu640.bin`. The game scales this interface to 800×600. Instrument sprites retain their original resolution. At 320×200 the menu uses a compact 5×7 font.

The importer also extracts the results and winner backgrounds into `results640.bin`. Run the updated importer in a fresh directory to generate both files. Older installations without `menu640.bin` use the 320×200 interface.

The software preset uses Z32, near-to-far terrain and distant car sprites from 12,000 game units. It replaces the RC1-Guard12 visibility table. The texture limits keep road markings at up to 128 texels, walls and cars at 64 and background at 32. The GPU has its own texture and depth handling. Use Software for comparing the CPU-specific options.

~~~text
Track5Cars full software mip=7 mipbg=32 mipwalls=64 miproad=128 mipcars=64 lod=sprite far=12 terrain=front
~~~

## Tests and limitations

RC13 was tested in WinUAE with the software renderer and QuarkTex NG. The tests cover the menu, mode changes, a short solo replay and record storage. In WinUAE, turn off compiled FPU if replays drift. CPU JIT can stay enabled.

Earlier RC2 tests covered the track 5 grid with 16 cars at all three resolutions in Software, QuarkTex and separate Wazp3D sessions. Auto fell back to the CPU when MiniGL was missing. The launch icons were read with icon.library. These checks cover loading and short runs. Real 68060 and graphics card testing is still needed.

* With Wazp3D, a sequence of launches stalled at 640×400. Start a fresh session or select Software if this happens. Auto handles an error returned by the driver. It cannot recover from a driver hang.
* A software depth test with JIT and compiled FPU enabled found 40 differing depth values in 768,000 comparisons. All pixel colours matched. The same test passed with compiled FPU disabled and on the non-JIT 68060 profile. Use the latter for regression tests.
* For timings, use F1 or F2. Emulator frame rates depend on the host. A grid test includes AI and physics. The intro plays recorded positions.

To repeat the short tests from the installed game directory, set the stack as above and run the following commands separately.

~~~text
Track5Cars depthcheck software mip=7 mipbg=32 mipwalls=64 miproad=128 mipcars=64 lod=sprite far=12 terrain=front
Track5Cars introsmoke auto
Track5Cars racebench grid16 full auto 320
~~~

## Build on a PC

The public build target is the track 5 demo. The full target requires a separate retail manifest and game files. Use Python 3.10+ and the m68k-amigaos GCC toolchain with the nix20 runtime on PATH. The unpacked release includes the matching SDK, SDL12-RTG sources, import libraries and runtime. In that directory run `python build.py`. In a Git checkout point the build at the unpacked release, for example `python build.py --sdk ../ROLLER-Demo`. The output is in `build/demo`. Then follow the import steps above.

## Controls

| Key | Action |
| --- | --- |
| Enter / F10 | Start a race / open the race menu |
| Arrow keys | Steer, accelerate and brake |
| F3 / F4 | Cycle camera / toggle fullscreen |
| F7 / F8 | Change car / grid size |
| F9 / F11 | Change view distance / toggle doubled scanlines |
| G | Switch between SPRINT and FULL during a race |
| Z / Shift+Z | Toggle depth testing / toggle hybrid rendering in software |
| Space / Left / Right in the intro | Pause or resume / previous frame / next frame |
| T / C / B / O | Toggle road textures, cars, car textures or scenery |
| F1 / F2 | Show timings / toggle CSV recording |
| I / M | Return to the intro / toggle imported music |
| 1 / 2 / 3 | Cycle road, car and scenery distances |
| 4 / 5 / 6 | Cycle distant car models, their distance and clouds |
| 7 / 8 | Change terrain order and texture mapping |
| 9 / 0 | Cycle mip depth and the global texture cap |
| Shift or Ctrl with 1-4 | Lower or raise the cap for background, walls, road or cars |
| Alt+Enter | Toggle fullscreen |
| Esc | Open Configuration, go back or resume |

## Motivation

I spent a lot of time browsing through games from the ’90s whose source code was already available. I was looking for something that had never made it to the Amiga and would be a real challenge to get running on one. I ended up picking a racing game, *Fatal Racing*.

I’d started working on [SDL12-RTG](https://github.com/DrUiD-of-HaCra/SDL12-RTG) because I wanted to bring a few more games to the classic Amiga. With [DruidFire](https://github.com/DrUiD-of-HaCra/DruidFire68k) I could measure how long it took to draw a frame and get it onto the screen. Now I wanted to see what would happen with sixteen cars on the starting grid.

I can follow a car over a jump and repeat the same race with the car textures switched off. I can also stop the recorded intro on a particular frame and compare the road, the cars and the skyline with the PC version.

I want to keep the way the cars handle, the layout of the tracks and the look of the indexed artwork as close as I can to the original. My current goal is a playable **10–15 fps on a 100 MHz 68060** and **25–30 fps on a Vampire V4**. I still need to test both targets on real hardware.

## Source layout

* `src/amiga` handles SDL 1.2, input, sound and timings.
* `src/game` handles startup, races, cups and replays. `src/ui` contains the menu and sprite loader.
* `src/track` reads track geometry and textures. Edition.h defines the supported tracks and audio buffer sizes.
* `src/physics` handles vehicle movement and contact. `src/render` contains projection, clipping, scan conversion and cameras.
* `src/roller` holds selected upstream files. `src/roller-adapted` contains the adapted engine, traffic routines and compatibility declarations.
* `src/checks` holds built-in diagnostics. The .inc files share private state with the C unit that includes them.
* `tools` converts locally supplied data. `data` contains file names, sizes and hashes.

For a quick check, run `Track5Cars session` and `Track5Cars field` in a disposable copy of the installation. `Track5Cars verify` renders three views per track and writes PGM files. `Track5Cars introcheck` writes 15 more. These commands can overwrite earlier diagnostic output.

## Credits and licensing

Gremlin Interactive developed *Fatal Racing*. Interplay published *Whiplash* in North America. The ROLLER team made this port possible. See [the upstream revision used here](https://github.com/FatalDecomp/ROLLER/tree/306ee81ea02e63f8271edc9e68b0057af5e1c0da), [source notes](AUTHORS.txt) and the [GNU GPL version 3](LICENSE).

The original game, trademarks and game data belong to their respective owners. No game data archive is included. This is an independent fan project.

SDL12-RTG is distributed in the release assets under its own terms. See SDK/COPYING and SDK/CREDITS. MiniGL and 3D drivers are supplied by the user. AI tools assisted with development, testing and analysis.
