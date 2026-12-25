# SwitchRecomp regression checks

Every runtime change goes through these checks before it reaches users. They run in order. A level that fails stops
the release until it is fixed or explained. Report the results with the template at the end.

| Level | What | Who runs it | Time |
| --- | --- | --- | --- |
| 0 | The four runtimes and the start screen build, the release package is complete | developer | 5 min |
| 1 | Unit tests (audio, recording clock) | developer | 1 min |
| 2 | Homebrew GPU test programs, screenshots compared with a baseline | developer, Linux | 5 min |
| 3 | Games, scene by scene | user | 30 min |
| 4 | Intel on Windows | user with an Intel GPU | 15 min |

---

## Level 0: build

From the `SwitchRecomp` folder:

```sh
for t in "linux x11 gcc" "win64 win32 x86_64-w64-mingw32-gcc" "linux headless gcc" "win64 headless x86_64-w64-mingw32-gcc"; do
  set -- $t; python3 recompiler/switchrecomp.py --build-runtime --target $1 --backend $2 --cc $3 2>&1 | grep -E "error|Done"
done
powershell -File launcher/make_release.ps1 -Version 0.0.0-test   # Windows: OpenJamboree.exe and the zip
```

Pass when:
- all four print `Done:` and nothing prints `error`;
- the runtime inside the package is the one just built (`md5sum` the package's `recompiler/bin/` files against `recompiler/bin/`);
- the Windows zip contains no game files, `recompdata/`, `_work/` or `__pycache__` (only `deps/python`);
- every new source file starts with the MZ Labs header and `docs/CHANGELOG.txt` has a line for the change.

For the Windows playtest updater, use `tools/dev/playtest-build.ps1 -GameDir <isolated game folder>`.
Verify that a successful build replaces a closed game’s executable and saves the previous one in `.playtest`.
With that executable in use, verify that the current file stays in place and the new one is staged. Close it,
run the same command with `-ApplyPending`, and compare the DLL, settings, and save hashes with the originals.

The runtime prints the version `0.4.1` in the first line of every game log. A build that says anything else
(`0.4.1-something`) is not a release build.

## Level 1: unit tests

```sh
sh tests/run_audio.sh
```

This builds `tests/test_audio.c` and `tests/test_record_time.c` with AddressSanitizer and UndefinedBehaviorSanitizer
and runs them with SDL's dummy audio device. Pass when every line says `PASS` and the sanitizers report nothing.
`tests/VALIDATION.txt` has the expected output. Run it after any change to `runtime/audio.c`, `audio_*.h`,
`rec_*.c/h` or `rec_audio_time.h`. Otherwise it's optional.

## Level 2: homebrew GPU test programs

Small Switch homebrew programs, each drawing one thing the runtime has broken before, recompiled with SwitchRecomp
and run under Xvfb for 3 seconds. The last frame is saved and compared pixel by pixel with the same program under
the last good runtime.

**The test programs are not in the package.** They were lost and have to be rebuilt (devkitPro with deko3d,
then recompiled with SwitchRecomp). Each one goes in its own folder under `tests/regress/programs/<name>/`, like a
game folder (`<name>_code.so`, `<name>_data/`). The set used for 0.4.0:

| Folder | Covers |
| --- | --- |
| `deko_examples` | deko3d's example programs (triangles, textures, uniforms, depth) |
| `deko_basic` | the simplest clear + triangle |
| `cubeout` | rendering into cubemap faces and sampling the cubemap |
| `mipout`, `mip2out` | mip chains rendered level by level, sampling at a given LOD |
| `vol3out` | 3D textures rendered slice by slice |
| `aliasout` | a render target sampled through a texture at the same address |
| `swzout` | texture swizzles (component reorders, constant 0 and 1) |
| `srgbout` | sRGB render targets and textures |
| `lutout` | small lookup textures (LUTs) |
| `imgout` | image stores from fragment shaders |
| `csout` | compute shaders writing storage buffers and images |
| `cslatout` | compute results read back by the CPU (readback latency, held fences) |
| `ssboout` | global memory (storage buffers) read and written by shaders |
| `zeroout` | constant buffer reads past the bound size (must read 0) |
| `dmaout` | DMA engine copies |
| `chout` | several GPU channels at once |

Rebuilding a set like this is the first thing to do before more GPU changes. Add a program for every new bug class
(for example cubemap mips written by compute, or depth array layers).

### Running it

```sh
# once, with the last runtime known to be good: the baseline
tests/regress/regrun.sh path/to/good/runtime_linux_x11 base
# with the new runtime
tests/regress/regrun.sh recompiler/bin/runtime_linux_x11 new
python3 tests/regress/cmpreg.py new base
```

Needs `Xvfb` and Mesa (the software renderer is enough). `regrun.sh` prints the frame count and image hash of each
program. `cmpreg.py` prints `same`, `DIFFERENT n pixels` or `NO IMAGE` (crashed or never presented: read
`new.out` in that folder).

Known noise: `dmaout` always differs (it draws timing-dependent data), and `deko_examples` differs on some runs. Run
any other difference twice. If it persists, it's a regression: open both `.ppm` images and the program's log, and
find the change that caused it (section "When something breaks").

Repeat level 2 with `SWR_DRV_EXCL=1` set (the Intel driver-exclusive path) when a change touches `glq.c`, the
compile thread or fences.

## Level 3: games

The user runs these with the new runtime copied over each game's executable. Every scene starts from the game's
own menu, not a save state. For each game: does it reach the scene, does it look like the reference, FPS from
`performance.txt`, and the log.

| Game | GPU used for testing | Scene | Should look like / check |
| --- | --- | --- | --- |
| Super Mario Odyssey | AMD (Linux), Intel Iris Xe and Intel HD (Windows) | title, Cap Kingdom, first 3D minute | no black or blue screen, bloom correct, table artifacts gone, no freeze when 3D starts |
| Sonic Frontiers | AMD (Linux) | Sky Sanctuary start (Cyber Space) | bright green level with sun shadows (reference screenshots from the user), not black or washed out blue |
| Tomodachi Life | Intel HD Gen11 (Windows) | boot, loading screen, 3D island map | no freeze on the loading screen, map loads in a few seconds, Miis render |
| GBA (Nintendo Switch Online) | any | boot | the Game Boy Advance menu shows, not black, not 2 s per frame |
| Celeste, Brawlhalla | any | boot and first level | sound plays (audout) |
| A Xenoblade title | any | boot | no out-of-memory crash (automatic extra memory) |
| Any game | any | F5, F6, F7, F1 | F5 writes a trace, F6 records with sound on Windows, F7 saves a PNG, F1 opens the panel on its Controls tab without leaving fullscreen |
| OpenJamboree release | Windows | `launcher/make_release.ps1 -Version <v> -Stage <folder> -NoZip`, then `OpenJamboree.exe prepare --game=<base .nsp> --keys=<prod.keys> --data=<folder>ecompdata` | the copy check lists `0100965017338000 v0 Application`, unpacking reaches `progress 0.300`, the build ends with `progress 1.000 Ready` and `recompdata/game/OpenJamboree.exe` starts in background mode. A second run prints `progress 1.000 Already built`. A wrong game, a wrong key file and an update's code each stop with a plain reason. The package check refuses game files |
| Any game (OpenGL) | any | F1, Graphics tab, then Right and Left on Resolution scale | the log shows `settings: Resolution scale set to` and `gpu: internal resolution` for each step, the image stays correct, F7 still works with the panel open, Esc closes the panel without quitting, and the next launch keeps the value. Several quick presses produce one `gpu: internal resolution` line. With `SWR_TEST_VRAM_FREE_MB=3000` the panel refuses a scale that doesn't fit (`does not fit in the free video memory`). Texture filtering logs `anisotropic filtering forced`. With the FPS counter on and `SWR_TEST_FPS_DUMP=1`, `captures/fps_overlay.ppm` shows the FPS readout. With `SWR_TEST_UI_DUMP=1`, `captures/settings_window.ppm` shows the panel over the dimmed game. Esc and a click beside the panel close it without quitting |

Compare against the previous runtime when something looks different: same scene, both screenshots side by side.

### OpenJamboree fast-forward (Windows/OpenGL)

Use an isolated replay of the same save for each run and link the existing dump in place. Run
`tools/dev/run.ps1 -GameDir <replay>` in its default background mode with `SWR_SPEED` set to 1, 2 and 4 in turn.
Compare elapsed time between the same gameplay landmarks to measure the speed gain. In the `performance:`
log line, FPS counts images the game submits for display per real second. Window swaps/s counts updates sent
to the window. Startup and shader loading can affect these measurements.

In a separate run, post F8 (`0x77`) at least three times and check that it returns to 1x. Take F5 and F7
captures at a faster speed. Start F6 recording from fast-forward, press F8 during recording, then stop with F6
and confirm that the game is still at 1x. On Windows, press F9 to switch to one Joy-Con and back. Exercise
CPU board turns and an active minigame at the faster settings. The background runner mutes audio, so check
audible transitions separately.

## Level 4: Intel on Windows

Intel's Windows driver is where most freezes come from (driver exclusive mode, the shader helper process).

- Tomodachi Life and Super Mario Odyssey to their 3D scenes, 2 minutes each.
- After a freeze, wait 10 s and send the log and `threads.txt`. The **GPU progress** lines show the pass and the
  shaders the GPU didn't finish.
- Once with `loop_limit=2048` in the game's `.ini`. If that avoids a freeze, a shader is looping.
- Check that the log says `driver exclusive mode` and that the helper process is off unless the driver crashed
  before (`shader_process`).

---

## Background capture and replay cleanup

Run a replay without `-ShotList`. Confirm that it produces no automatic screenshots with the default
environment. With `SWR_TRACE_EVERY=150@2`, expect one trace containing draw data and no PPMs. To
test a burst, set `SWR_SHOT8_EVERY=2`, `SWR_SHOT8_FLAG=1` with a `burst.flag` file, and
`SWR_TEST_SHOT_LIMIT=3`. The two schedules share the three-image limit. An explicit F7 capture
still works after the budget is exhausted. Run a one-frame trace with `SWR_TRACE_IMAGES=1` when
checking that texture previews are available on request.

Review `tools/dev/finish-replay.ps1 -Replay <name>` before using `-Apply`. On a disposable replay,
check that captures and shader caches are cleared while logs, saves and checkpoints remain.

Prepare a replay with `-ShareBinaries` from an immutable build snapshot on the same NTFS volume.
Check that both binaries are hard links and the save files and optional hints are independent copies.
After cleaning up the replay binaries, verify that the snapshot can still seed another replay.

## Xbox board and balloon controls

Use Windows OpenGL with `pad_buttons=0`. In the balloon, highlight Mario Party and another unlocked destination.
Each destination should show the bottom dot and open when you press A. Return from a board to check
the highlighted confirm icon too. Connect an Xbox and Switch Pro Controller. On the balloon and
turn menu, move a stick on each controller to switch between them. Nintendo A is the right button.
Verify that the prompt changes with the input. Disconnect the active pad and confirm the other pad
works. With `pad_buttons=1`, the right dot should be filled and Xbox B should confirm.

In Minigame Bay, Free Play, open Thwomp the Difference, Hot Cross Blocks and Wario's Buzzer Beater (bug 42). With
the Xbox layout, Y, X, B and A are the top, left, right and bottom dots, and pressing one picks the answer above
that dot. In Lost and Pound the top button picks the top pad. In Two-Axis Taxi the top/bottom
buttons steer up/down (front seat) and the left/right ones left/right (back seat), as the controls list shows. The log lists each icon it turned (`prompts:`).

With the Xbox layout on the board turn menu, check the bottom dot on Dice Block, the left dot on Look Around, and the top dot
on Board. Test X and B before rolling. X opens Look Around, B returns from Look Around, and pressing B
from the turn menu leaves it open. Y opens Board. Return to the turn menu, highlight Dice Block, and press
A to bring up the dice. A should also confirm Items when that row is selected. In a background run, post
X/Space, C, V, and Z for the guest A, X, Y, and B inputs.

For the opening movie, leave it playing past the first forest flyover. Compare warm-cache present
rates over the same movie interval with `SWR_SLOW_FRAME_MS=50`. In a board replay, enter and exit
Look Around repeatedly, move the camera across multiple spaces, and check for a freeze or abnormal exit.

## Cold board-entry timing

Start each replay with the same save, controls and configuration, an empty shader cache, and shared
binaries from an immutable build snapshot. For a Rainbow Galleria resume with the local
`galleria-opening` checkpoint, choose the fourth slot in Mario Party's Offline Data menu.
The first slot loads Roll 'em Raceway. Confirm that `/Archive/bd~bd05.nx.bea` opens in
`Recomp.log` before comparing Galleria runs. For a new-party test, select the board by name.
With `SWR_SLOW_FRAME_MS=50`, compare `performance.txt` over the 20 seconds after the archive opens.
Record the longest frame gap, counts above 50 ms, and texture work in the slow frames. To check
whether a queued compressed 2D upload accounts for a gap, set `SWR_GL_UPLOAD_MS=20` and compare
its timestamp and duration in `Recomp.log` with the slow frame and watchdog lines. Keep the timing
logs and clean up generated caches and replay binaries after checking.

An empty runtime cache alone does not make a load cold. NVIDIA's own disk cache usually still
has the shaders from earlier runs. For a fully cold load, create an empty `nvcache` folder in the
replay and launch with `__GL_SHADER_DISK_CACHE=1`,
`__GL_SHADER_DISK_CACHE_PATH=<replay>\nvcache` and `__GL_SHADER_DISK_CACHE_SKIP_CLEANUP=1`. The shader
helper inherits these. `finish-replay.ps1` clears the folder. The `galleria-opening` checkpoint has
five full Offline Data slots. To start a new party, highlight slot one and press X (Overwrite),
then Start Over. Close the rules with B. On the board picker, press Right then Up to reach Roll 'em Raceway.
Answer No to the Joy-Con prompt, then Yes to playing without motion minigames.

For the reported Raceway blackout, start a new party on Roll 'em Raceway (`bd04`). Save a short,
bounded sequence of frames around the first visible board image and repeat on re-entry with the
same settings. Use `SWR_CMP_LOG=1` with the upload and slow-frame timings. If assets are still
black in a repeatable frame, compare its draw trace with a frame where they are visible. Compare
with the volcano board in both launch orders using separate caches to check for order effects.
On the tested RTX 4060 Ti, the cold new-party Raceway entry now peaks near 0.57 s with no slow uploads.
The log should show seven compiler threads on 20 or more hardware threads. A gap over 1.5 s, or uploads over
100 ms that end with a `(source)` compile, means skippable compiles are running in the game again.

To check shader preloading, copy only `shader_cache/shader_inputs_v1.bin` from a finished replay into a fresh
replay with empty caches. The log should report the saved inputs as translated, with none already compiled, and
later report the pack as precompiled. On the same route, the board entry's `cmp: done` lines should all say
`(binary)` and its first frames should have no black assets. With all caches warm, every record should be
reported as already compiled.

## First-hover character preview timing

In a fresh background launch, highlight Boo, move away and return. Repeat with a second previously
unseen character. Record time from the highlight or name change to the first visible 3D model
and the longest frame gap in that interval. Log shader jobs with `SWR_CMP_LOG=1` and use
`SWR_SLOW_FRAME_MS=50`. An empty runtime shader cache can leave the driver's own cache warm, so
isolate the NVIDIA cache as described under cold board entry. Hold `burst.flag` (with `SWR_SHOT8_FLAG=6`
and a raised `SWR_TEST_SHOT_LIMIT`) across the hover and revisit to sample about every 100 ms.
Keep the recording or frame sample short enough to cover the hover and the revisit.

## Party Plaza overview and balloon departure

Use a fresh save or a checkpoint from after the opening movie and before the plaza tutorial. At the title,
press L+R, select one player and confirm the character. Advance Toad's dialogue until the first overhead
view. Check that the paving forms continuous brick courses around the fountain, including the far side
by the balloon stairs. The lighting atlas should retain its normal mip selection. Its 2:1 corner-origin
copies should start at source rectangle edge `(0,0)` for a first sample at `(1,1)`. Continue through the
first departure and check the paving from the low and high cameras. Record any changes to the fountain
basin and jets separately. A capture at the overhead dialogue
and one during departure are enough to review this path.

## When something breaks

1. **Find the change.** Most fixes have a switch that turns them off (`grep -n 'getenv("SWR_' runtime/*.c`). Run
   the failing test or game with the switch for each suspect change. The one that makes it pass is the cause.
   Common ones: `SWR_NO_IMG_LEVEL`, `SWR_IMG_LEVEL_2D_ONLY`, `SWR_NO_CUBE_MIPGEN`, `SWR_NO_UBO_RING`, `SWR_NO_GLQ`,
   `SWR_NO_RT_MIPS`, `SWR_NO_RTVOL`, `SWR_NO_TEXVIEW`, `SWR_NO_GPU_WATCH`, `SWR_NO_GPU_PROF`, `SWR_CS_SYNC`,
   `SWR_SYNC_SHADERS`.
2. **Compare F5 traces** of the good and the bad run: the first draw whose `dNNNN.ppm` differs, its inputs, and the
   mip/layer statistics at the end of the trace (`DEVELOPER_GUIDE.md`, section 5).
3. **Fix the cause**, don't hide it behind a game check. Then rerun levels 0 to 2 and the game that broke.
4. A fix that can't be proven yet ships behind a switch that's off by default, with a line in the changelog saying
   how to turn it on.

## Report template

```
Runtime: 0.4.1, built <date>, from <what changed>
Level 0: builds OK / package OK (zip X MB)
Level 1: N PASS / failures: ...
Level 2: N same, M different: <test>: <pixels>, <cause or "known noise">
Level 3: <game>: <scene> OK / <problem> (log, screenshot)
Level 4: <game>: OK / freeze (GPU progress: pass ..., vs=... fs=...)
Not checked: <anything skipped and why>
```
