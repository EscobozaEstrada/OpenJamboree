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

For the Windows playtest updater, run `tools/dev/playtest-build.ps1` from a feature checkout with a branch install.
Verify that the build updates the closed branch install, saves its previous executable in `.playtest`, and leaves
the main install and other branches' executable hashes intact. Verify that explicit `-GameDir` updates to those
other installs are rejected, then use `tools/dev/run.ps1` to smoke-test the branch install in background mode.
With that executable in use, verify that the current file stays in place and the new one is staged. Close it,
run the same command with `-ApplyPending`, and compare the DLL, settings, and save hashes with the originals.

The runtime prints the version `0.4.1` in the first line of every game log. A build that says anything else
(`0.4.1-something`) is not a release build.

For changes to the experimental Windows Vulkan renderer, build `libnvn.a` and the runtime using
`docs/PLAN_NATIVE_GPU.md`. In a background run on the Switch 1 build, confirm that the log selects `Tegra X1` GOB
order, Q+E advances past the title, and the title logo and player-count text have smooth edges. Check for the animated
sky and balloons behind the title logo and the blurred scene behind the Offline Data menu. With
`NXRT_VK_SHOT_WINDOW=1`, check that a requested present produces both the source PNG and the matching `.window.png`.
Confirm the background runner reports that the test closed with exit code 0.

For a warm Vulkan Raceway resume, use a copied checkpoint and confirm the `bd04` archive opens. Check a first-turn
capture and the cumulative `no target` count in the replay log. The verified route keeps that count at zero.
`NXRT_VK_PASSDUMP` shows passes with empty slots and the bound targets for any draw that still skips.

Use `run.ps1 -ShotList` on a background Windows Vulkan replay to verify the F7 path. With
`NXRT_VK_SHOT_WINDOW=1`, the runner collects the full-resolution source PNG and the scaled companion stays in
`captures`. Recheck the same F7 schedule on OpenGL.

For shader prewarm changes, run `nxs_live.py --prewarm` on a captured dump folder into an empty local cache. Repeat
the command and check that it reuses every entry. In the test cache, remove one SPIR-V file and make another
entry's chain stale. Repeat and check that both entries are republished. For the visual check, run a copied
Raceway or Minigame Bay checkpoint with cold and prewarmed caches and compare skipped shaders and the first
fully rendered scene at the same gameplay milestone.

Use the same executable, settings, checkpoint and input schedule in both background runs, with separate working
saves and cache directories. Compare the replay's `no shader` counter near the first scene archive open, and
check for missing scenery in a capture from each run. Preserve the relevant logs and captures, then preview
`finish-replay.ps1 -GameDir` before applying cleanup to the isolated replay directories.

When checking the Windows runner, cover both a direct launch and a same-executable relaunch. A scheduled key and
F7 request should reach the window-owning descendant, and the runner should close the process chain at timeout.

For Vulkan texture-cache comparisons, give each replay the same prewarmed shader cache and a separate texture pack
directory selected with `NXRT_VK_ASTC_PACK_DIR`. Leave the cold directory empty and copy both `index2.bin` and
`pack2.bin` from a completed run into the warm directory. Confirm the startup log reports empty Vulkan pipeline
caches and the intended number of texture pack entries. Align the results to the board archive opening and compare
present gaps, slow frames, and ASTC pack activity. ASTC joins are already included in the texture upload time.

For a pipeline-cache comparison, keep the shader and texture seeds fixed and use a separate
`NXRT_VK_CACHE_DIR` for each replay. Test the empty directory, the saved `pipelines-*.bin` alone,
`pipelines.tsv` alone, and both files together. Use the same GPU and driver for the binary cache.
Verify the loaded byte count and the number of pipelines built ahead in the log before comparing the entry gaps.

For the optional ASTC RAM preload, use identical shader, texture and pipeline seeds and leave opcode timing off.
Compare runs with `NXRT_VK_ASTC_PACK_RAM_MB=0` and a limit that covers the copied pack. Check the logged preload
time, board entry gaps, texture pack reads and RAM hit count. Use a small limit or append a new entry to verify
that data outside the snapshot still reads from disk.

For load timing, enable `SWR_LOAD_TIMING=1` on the same warmed Raceway route in both builds. Check that the
archive opens, the first-turn board draws, and the test exits normally. Compare `pool changes` on the first
slow frame near archive open and the longest present gap over the following 20 seconds. The former covers
memory-pool updates and the latter measures the visible pause.

For guest timing, rerun the warmed route with `SWR_GUEST_TIMING=1`. After the course archive opens,
compare `guest timing:` to the renderer's slow-frame log at the same time. Keep CPU time separate
from NVN and syscall elapsed time. Repeat with guest timing disabled and confirm the diagnostic is quiet.

For a focused board-load trace, set `SWR_GUEST_FOCUS` to the board archive path as well. Check the log for
one first-read marker and matching main-thread wait records. On Windows, verify that `load-samples.tsv`
contains module offsets within the 0.8 to 2.3 second sampling window. Check that a separate run with
the focus setting unset emits neither the marker nor the sample file.

For matched Vulkan replay timings, run `tools/dev/measure-vk-replay.py --archive <RomFS path> <replays>`
with the bundled Python. Confirm that the named archive opened and each run covers the full measurement
window. Inspect a matching gameplay landmark before comparing timing results across builds. Repeat with
`--offset 10 --seconds 10` to measure later gameplay. Explicit `--offset 0` must match the default
report. Negative and nonfinite offsets and windows extending beyond the recorded presents must fail.

For cross-renderer timings, run `deps/python/python.exe -m unittest discover -s tools/dev -p 'test_measure_vk_replay.py'`.
Use `SWR_TRACE_PRESENTS=1` with the same build and checkpoint in both renderers. Check that each trace
has one renderer and covers the same archive-relative windows, then measure with `--host-presents`.
Use separate replay folders and keep first-run and repeat caches distinct in the report. Clear the
setting and check that a new replay creates no host trace.

With `--largest-gaps 3`, check that gap timestamps are on the game log clock, including for a
legacy Vulkan replay with a different trace clock. Use `--end-before <RomFS path>` to accept a
window inside a minigame and reject a window that reaches results or has no later results cue.

For a Windows Vulkan preview package check, build with `-VulkanPreview` and unpack the ZIP in an empty folder.
Compare its files with `release-files.txt` and check for game data, logs and caches before adding local fixtures.
Run the packaged SPIRV-Tools with the SDK and development directories removed from `PATH`. Prepare a route
from the unpacked launcher and check that an off-screen replay can translate shader misses using the package.
Also build the standard package with a Vulkan library present in the checkout and verify it has no Vulkan helpers
or native Vulkan renderer.

For automatic preview preparation, run `deps/python/python.exe -m unittest launcher.test_prepare`. In the
unpacked preview, set up an isolated game, choose Vulkan and start with empty graphics caches. Verify Play
creates the shader receipt before launching, the next Play skips setup, and clearing the published `vk`
shader directory triggers preparation again. Cancel a fresh preparation and retry to verify existing shaders
are reused without a receipt from the cancelled run. Check that OpenGL, including `--play --renderer=opengl`,
launches without invoking the Vulkan preparation.

For packaged scene coverage, use separate data folders with the same checkpoint, prepared texture option,
and empty pipeline caches. Compare Galleria from the board archive open through the first turn. For the
Lumber Tumble profile, check both the Minigame Bay opening and the minigame through Free Play results.
Compare shader misses between the same archive landmarks and inspect captures for the scene and gameplay state.

To investigate a Galleria hitch, keep the prepared shaders, textures and save fixed. Run with empty Vulkan
pipeline caches, then repeat with only a compatible local pipeline history. Use `NXRT_VK_OP_TIMING=1` and
`NXRT_VK_PHASES=1` to join the longest board-entry frame to its draw timings and verify a turn-one capture.
Check that the draw phase details appear only when enabled. Use diagnostics-off runs for release timing.

For ASTC pack preloads, test compact opaque and full BC3 entries both from disk and RAM. Use distinct
colour bytes across an odd number of compact blocks to check byte-for-byte output and append an entry
after preload to verify disk fallback. During matched replays, check the pack hit and transcode counts
and compare pack work, ASTC joins and present gaps. Seed both caches with the same prepared pack.

When comparing whole-pipeline creation changes with shader prefetch on, verify that the prefetch completed
before entry and the log confirms the intended runtime settings. Alternate launch order and record the
later gameplay window as well as the initial gap.

For shader file prefetch, keep the prepared cache identical and pipeline caches empty, then alternate runs
with and without `NXRT_VK_SHADER_PREFETCH=1` on Windows. Check the prefetch completion message, the first 20
seconds of presents after Galleria opens, and the turn-one capture. Replacing the translation chain before
first use must discard the older prefetched pair and allow the current loose files to load.

For shader object preparation, use `NXRT_VK_SHADER_PREPARE=1` with the same prepared shader and texture
inputs as the control. Confirm the worker makes and adopts objects while the pipeline cache starts
empty. Run the comparison in both launch orders and check the turn-one capture. Exercise duplicate
requests, queue limits, a failed background build, and a translation-chain replacement after the
worker has already made the old module. Check that the worker stops before shader teardown. Run a
separate validation replay with a local pipeline history to exercise both background paths together.
Check the shader summary with ordinary texture bindings and uniform-buffer texture bindings in
the same shader.

For deferred whole graphics pipelines, keep `NXRT_VK_DEFER=1` in both runs and toggle only
`NXRT_VK_DEFER_PIPELINES`. Use an empty application pipeline cache and no local history. Check that
the recorder reports key binds with zero failed binds or skipped draws during the gameplay replay.
Exercise pipeline failure, a mismatched layout, and a successful bind after each failure in a
native fixture. Compare turn-one captures and present gaps in both launch orders. A separate
Vulkan validation replay checks graphics draws and descriptor binding with both options enabled.
Check a second route from a fresh pipeline cache. Then set `NXRT_VK_DEFER=0` with
`NXRT_VK_DEFER_PIPELINES=1` and verify that startup logs the fallback to synchronous creation.

To compare the draw pipeline compiler, leave both recorder options on and toggle only
`NXRT_VK_DEFER_PIPELINE_WORKER`. Compare `--pipeline-work` and present-gap results in both launch
orders with the same seeds, empty application pipeline caches and no pipeline history. Verify a
worker result completed before the bind, a bind waiting for an active job, a bind taking a queued
job, full-queue fallback, a failed compile and queue wrap. Also run a worker-enabled validation
replay, a second board, and startup with worker requested but deferred pipeline creation disabled.

For experimental graphics pipeline libraries, compare `NXRT_VK_GPL=1` with the normal Vulkan path
using the same checkpoint, shader prefetch setting, and empty pipeline caches. Try both publication
orders when a linked pipeline and a whole pipeline compete for the same key. The winner's layout must
travel with its pipeline. A failed build must preserve an existing winner and allow a successful build
already in progress to replace the failure marker. Check the explicit pipeline teardown in a native
fixture. Repeat with a compatible pipeline history and the Khronos validation layer to check
background preparation and descriptor binding through normal gameplay.

For a packaged preview update check, serve two consecutive preview revisions using the loopback update
fixture described in the developer guide. The older preview must pick the newer preview ZIP even if the
standard ZIP appears first. Check that a stable-only offer, an older preview and a mismatched checksum
leave the install intact. Repeat with a built game and hashes of the settings, game module and saves.
Run setup after the update and after Undo, check the runtime and release in the build marker, and repeat
setup once more to confirm that the rebuilt install is current.

For renderer recovery, select Vulkan in the preview's Graphics settings and run a background test with
`NXRT_VK_DEVICE=99999`. The launch should exit with a message pointing to the renderer setting. Change to
OpenGL in the launcher and repeat with the same device override, then clear it and switch back to Vulkan.
Check both renderer logs, exit codes and that the copied saves and other settings are preserved.

For archive-based Vulkan preparation, use an isolated development install and pass `--prewarm-vulkan` to
`launcher/prepare.py` with a supported archive name. Verify that it works when the executable is current,
reuses published shaders on a second run, and repairs a deliberately truncated SPIR-V entry. A missing
archive should fail the shader step while keeping the prepared game usable. Replay from the resulting
shader cache and check the same first-turn image. Record the texture and pipeline cache conditions.

For archive-based texture preparation, pass `--prewarm-vulkan-textures bd~bd05.nx.bea` to setup
on a closed, isolated Windows install. Check that a second run reuses all levels and preserves both pack
files byte for byte. Compare the prepared pack with a prior gameplay-built pack by full key, decoded
size and stored bytes. Check that out-of-range BNTX pointers and truncated helper inputs fail cleanly.
Replay Galleria with the same shader seed and input route, hold pipelines cold, confirm pack hits at
entry, and inspect the turn-one dice prompt.

For a Vulkan visual discrepancy, take a source frame and enable `NXRT_VK_PASSDUMP` for the
preceding present. Verify that the log distinguishes skipped draws from draws with null sampled
views. Keep the capture and trace together and check whether the symptom persists with the
prior run's locally prepared shaders.

For indexed Vulkan textures, use the Galleria turn-one route with a warmed local shader cache
and a frame 5569 pass dump. Check that formerly unwritten uniform-buffer arrays are written and
look at how many entries resolve to image views. Verify the board reaches turn one and compare
Boo, the Toad by the fountain and the planter with the existing OpenGL capture.

For a pixel trace, use `NXRT_VK_PIXELTRACE=5569,1152,648,658,151` with the Galleria checkpoint.
Check the recorded target, shader and draw against the same frame's pass dump. Compare the traced
screenshot with an ordinary capture at the same turn-one prompt.

For the sample probe, compile a fragment shader with a combined sampler and validate its probe
with SPIRV-Tools. Check that an existing output stays intact and that multiple sample sites
require explicit selection. For Galleria, probe the Toad's base-colour sample in an isolated
replay. Compare the pixel trace and turn-one frame with the ordinary shader.

For the intermediate RGB probe, use three float32 result IDs from the fragment shader.
Check that they appear in the requested channel order with the original alpha. Reject an
integer or boolean ID and a branch-local value unavailable at a return. Repeat the same
input to check deterministic output and verify that an existing probe stays intact.

For the OpenGL shader matcher, compare the same archived graphics shader against captured
OpenGL inputs. Verify the reported vertex and fragment keys against the same draw in a
frame trace. Check that a changed instruction and a different stage fail to match and that
truncated shader input records produce an error.

For Vulkan cube lighting, use the ordinary shaders on the Galleria turn-one route. Check
that the two six-layer inputs are bound for cube sampling and that the fountain Toad, Boo
and the planter are shaded. Repeat with Vulkan validation and check for view-type errors.
Also smoke-test Raceway first turn for regressions in existing texture views.

For integer colour writes, validate the signed and unsigned output variants with SPIRV-Tools,
including both whole-colour and component stores. Run Vulkan validation through Galleria
entry and check that the output type matches the integer attachment. Inspect the pipeline
history for the recorded fragment variant. Compare normal turn-one captures and record
shader-interface reports that remain.

For integer texture reads, check signed and unsigned fetch variants with SPIRV-Tools.
Cover multiple fetches and reject bindings that also use filtered sampling. Run the Galleria
turn-one route with the original shader cache and Vulkan validation. Verify that it selects the
integer variants for the bound textures and compare the fountain scene to the previous build.
Check that setup accepts the updated pipeline history and that prewarm reconstructs the variants.

For vertex-to-fragment linking, validate a vertex shader with an added whole float-vector
output and check that all original outputs are still present. Cover multiple missing locations
and an aggregate that must be left alone. In the Galleria replay, compare validation with
the previous build and verify the turn-one visuals. Test both a recorded history and live
pipeline creation.

For wider NVIDIA coverage, check Galleria turn one, Raceway turn five, and Minigame Bay
through Lumber Tumble results. Verify the intended scene in the capture. Run the
validation log checker with the matching ordered RomFS landmarks, then record errors
separately from warnings. A missing landmark, validation-disabled log or unfinished
run cannot count as a pass. Check the same routes with validation off in normal play.

For checkpoint staging, use both newer Jamboree and legacy Recomp snapshots. Verify that
the staged save hashes match their checkpoint, a relative dump setting is resolved from
the snapshot, and a corrupt checkpoint fails before staging. Use an explicit checkpoint
library from a linked checkout and verify the working files stay in the checkout.

For checkpoint capture, save a completed isolated replay using `capture-checkpoint.ps1` and
stage it again with `prepare-replay.ps1`. Verify both restored save files match the originals.
Attempt a capture while the replay is running, after an unclean exit, and with an existing
checkpoint name. Each attempt must fail without publishing a checkpoint or changing an existing one.

For live replay control, run OpenGL or Vulkan in a background replay. Send a known key or chord
to an observed prompt, capture a complete source PNG, then run `-Close -Wait`. Confirm the
log records a clean shutdown and the next replay can start immediately. Closing during Vulkan startup
can leave a renderer message after the exit line. Confirm that shutdown still passes when the
current replay log contains the exit line and all replay processes have stopped. Try an inactive replay
directory and the installed runtime path to verify that neither can receive the command.

For setup-installed pipeline preparation, use a completed replay's `pipelines-v1-*.tsv` and
`--prewarm-vulkan-pipelines` on an isolated install. Start Vulkan with a matching profile and an empty
driver cache. Confirm the setup list is read, cached shaders are used and the scene reaches the same
landmark. Check that a different profile is ignored and that malformed input leaves any existing seed
and local history intact.

For offline pipeline preparation, repeat `--prewarm-vulkan-pipelines` with overlapping histories
and add `--compile-vulkan-pipelines`. Verify the first occurrence sets priority, the compiler
finishes without a game window or guest code, and its separate log counts skipped shaders.
Compare a fresh Vulkan replay with no seed, a seed list only, and the same list with its compiled
cache. Keep prepared shaders, checkpoints, timing windows and input landmarks the same. Check the
cache bytes loaded in the compiled case and verify each capture shows the intended scene. Repeat
with a different GPU profile or no prepared shaders to check that setup reports failure.

For the Lumber Tumble setup profile, start with an isolated development install and empty
graphics caches. Run the standard setup script with the profile, then repeat with a duplicate
archive flag and verify reuse. If testing textures as well, let setup build the pack. Resume
Minigame Bay and verify gameplay and results without copying a previous replay cache.
Repeat the fresh-cache check with the Raceway profile and the turn-five checkpoint.
Inspect the board, CPU movement, and item balloons on that replay.

To expand a scene's archive preparation, run `tools/nxshader/nxs_archive_coverage.py` on the replay log.
For a black backdrop that persists after archive preparation, add `--draw-skips` and
use the same scene and endpoint landmarks. Check its bracketing counters and match
the camera phase and matchup in both renderers before attributing the difference to
the renderer. Pass `--lead-in 1` to start the window one second before the picker
music cue. In Raceway, the draw that produces the backdrop runs just before the music
starts. Rebuild the Raceway shader
profile with an empty cache and no prior replay files, then verify the first picker
shows the course behind the characters and still launches a minigame.
Check that an archive filename and its full path select the same starting landmark and that a
non-archive starting path excludes earlier misses. Compare before and after using the same starting
path and `--until-romfs` landmark. Verify that an earlier occurrence of the end path cannot close the
window and that an absent endpoint is rejected.
Check that the recommended archives cover the reported missing keys, then compare the same gameplay landmark.
Keep the shader seed fixed when testing cold textures and pipelines, warmed textures alone, and both warmed
together. Record the source of each cache seed and the measurements with diagnostics off.

## Level 1: unit tests

Run `deps/python/python.exe tools/nxshader/test_nxs_archive.py` to check standalone
shader discovery in synthetic SCNE archives. It covers compressed and uncompressed
BNSH, malformed sizes, existing tagged shaders, and the separate texture-reader path.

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

## Vulkan board visual sweep

Start with the same checksum-verified checkpoint and runtime in two isolated replay directories.
Use `tools/dev/prepare-replay.ps1 -ShareBinaries -Renderer opengl` and repeat with
`-Renderer vulkan`, then pass each staged directory to `tools/dev/run.ps1 -GameDir`.
Check that renderer selection changes only the staged INI and that it works with older
snapshots whose INIs have no renderer setting. Omitting the parameter uses the source setting.
Match resolution, display and game settings. Keep diagnostic and experimental Vulkan switches
off for this baseline. The preparation script gives each replay its own working save. Explicit
Vulkan selection puts the replay directly under `_work` to find the checkout's live shader translator.
Confirm the translator started before interpreting blank or missing graphics in a cold replay.

Confirm the intended board archive, intro, HUD and a playable turn. Capture the same gameplay
landmark, even if the rendering and animation take different amounts of time. Compare board
surfaces, characters, water, shadows, crowd, UI and the board's main effect when visible. Mark
anything outside the capture's scope as pending. Record exits, any skipped draws or validation
errors, and the playability impact of each visible difference. Add evidence to the board matrix
in the port notes. A separate run with Vulkan validation can exercise the same route.

For first-turn shader defects, compare an empty cache with a fresh cache from normal setup.
Use `--prewarm-vulkan-profile wiggler` or `--prewarm-vulkan-profile goomba-lagoon` for those
two routes. Leave pipeline history and texture preparation out of the comparison. Verify
Wiggler's early dirt paths and grass and Goomba's early water and board surfaces while the
CPU moves. Later recovery alone does not establish that the first turn rendered correctly.

For packaged hardware checks, record the GPU, driver, package revision and cache state. Verify
first boot and a gameplay landmark before investigating how long either one takes.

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

## Full-party results and rewards persistence

Start a new 10-turn party in an isolated replay. Finish a turn and its minigame,
then close at the next turn and use the normal Offline Data Play prompt to verify
the turn and standings were restored. Complete the same party through the last
minigame and the awards. In the Star Graph, close the Bonus Stars overlay with B
if it is open. Scroll down to Party Results and choose Finish. Check the Party
Points, achievement and unlock screens before advancing.

After restarting from the same isolated save, back out of the Balloon menu and
choose Leave to return to Party Plaza. Data House has Achievements and Rewards.
Check that a newly awarded achievement appears and that the rewards track advanced.
Record rank-ups separately from individual rewards.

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
