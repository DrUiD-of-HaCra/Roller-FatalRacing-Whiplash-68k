# ROLLER for Amiga · Demo

**[Download the Demo release](https://github.com/DrUiD-of-HaCra/Roller-FatalRacing-Whiplash-68k/releases/tag/demo-rc1-guard12)** · Track 5 · 5, 8 or 16 cars · AmigaOS 3.x · 68060 with FPU · RTG

Extract the release ZIP or LhA on a PC. In the ROLLER-Demo folder run the following command with Python 3.10 or later to fetch and verify the original US Whiplash demo. You can also [import a local copy](#bring-your-own-game-data).

~~~powershell
python build/demo/install.py --download --out "FatalDemo"
~~~

Copy the resulting FatalDemo folder to the Amiga. Install the shared library, configure AHI unit 0 and run **Execute Start** in that folder from AmigaShell. If you downloaded a source archive, [build the executable first](#build-on-a-pc).

An unofficial AmigaOS 3.x port of [ROLLER](https://github.com/FatalDecomp/ROLLER), the open-source project for *Fatal Racing* (released in North America as *Whiplash*). Developed by **DrUiD / HaCra**.

**Required for Demo** — [Download SDL12RTG.library 1.6](https://github.com/DrUiD-of-HaCra/SDL12-RTG/releases/download/1.2.14-shared-r5/SDL12RTG.library) and install it in `LIBS:` on the Amiga. [Installation](#install-the-shared-library) · [Shared r5 release and SDK](https://github.com/DrUiD-of-HaCra/SDL12-RTG/releases/tag/1.2.14-shared-r5)

[Motivation](#motivation) · [Current build](#current-build) · [Build](#build-on-a-pc) · [Game data](#bring-your-own-game-data) · [Controls](#controls) · [Source layout](#source-layout) · [Credits](#credits-and-licensing)

## Motivation

I spent a lot of time browsing through games from the ’90s whose source code was already available. I was looking for something that had never made it to the Amiga and would be a real challenge to get running on one. I ended up picking a racing game, *Fatal Racing*.

I’d started working on [SDL12-RTG](https://github.com/DrUiD-of-HaCra/SDL12-RTG) because I wanted to bring a few more games to the classic Amiga. With [DruidFire](https://github.com/DrUiD-of-HaCra/DruidFire68k) I could measure how long it took to draw a frame and get it onto the screen. Now I wanted to see what would happen with sixteen cars on the starting grid.

I can follow a car over a jump and repeat the same race with the car textures switched off. I can also stop the recorded intro on a particular frame and compare the road, the cars and the skyline with the PC version.

I want to keep the way the cars handle, the layout of the tracks and the look of the indexed artwork as close as I can to the original. My current goal is a playable **10–15 fps on a 100 MHz 68060** and **25–30 fps on a Vampire V4**. I still need to test both targets on real hardware.

### RC1-Guard12

Run **Execute Start** for the full view of track 5 with Z32 depth testing. Nearby cars use polygon models. At 12K game units the renderer switches to sprites drawn from the models at runtime. The change can be visible as cars approach. FRONT draws terrain from near to far. A table of visibility hints for this circuit selects small faces for an extra depth check. The renderer only skips a face after checking the current depth buffer.

**Upgrading from RC1-zbuf?** Copy both `Track5Cars` and `Start` from `build/demo` into your installed demo. Back up any custom Start script first. You can also launch the preset manually after setting the stack.

~~~text
Stack 2097152
Track5Cars full lod=sprite far=12 terrain=front
~~~

For polygon cars at every distance, use `Track5Cars full lod=full terrain=front`. During a race, keys **1–3** adjust road, car and scenery distances. **4** cycles distant car models, **5** changes the threshold, **6** toggles clouds, **7** changes terrain rendering and **8** switches terrain texture mapping. F1 shows timings. Earlier performance tables below refer to previous builds.

### Depth testing introduced in RC1-zbuf

Use **Z** for a quick comparison on the same road. Keep Z32 on for the most reliable overlap between surfaces. [Read the test notes](https://druid-of-hacra.github.io/devlog/roller-amiga-z-buffer/) for measurements from the separate Full test build, including the difference between the intro and a race start.

### Repeatable intro benchmark

In a local build from this source, run `Track5Cars maxbench` from the converted game directory. After five warm-up frames, the benchmark draws 180 camera views from INTRO6, starting at frame 5 and advancing by ten source frames per sample. It uses full-screen 320 Ă— 200 with all graphics options, 16 recorded drivers, stereo effects and title music when installed. Esc cancels the test. The result includes elapsed milliseconds, FPS and the music buffer count. A count of zero means the music was silent.

Use `Track5Cars maxbench csv` for per-stage timings in a new profile file. Ignore the first five rows for comparisons. Compare FPS with CSV off and use the same music files and emulator settings for each build. This test measures rendering with the recorded driver positions. The race benchmark also runs physics and AI.

The renderer caches sine and cosine pairs for the discrete 14-bit camera and replay angles as they occur. This costs 128 KiB of extra memory. Continuous vehicle physics retains its existing math.

### Switching the Z-buffer

In the normal build, press **Z** during the intro or a race to toggle between full Z32 and sorted drawing without depth testing. Press **Shift+Z** to switch to hybrid rendering. Press Shift+Z again to return to Z32. Pause the intro with Space and use the arrow keys to inspect adjacent frames. The selection lasts for the session.

F1 shows the current mode. Switching starts a new FPS measurement window. F2 logs the mode in the `zbuf` column alongside car LOD, terrain mode and sprite counts. The depth buffer stays allocated even when disabled. Sorting can show hidden objects, particularly on bends and at crossings.

Append `zbuf`, `noz` or `hybrid` as the last argument to choose a starting mode, for example `Track5Cars intro 250 noz` or `Track5Cars maxbench hybrid`. Benchmarks ignore renderer hotkeys. The optional builds below keep their fixed renderers.

### Optional renderer builds

Pass one of these switches to the normal build.py command. Each build has its own output directory under `build/demo`.

- `--renderer stats` writes to `stats/`. Run `Track5Cars spancheck >spans.csv` in the installed game directory. This uses the portable pixel loop and repeats the maxbench camera sequence. Use the normal build for FPS measurements.
- `--renderer z16` writes to `z16/`. This experimental build halves depth storage from 250 KiB to 125 KiB. It keeps full precision during interpolation but drops section priorities and reduces depth precision on writes. Overlapping surfaces may flicker or appear in the wrong order.
- `--renderer hybrid` writes to `hybrid/`. This experimental build uses section order for terrain and the road center when the track specifies no additional view range. Other polygons still use the full 32-bit depth buffer. Objects behind the road may show through.
- `--renderer noz` writes to `noz/`. Use the usual game or maxbench arguments. This experimental build removes the depth buffer and uses face culling and draw order. It draws detached terrain first, then places buildings, roadside panels, signs and barriers in section order from far to near. Intersections, slopes, buildings, cars and glass can be displayed in the wrong order. The normal build retains depth testing.

The `depthcheck` test reverses the drawing order of road sections. Both `z16` and `hybrid` failed this check on track 5. Use the normal renderer for order-independent depth testing.

The span CSV contains one row per sampled frame and layer. Samples count clipped polygon pixels before depth rejection. Rejected, transparent and written sum to samples. Repeated counts writes to pixels already written by another sample in this frame, including earlier layers. Perspective counts samples with perspective UVs. The eight length bins count horizontal spans after clipping. Background clears, particles, tire marks and UI overlays are excluded.

### Choosing a graphics mode

Press **F10** and select the graphics mode before starting a race. During a race **G** switches between SPRINT and FULL. The O key toggles scenery independently.

| Mode | View and scenery | Scene | Start fps |
|---|---|---|---:|
| FULL | Full track view, terrain and clouds | 320 × 200 | 7.26 |
| DOUBLE | Same view and scenery as FULL | 320 × 100, lines doubled | 9.42 |
| SPRINT | Up to 12 sections ahead, no extra sections, outer terrain or clouds | 320 × 100, lines doubled | 15.80 |

These are two 45-frame starts per mode on track five with 16 cars, stereo effects, music off and the WinUAE window in the foreground. I used the 100 MHz 68060 profile with JIT off and SDL12RTG.library 1.7 (shared r6). Version 1.6 remains compatible. DOUBLE is a good starting point if you want to keep the hills beside the road. SPRINT still draws nearby buildings, billboards and barriers.

With the same foreground checks, three **1,000-frame SPRINT runs** averaged **23.12–24.85 fps** individually on r6. Those longer runs include faster stretches after the start. I have yet to measure the full 1,000 frames in DOUBLE and FULL on this profile. These are emulation results.

### Earlier WinUAE results before I logged window focus

I ran RC1-stereo on track five with 16 cars, stereo effects, music off and JIT disabled. SPRINT shortens the view distance and draws alternate scene lines at 320 × 200. Both tests skip five warm-up frames.

**Race start (45 frames).** On the 100 MHz 68060 profile, `Track5Cars racebench grid16 sprint` averaged **15.08 fps with SDL r5** and **15.60 fps with r6 dev** across two starts per version. This covers 1.8 seconds of simulated driving per start.

**Long run (1,000 frames).** I compiled with `-DTOUR_BENCH` and ran `TourBench racebench grid16 sprint` for 40 seconds of simulated driving. The first run with r5 averaged 10.51 fps over its opening 45 frames and 8.64 fps overall on the 060. Even the opening frames varied between sessions.

| WinUAE profile and SDL version | Hardware goal | 1,000-frame average fps | Median | 95th percentile | MWIPS before / after |
|---|---:|---:|---:|---:|---:|
| 68060 at 100 MHz, r5 first run | 10–15 fps | 8.64 | 115 ms | 171 ms | 36.8 / 22.1 |
| 68060 at 100 MHz, r5 repeat | 10–15 fps | 20.33 | 45 ms | 84 ms | 35.0 / 37.5 |
| 68060 at 100 MHz, r6 dev | 10–15 fps | 9.79 | 105 ms | 160 ms | 36.0 / 22.3 |
| Vampire V4 profile, r5 first run | 25–30 fps | 52.80 | 18 ms | 29 ms | 88.0 / 67.1 |
| Vampire V4 profile, r5 repeat | 25–30 fps | 64.50 | 15 ms | 24 ms | 97.9 / 100.4 |
| Vampire V4 profile, r6 dev | 25–30 fps | 63.22 | 15 ms | 24 ms | 100.8 / 79.6 |
| Separate calibration near 80 MWIPS, r5 | — | 43.62 | 21 ms | 42 ms | 78.0 / 64.6 |

**The same r5 binary averaged 8.64 and 20.33 fps in two 060 sessions.** Another WinUAE instance was active during part of the retest. Whetstone readings varied with host conditions. These results cannot establish sustained speed on a real 060 or isolate the effect of r6. All profiles use an emulated 68060 and FPU. The V4 profile approximates CPU speed and does not emulate the 68080.

### PiStorm profiles in WinUAE

On 17 December 2026 I ran the RC1-stereo benchmark on track five with 16 cars, full detail at 320 × 200, stereo effects and music off. Each run covered 1,000 timed frames after five warm-up frames.

| WinUAE profile | Average fps | Median frame time | 95th percentile |
|---|---:|---:|---:|
| PiStorm 3 (Pi 3A+) | 19.8 | 42 ms | 114 ms |
| PiStorm 4B | 106.2 | 9 ms | 16 ms |

These are scripted runs on a JIT-enabled 68060 in WinUAE. The profiles approximate CPU speed only. CPU benchmark results varied considerably between the start and end of each run, so I still need measurements on physical PiStorm boards running Emu68.

## How fast was the original?

Before I could judge how well the Amiga port ran, I needed to know how the DOS game ran on the PCs people had at the time. The *Whiplash* demo’s `READ.ME` lists a **486 DX2/66** as the minimum and recommends a Pentium. I picked a **Pentium 100 MHz** for the second test because [a 1996 review in *Dziennik Bałtycki*](https://bibliotekacyfrowa.eu/Content/61462/PDF/57447-0001.pdf#page=9) recommended it for smooth play in SVGA.

I don’t own either PC, so I looked up CPU benchmarks and memory bandwidth measurements from the period. I ran the original game in DOSBox-X at settings approximating each machine, then compared the track five replay with the Amiga build in WinUAE. Those runs give me a rough idea of the pace of the original. The actual frame rates would depend on the hardware.

I counted visible frame changes during the same 16-car replay on track five (`INTRO6.GSS`). These are approximate averages from DOSBox-X with sound muted.

| DOSBox-X CPU profile | Software VGA, 320 × 200 | Emulated 3dfx, 640 × 400 |
|---|---:|---:|
| 486 DX2/66 | 6.5 fps | 15.2 fps |
| Pentium 100 MHz | 18.5 fps | 34.7 fps |

The VGA column is the closest match to the Amiga software renderer. I measured 51 seconds on the 486 profile and 48 seconds on the Pentium profile. In a separate VGA run on the Pentium profile, the game averaged about **24 fps** over two seconds at the race start.

## Current build

RC1-Guard12 is a development preview. This release supports the US Whiplash demo on track 5.

* The Amiga executable loads SDL12RTG.library at startup. The runtime is distributed separately.
* The profiler opens its own timer.device handle for frame and audio timings.
* The AHI driver signals when it is ready, synchronises playback with the mixer and waits for pending audio requests when closing. Configure AHI unit 0 for sound.
* Audio uses 22,050 Hz signed 8-bit stereo with 512 frames per buffer. Graphics use 8-bit indexed colour.

| Edition | Original data required | What you can drive |
| --- | --- | --- |
| Demo | US Whiplash playable demo | Single race on track 5 |

* Choose a field of 5, 8 or 16 cars.
* Switch between chase and onboard views.
* Run the software renderer at 320 × 200 with an 8-bit palette. Fast mode draws alternate scene lines and keeps the HUD at full resolution.
* Adjust the view distance, scenery and textures while driving.
* Play engine and impact sounds. Music conversion is optional.

The port uses a chase camera for the recorded intro and generates its own cloud positions. Handling, jumps, collisions and opponent behaviour still need comparison with DOS. The menu and replay controls are specific to this port.

**Test setup** — WinUAE, 68060 with FPU, 128 MB Fast RAM and 32 MB RTG. Those are the settings used for testing. Minimum memory requirements are still open. Use Picasso96 or CyberGraphX, and AHI for sound.

## Install the shared library

The [SDL12-RTG shared r5 release](https://github.com/DrUiD-of-HaCra/SDL12-RTG/releases/tag/1.2.14-shared-r5) provides **SDL12RTG.library 1.6**. The demo requires version 1.6 or a compatible later version. Players only need the library file. If you already have 1.6 installed, you can skip the copy.

Quit applications using SDL12RTG.library. In AmigaShell, enter the folder containing the downloaded file and run the following commands.

```text
Copy SDL12RTG.library LIBS:
Version LIBS:SDL12RTG.library FILE
```

The r5 file reports `SDL12RTG.library 1.6`. Restart the Amiga if the old version is still resident. If you downloaded the full LHA, the runtime is in `SDL12RTG-shared/Libs/`. The PC importer leaves your Amiga system files untouched.

If you already installed the previous Amiga demo, keep your data and replace `Track5Cars` and `Start` after installing the library. For a fresh install from a binary kit, open its folder on the PC and use `python build/demo/install.py` with the options under [Game data](#bring-your-own-game-data).

## Build on a PC

Use Python 3.10 or later and an Amiga cross compiler with the nix20 runtime. I tested GCC 16 on Windows. Put the toolchain's bin directory on PATH.

Download [SDL12-RTG_lib.lha](https://github.com/DrUiD-of-HaCra/SDL12-RTG/releases/download/1.2.14-shared-r5/SDL12-RTG_lib.lha) and extract it beside `build.py`. The expected paths are `SDL12RTG-shared/SDK/include/SDL/SDL.h` and `SDL12RTG-shared/SDK/lib/libSDL12RTG.a`. The GCC import archive resolves SDL calls through the shared library on the Amiga.

```powershell
python build.py
```

Use `--sdk` to point to a different extracted release directory or its SDK subdirectory.

```powershell
python build.py --sdk "D:\SDK\SDL12RTG-shared\SDK"
```

This produces the demo in `build/demo`. The four rendering units use longword alignment. Keep their compiler flags together when experimenting with optimisation.

## Bring your own game data

Run this command from the extracted kit or the repository root after compilation. Choose a new output directory outside the source tree. Installation checks the input files before conversion.

```powershell
python build/demo/install.py --source "D:\DOS\whipdemo.zip" --out "D:\Games\FatalDemo"
```

For the demo you can replace `--source "D:\DOS\whipdemo.zip"` with `--download` to fetch the [specific US demo](https://archive.org/details/WhiplashDemo) used by ROLLER. The importer checks its SHA-256 and preserves READ.ME. Use only data you are entitled to use and follow the terms of your copy. Other revisions or languages may fail the manifest check. Keep converted installations private.

For optional music, build `tools/Music.cpp` on the host with [libADLMIDI](https://github.com/Wohlstand/libADLMIDI) with HMP support and embedded banks. With the headers and library on the compiler search path, try `c++ -O2 tools/Music.cpp -lADLMIDI -o Music`. Install NumPy and add `--music "D:\Tools\Music.exe"` to the import command. This runs the supplied program locally.

The mixer interpolates 11,025 Hz effects and pans impacts towards the side of contact. The engine stays centred. Select a stereo mode on AHI unit 0.

When upgrading, replace `Track5Cars` and `Start` in the matching edition. Existing unsigned mono `.pcm` songs still work. For 22,050 Hz music, import with `--music` into a fresh directory and copy the resulting `.s8s` files to your game folder. The player prefers these interleaved signed 8-bit left/right files. They use 44,100 bytes per second and the player loads a complete song into RAM. The importer preserves both channels.

## Run on the Amiga

Copy the complete converted folder to a writable Amiga volume. Enter it in AmigaShell and run `Execute Start`. For a quick race on track 5, use the following commands instead.

```text
Stack 2097152
Track5Cars 5 fast
```

## Controls

| Key | Action |
| --- | --- |
| Enter / F10 | Start a race / open the race menu |
| Arrow keys | Steer, accelerate and brake |
| F3 / F4 | Cycle camera / toggle fullscreen |
| F7 / F8 | Change car / grid size |
| F9 / F11 | Change view distance / toggle doubled scanlines |
| G | Switch between SPRINT and FULL during a race |
| Z / Shift+Z | Toggle depth testing / toggle hybrid rendering in the normal build |
| Space / Left / Right in the intro | Pause or resume / previous frame / next frame |
| T / C / B / O | Toggle road textures, cars, car textures or scenery |
| F1 / F2 | Show timings / toggle CSV recording |
| I / M | Return to the intro / toggle imported music |
| Esc | Close the menu or quit |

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

I use AI to help with programming, testing and analysis. I set the direction of the project and make all the decisions myself, including which changes go into each release. I personally test every build in depth, review the source code and examine the profiler results.
