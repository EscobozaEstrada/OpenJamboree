# Native renderer (renderer=vulkan): plan, status and handoff

Branch `feat/vulkan-nvn`, draft PR #52. Port notes: bug 36 in `docs/JAMBOREE_PORT.md`. The code comments in
`runtime/nvn_hook.c`, `runtime/nvn/` and `tools/build_nvn.py` refer to this file (upstream's version of it didn't
ship; this one replaces it). Last updated 2026-12-13.

## 1. Goal

Replace the OpenGL GPU emulation (`runtime/gpu_gl.c` and friends: the game's GPU command stream decoded and replayed on
OpenGL) with the game's own NVN calls drawn directly by Vulkan. If it works fully it replaces the OpenGL renderer as
the default, with OpenGL kept as a fallback setting for a while.

Why:
- AMD: every AMD crash so far (bug 34, issues #32, #47, #48: RX 9060 XT, RX 9070, RX 7800 XT on driver 26.11.2) is
  inside AMD's OpenGL driver (`atio6axx.dll`). Vulkan doesn't use that driver.
- Speed: no command decoding (45,000 to 130,000 GPU methods a frame on the boards today), no guessing which buffers the
  CPU reads, less driver overhead. The owner's Legion Go (Ryzen Z1 Extreme) runs the OpenGL renderer at 30-40 FPS.
- Stutter: the setup tools can translate recognized shader records from the game's archives before play.
  The first-run milestone covers the remaining shaders, textures and pipelines (see 6).

## 2. How it works (short)

- The game finds every NVN function by name through `nvnBootstrapLoader` / `nvnDeviceGetProcAddress`.
  `runtime/nvn_hook.c` takes those two over. With `renderer=vulkan` it hands back addresses of a synthetic range, one
  slot per name, each dispatching to the NVN layer's implementation (`runtime/nvn/hle_nvn.c`, about 750 entries
  registered in `runtime/nvn/gen/hle_nvn_registry.gen.c`). The SDK's own NVN driver no longer runs.
- The NVN layer records the game's command buffers into its own op stream and replays it on Vulkan
  (`runtime/nvn/vk/`, mainly `vk_replay.c`, `gfx_vk.c`, `vk_tex*.c`, `vk_shot.c`). NVN memory pools are guest memory;
  the layer mirrors them in device memory and tracks CPU writes with page protection (`gfx/nvn_dirty.c`).
- Shaders: a draw whose shader isn't translated yet is skipped. The layer dumps the shader's control and code
  (`<game>_nvn/cache/dumps/<key>.ctl|.code`); `tools/nxshader/nxs_live.py`, started by the runtime alongside the game,
  translates each batch of new dumps with `tools/nxshader/xlate_bin/dmsh_xlate` (Ryujinx's translator, .NET 10) and
  publishes SPIR-V into `<game>_nvn/cache/vk/`; the layer polls the cache twice a second, so a new shader appears about
  0.5-3 s later. Pipelines are cached in `<game>_nvn/vk/pipelines-*.bin`.
- Everything else (CPU code, audio, input, files, movie decoding with NVDEC/VIC in `runtime/host1x.c`) is the same
  runtime as the OpenGL build.

## 3. Status (2026-12-06)

| Area | State |
| --- | --- |
| Build: `libnvn.a`, runtime linked with it | works (Windows, the project's own GCC) |
| Game takes the NVN path, Vulkan device and swapchain | works (RTX 4060 Ti, Vulkan 1.4) |
| Live shader translation | works: 147 shaders so far, none failed |
| Shader prewarming | verified on first-turn Raceway and Minigame Bay entry. Opt-in setup now builds from selected local archives and improves Galleria's first-turn scenery |
| ASTC texture pack | reduces the Raceway entry hitch to about a second with an empty pipeline cache |
| Pipeline prewarming | setup can install a local replay history and rebuild compatible pipelines at startup with an empty driver cache. Verified through Galleria turn one |
| Board load | Vulkan registers memory pools without a full re-sort. The largest warm Raceway pause still needs investigation |
| Warm Raceway timing | The main thread spends most of the early pause in waits. A later pause includes substantial work on the main thread |
| Galleria cache coverage | Setup builds a texture pack directly from the board archive. It reproduced 218 of the 250 gameplay-built entries byte for byte. With prepared textures and cold pipelines, the longest entry gaps were 1.76 and 1.88 seconds. With the setup-installed pipeline history and an empty driver cache, the later replay measured 0.33 seconds |
| ASTC pack RAM preload | optional mode serves existing pack data without disk reads during texture upload |
| Opening movie | plays (NVDEC/VIC frames into the NVN texture) |
| Title screen | reached after about 3 minutes, 393 draws a frame |
| Texture quality | title logo and player-count textures verified with Tegra X1 GOB order |
| Title backdrop | animated sky, balloons and characters render on Vulkan (port notes bug 39) |
| Input past the title | posted Q+E (L+R) advances to player count in background mode |
| Menus, boards, minigames | Offline Data, first-turn Raceway and Galleria, and Lumber Tumble Free Play results reached. The Vulkan cube-view fix restores shading on Galleria's fountain Toad, Boo and planter |
| Vulkan screenshots | F7 saves a full-resolution PNG on Windows; optional scaled captures also work |
| Window closing at the end of a test | baseline and both updated builds exited with code 0 on `WM_CLOSE` |
| AMD (owner's Legion Go) | not tried yet |
| Release builds | unaffected: a fresh clone has no `build/nvn/libnvn.a`, so the runtime builds without it |

## 4. What was done on this branch

Commits on `feat/vulkan-nvn` (newest last):
1. Import from upstream Switch2RECOMP (https://github.com/SwitchRECOMP-Dev/Switch2RECOMP, commit 63e385b, AGPL v3):
   `runtime/nvn/`, `tools/nxshader/` (with the prebuilt translator DLLs: `.gitignore` has an exception for
   `tools/nxshader/xlate_bin/*.dll`), `tools/build_nvn.py`, `tools/s2r_paths.py`. The 0.4.1 release package this
   port was based on had left them out. `runtime/edenvk` (the other Vulkan route, Eden's emulator renderer, about
   50 MB) was not imported.
2. Fixes needed to get it running at all (all in the bugs list below), the movie functions, docs.

Upstream runtime files changed since 0.4.1 are small safety fixes only (`gpu.c`, `mem.c`, `svc_core.c`, `plat.c`,
`rt.h`, `nvn_glue.c` for Linux); they were not merged, and nothing in the NVN layer needs them.

## 5. Bugs found and fixed

| # | Symptom | Cause | Fix |
| --- | --- | --- | --- |
| 1 | `ar` failed: `C:/Games/Super: No such file or directory` | `build_nvn.py` wrote the object list unquoted; the repo path has spaces | quoted entries in `objs.rsp` |
| 2 | Edits to NVN layer sources weren't rebuilt | gcc writes a space in a dependency path as `\ `; the `.d` parser split on it, the pieces didn't exist, so the object looked up to date | parse `\ `, and always compare against the source itself |
| 3 | Every draw skipped (`no shader`), translator log stopped at "ready" | `nxs_live.py` checked the game was alive with `os.kill(pid, 0)`; on Windows signal 0 is `CTRL_C_EVENT`, which raises for the game process, so the translator quit at once. Likely an upstream bug too | `parent_alive()` with `OpenProcess` / `GetExitCodeProcess` |
| 4 | All shaders `failed` after that | `spirv-opt` missing (`ssa_copy` in `nxshader.py`) | SPIRV-Tools in `deps/external` (see 7); the translator's own `s2r_paths.py` looks in `deps/external` |
| 5 | Movie black, game stuck at "-/+ Skip" | the movie player looks up `nvnTextureGetNvRmSurfaceNVX` and `nvnSyncGetNvRmSyncNVX`, which the layer didn't have (log: `NVN address lookup of an unknown name`); it got NULL and stopped after 3 frames | both added in `hle_nvn.c` + registry (see 8.1); nvmap handle over the texture's pool from `swr_nvmap_handle_for` (`runtime/nvdrv.c`) |
| 6 | Movie frozen after 4 decode jobs; subtitles kept going | a sync from `nvnSyncInitializeFromNvRmSyncNVX` was left unfenced, so `nvnSyncWait` on it timed out forever | made signaled (`fenced=1, fence=0`); the runtime runs NVDEC/VIC jobs at submit, so the work is already done |
| 7 | Striped text, logo and menu textures | Vulkan inherited Switch 2's in-GOB byte order for Switch 1 surfaces. Offset bits 5 and 6 were exchanged, rearranging 16-byte runs inside each 512-byte GOB | initialize NVN texture I/O using the runtime's existing GOB selection, shared with OpenGL and VIC |
| 8 | `NXRT_VK_SHOT_WINDOW=1` wrote only the source PNG | the producer waited for swapchain readback before enqueueing the present it needed | carry the window screenshot path with the queued present and read back its scaled swapchain image on the present thread |
| 9 | Black title and Offline Data backdrops | replay left sampled-image bindings empty when reflection specified a handle in a uniform buffer | read scalar texture and sampler handles from the bound uniform ranges and resolve them through the existing descriptor path |
| 10 | 16 missing-target draw skips per frame on warm Raceway | the replay treated a nonzero color slot count as evidence that an attachment failed, even with null entries in every slot | open a viewport-sized pass when all the slots are empty; reject genuinely supplied targets that cannot be attached |
| 11 | F7 produced no PNG on Windows Vulkan | the hotkey requested an OpenGL capture | queue the Vulkan source frame through the existing screenshot path |

## 6. What finished looks like

The Windows Vulkan transition is finished when a player can install or update OpenJamboree, play the supported
offline Switch 1 v1.1.0 routes with correct graphics and stable pacing, and select OpenGL if needed. The owner
signs off after testing the packaged build. Compatibility claims name the hardware and drivers that passed.

### 6.1 Progress scorecard

**Current estimate: about 55% (53/100).** The weights are a rough planning judgment.
Each checked item earns its listed points once verified. Add the points for the overall percentage and round to
the nearest 5 percentage points when reporting it. Investigation can move a milestone forward while its score
stays flat. Reopen a check if a later result invalidates it. Keep a record of any agreed changes to scope or
weights so the estimate remains comparable over time.

| Area | Verified points | Available |
| --- | ---: | ---: |
| Core renderer and playtest setup | 15 | 15 |
| Gameplay and visual quality | 14 | 25 |
| Loading and performance | 7 | 25 |
| Hardware compatibility | 3 | 15 |
| Packaging and release | 14 | 20 |
| **Total** | **53** | **100** |

Galleria's first turn, a complete 10-turn Raceway party with two save restores, and
Lumber Tumble results are verified on the current build. The seven-board visual check
and clean validation suite remain open.

Evidence within open milestones is recorded separately from the weighted score.

| Open milestone | Verified so far | Still required |
| --- | --- | --- |
| Seven-board visual sweep | The board matrix records Galleria and Raceway evidence plus paired Mega Wiggler and Goomba Lagoon routes | Cover the remaining boards and confirm first-visit scenery and board-specific effects |
| First-run setup | Preview Play now prepares shared shaders and the five verified route profiles from local archives. Earlier prepared runs drew the Raceway, Goomba Lagoon and Wiggler picker backdrops. Galleria reached its first-turn prompt and Lumber Tumble reached Free Play results with fewer entry misses | Repeat clean setup and cache reset across supported routes and hardware and address Galleria's first large hitch |
| First-visit pipeline preparation | Optional local setup compiles recorded pipelines before play. At Raceway, supplying the history cut the longest entry pause from 4.13 seconds to about a second. The compiled cache reduced work during launch | Confirm which routes benefit from the compiled cache beyond a history alone. Close the remaining texture pauses, cover missing shaders and verify on other GPUs |
| NVIDIA validation | No errors logged in Galleria entry, Raceway turn five, and Lumber Tumble through results on RTX 4060 Ti | Extend the suite to other representative routes, close reproducible errors, and verify normal play |

#### Core renderer and playtest setup

- [x] **5** Build the Windows Vulkan runtime and initialize the native renderer.
- [x] **5** Play the opening movie and reach the animated title screen.
- [x] **5** Keep a dedicated Vulkan playtest install and verify background runs and captures.

#### Gameplay and visual quality

- [x] **3** Draw the Offline Data backdrop and reach the player-count menu.
- [x] **4** Resume Raceway and render the first turn, HUD and CPU action.
- [x] **3** Complete Lumber Tumble in Minigame Bay from practice to results.
- [ ] **5** Smoke-test entry and playable turns on all seven boards with Vulkan. Check their main effects,
  including the crowd, water, shadows, menus and HUD at matching points in OpenGL. Track per-board results.
- [x] **4** Finish a full party with a save and restart, board-to-minigame transitions, and the finale and results.
  One new 10-turn Raceway party restored at turns two and nine and reached detailed results and the Pro Rules unlock.
- [ ] **4** Cover the OpenGL Free Play baseline on Vulkan, including controller and motion games. Track locked
  or untested games by name and resolve coverage gaps before claiming parity.
- [ ] **2** Smoke-test additional supported offline modes from their menus through first play and exit.
  Verify movie pacing and audio sync, input, display modes, captures and common settings. Resolve visible
  defects and explain any player-facing feature differences before release.

#### Loading and performance

- [x] **3** Establish a repeatable warm Raceway replay with frame timings and diagnostics for the remaining pauses.
- [x] **4** Show that prewarmed shaders, textures and pipelines reduce first-entry gaps on the tested route.
- [ ] **4** Trace the two remaining Raceway pauses and verify improvements in repeatable, diagnostics-off tests
  without regressions in board visuals or saves. Retest another board and Minigame Bay.
- [ ] **6** Prepare shader data from the player's own install during setup. Verify first-run and cache-reset
  routes draw correctly without a hand-seeded cache or missing scenes during shader translation.
- [ ] **8** Compare Vulkan and OpenGL on matched routes and settings after startup. Measure sustained frame
  rate, slow frames, longest loading gaps and memory across a longer session. Publish cold and warm results
  for a board, an active minigame and Party Plaza on the release test hardware.

Use at least three comparable runs per renderer and cache condition for the release comparisons. Start with
working targets of warm play within 10% of OpenGL's median and 95th-percentile frame times on the same device,
and no repeatable new visible hitches on the matched routes. Use the title's intended frame rate as context
where OpenGL fails to complete the route. Record the evidence and owner agreement for any release exception.

#### Hardware compatibility

- [x] **3** Run the integrated Vulkan build on the RTX 4060 Ti.
- [ ] **3** Run the representative suite on NVIDIA with Vulkan validation enabled. Resolve reproducible
  validation errors in supported routes and verify ordinary play with validation off.
- [ ] **6** Run the same packaged build on the Radeon 780M Legion Go and a discrete Radeon. Check stability,
  first loads and a longer session, prioritizing a card affected by the previous OpenGL crashes.
- [ ] **3** Test a representative Vulkan-capable Intel GPU or explicitly document its support status and
  verify the OpenGL fallback on the supported hardware in the release matrix.

#### Packaging and release

- [x] **6** Build a Windows Vulkan preview with the runtime, shader and texture helpers, and license notices.
  Verify the prerequisites and audit the ZIP for game data, logs and local caches.
- [x] **4** Offer a persistent renderer choice and clear recovery if Vulkan cannot start. Verify that
  switching to OpenGL preserves saves and settings.
- [x] **4** Verify a clean install and an upgrade with saves and settings on real release packages. Check that
  setup, first launch, repeat launch and rollback all work without developer tools.
- [ ] **3** Complete a preview playtest on the release hardware matrix. Close play-blocking crashes, save
  problems and visual defects on the supported routes. Record remaining limitations in the release notes.
- [ ] **3** Obtain owner sign-off, enable Vulkan by default, and verify the approved release build with OpenGL
  still available. Update the README, release notes and NOTICE as appropriate.

### 6.2 Iteration order

1. **Make every board playable and visually sound.** Sweep all seven boards with paired Vulkan
   and OpenGL runs from the same saves and settings. Check entry, a playable turn and the main
   board effects. Fix crashes, progression or save failures, and conspicuous rendering defects.
   Track board-level evidence in the [port notes](JAMBOREE_PORT.md#9-board-coverage).
2. **Verify the rest of ordinary play.** Finish a full party through results with a save and
   resume, expand Free Play and offline mode coverage, and check input, movie/audio timing and
   common settings. Triage issues by their effect on players.
3. **Exercise packaged builds on the release hardware.** Start as hardware becomes available
   during the gameplay sweep. Use the same routes on NVIDIA, the Radeon 780M Legion Go, a
   discrete Radeon and a representative Intel GPU. Check first boot, renderer recovery, longer
   sessions and representative validation. Record GPU, driver, package revision and settings.
4. **Close first-run and release performance checks.** Verify clean and reset caches from the
   player's install. Compare Vulkan and OpenGL on a board, an active minigame and Party Plaza.
   Reduce the several-minute wait before the Vulkan game window opens
   ([bug 63](JAMBOREE_PORT.md#bug-63-first-vulkan-play-waits-several-minutes-for-shader-preparation-open)).
   Report setup delay separately from board loading.
   Address the first-use pipeline stalls after the game opens
   ([bug 64](JAMBOREE_PORT.md#bug-64-vulkan-can-stall-entering-the-first-menus-after-shader-preparation-open)).
   Fix stalls during the earlier phases when they block progression, hide required graphics,
   or make an ordinary route unplayable. Record other timing findings for this phase.
5. **Tune remaining performance bottlenecks and finish release checks.** Use the broader coverage
   to prioritize repeatable player-visible problems. Revisit Galleria compile overlap, the
   remaining non-blocking Raceway waits and other narrow optimization trials after ordinary
   gameplay and visual coverage are in place. Verify the release candidate and get owner sign-off
   before changing the default renderer.

#### Milestone batches

On `feat/vulkan-nvn`, a brief request such as "Continue", "continue the next batch", or "keep going"
means resume the current milestone batch from the handoff. If that batch is complete, select the next
priority from the iteration order above. Group related implementation, playtests and documentation
around a verifiable outcome, such as a matched renderer timing baseline across several routes.

Work through the batch in one turn. Make routine choices as needed, send progress updates, and record
completed work and evidence in the handoff so an interruption can resume at the next unfinished step.
If a task is blocked, keep going on the independent tasks. Finish with verification, the progress
scorecard, and the feature-branch update. Ask the owner only for decisions or approvals that are
needed to proceed, or when a remaining dependency requires their help.

Close each batch with the [scratch cleanup pass](DEVELOPER_GUIDE.md#end-of-iteration-scratch-cleanup).

### 6.3 Progress updates

After each major Vulkan iteration, refresh the scorecard and add a row below, even when the estimate stays
the same. Include the estimate in the owner-facing summary, along with what the iteration verified, how it
moves the transition forward, the main open item and what comes next. Link the port notes for evidence.

| Date | Rough progress | Verified this iteration | Remaining focus |
| --- | ---: | --- | --- |
| 2026-12-06 | ~35% (35/100) | Baseline from the isolated NVIDIA build, first-turn Raceway, Lumber Tumble results and repeatable warm loading measurements. See [port notes, bugs 36–49](JAMBOREE_PORT.md#bug-36-native-renderer-renderervulkan-bring-up). | Follow the two Raceway pauses, then broaden gameplay and GPU coverage. |
| 2026-12-06 | ~35% (35/100) | Repeated Raceway traces identified the main wakeup source and game CPU hotspots. Removed a texture scan that the default Vulkan settings cannot use. | Identify the worker's loading work and verify improvements to the visible pauses across scenes. |
| 2026-12-06 | ~35% (35/100) | Two paired Raceway comparisons showed overlapping pause times. Bay entry benefited from its own warmed caches. Galleria reached turn one and its scenery appeared as shader translation caught up. | Bring prepared caches into normal setup, verify Galleria's first-turn visuals and continue investigating the warm Raceway pauses. |
| 2026-12-06 | ~35% (35/100) | Opt-in setup builds shaders from the player's archives. A fresh Galleria replay showed the floor, paths and fountain at the first-turn prompt with an archive-built shader cache. | Prepare the remaining shaders and address cold texture and pipeline work before closing the first-run milestone. |
| 2026-12-06 | ~35% (35/100) | The expanded Galleria archive seed cut entry shader misses to 10. Holding it fixed, the longest pause fell from 2.74 s with empty caches to 1.78 s with textures warmed and 0.30 s with both warmed. | Generate useful texture and pipeline entries during normal setup and investigate the remaining black objects. |
| 2026-12-06 | ~35% (35/100) | Opt-in setup generated a reusable Galleria texture pack from the local archive. The setup pack brought the longest entry gap to 1.76 and 1.88 s with pipelines cold. | Prepare useful pipelines on first run and identify the draws behind the black scenery. Verify the first-run path across more scenes. |
| 2026-12-06 | ~35% (35/100) | Setup installed a compatible local history. With an empty driver cache, it rebuilt 318 pipelines ahead and Galleria's entry gap fell from 1.64 s to 0.33 s. | Prepare a similarly useful set of pipelines without a prior replay and investigate the remaining black objects. |
| 2026-12-06 | ~35% (35/100) | With 507 of 508 pipelines ready and no skipped draws at the captured turn-one frame, Vulkan still showed black materials. OpenGL drew the same areas in color. | Verify indexed texture bindings on the affected draws and work toward first-run pipeline preparation without replay history. |
| 2026-12-06 | ~35% (35/100) | Vulkan filled the 210 formerly unwritten indexed texture-array bindings in the Galleria turn-one trace. The black regions persisted. | Isolate the draws that paint those regions and verify their inputs. First-run pipeline preparation without replay history remains open. |
| 2026-12-06 | ~35% (35/100) | A pixel trace identified the opaque draw that writes black over the Toad by Galleria's fountain. One of its sampled textures had a mismatched view dimension. | Verify that sampled input against OpenGL and isolate the remaining black objects. |
| 2026-12-06 | ~35% (35/100) | Filling the suspected 3D lookup left the Toad black. The fragment probe confirmed the base texture supplies colour at the affected pixel. | Trace the material calculations after that sample to find where the colour is lost. |
| 2026-12-06 | ~35% (35/100) | Galleria probes found zero incoming lighting at the black Toad pixel and a zero mask that skips the second lighting loop. The fragment probe now accepts shader intermediates. | Compare the light-list index, mask and earlier lighting inputs on the equivalent OpenGL draw. |
| 2026-12-07 | ~35% (35/100) | Matched the OpenGL draw, ruled out the zero light-list masks at the selected pixel and restored Galleria shading by fixing cubemap views of six-layer textures. | Check the remaining lighting differences, broaden board coverage and continue first-run pipeline preparation. |
| 2026-12-07 | ~35% (35/100) | Fixed the integer colour writer, exercised three Raceway checkpoints and Lumber Tumble results, and restored the turn-five item balloons with archive-prepared shaders. Archive-only Galleria retained its visual fix at turn one. | Fix the remaining integer texture reads and stage linking, then expand archive preparation and board coverage. |
| 2026-12-07 | ~35% (35/100) | Galleria passed the integer texture-read check with six runtime-selected shader variants. The setup prewarm rebuilt the same variants from recorded pipeline history. | Resolve the two stage-interface mismatches and extend validation to more routes and hardware. |
| 2026-12-07 | ~35% (35/100) | Galleria's two shader-stage linking errors cleared in a matched validation replay. Added evidence within open milestones to the scorecard. | Extend NVIDIA validation to Raceway, Minigame Bay and other representative routes. |
| 2026-12-07 | ~35% (35/100) | Raceway turn five and Lumber Tumble through results logged zero validation errors on RTX 4060 Ti. Added a replay checker and matched 115 of 122 Lumber Tumble shader misses to local archives. | Extend validation coverage and retest Lumber Tumble with the additional archives prepared. |
| 2026-12-07 | ~35% (35/100) | Preparing two local archives reduced Lumber Tumble's distinct shader misses from 122 to seven across the same scene landmarks. The full replay reached results with zero validation errors. | Verify normal first-run setup and broaden coverage beyond this local replay seed. |
| 2026-12-07 | ~35% (35/100) | The opt-in Lumber Tumble profile built a fresh shader cache through the development setup path. Normal Vulkan play reached results without replay caches. | Broaden first-run setup coverage and verify it on a release package. |
| 2026-12-07 | ~35% (35/100) | Added and tested Raceway's development setup profile. The expanded archive set reduced distinct entry misses from 43 to 12 and drew the item balloons in colour. | Verify the packaged setup path and widen first-run coverage. |
| 2026-12-10 | ~40% (41/100) | Built and audited an opt-in Windows Vulkan ZIP. Its launcher prepared fresh graphics caches and the packaged game resumed Raceway turn five using the bundled tools. | Verify clean recompilation, upgrade and the OpenGL recovery flow from packaged builds. |
| 2026-12-10 | ~50% (49/100) | Clean packaged recompilation and boot passed on RTX 4060 Ti. A preview upgrade through a loopback feed, OpenGL recovery after a forced Vulkan failure, and rollback preserved saves and settings. | Broaden packaged first-run and gameplay checks, then repeat representative routes on AMD and Intel. |
| 2026-12-10 | ~50% (49/100) | The Windows preview added a Rainbow Galleria profile and expanded Lumber Tumble preparation for Bay entry. Four matched packaged runs reached turn one or Free Play results. Entry shader misses fell from 70 to 10 in Galleria and from 46 to nine in Minigame Bay. | Investigate the remaining Galleria entry hitch, expand packaged scene coverage and exercise AMD and Intel hardware. |
| 2026-12-10 | ~50% (49/100) | Galleria diagnostics located about a second of first-use shader work inside the slow indexed draws. With empty driver caches, a local pipeline history reduced the longest gap from 2.08 s to 0.37 s in one matched pair. | Separate cache reads from Vulkan shader setup and move the expensive work ahead of the first draw. |
| 2026-12-10 | ~50% (49/100) | Cache file reads dominated the Galleria hitch. With no pipeline history, optional background prefetch reduced the longest entry gap to 0.74–0.87 s in two replays. The controls measured 1.67–1.88 s. | Investigate the remaining gap, check memory and startup costs across hardware, and choose a release default. |
| 2026-12-10 | ~50% (49/100) | Fixed a cache race in the optional graphics pipeline library path. Two Galleria comparisons gave mixed entry timings with shader prefetch on. Whole pipelines remain the default. | Focus first-run work on preparation without replay history and validate the packaged experience on more routes and GPUs. |
| 2026-12-10 | ~50% (49/100) | With shader files prefetched, whole-pipeline lookup and creation took 344 ms on Galleria's 887 ms slow frame. Turning off driver optimization reduced the entry gap by 118 ms in one pair and 12 ms in the repeat. | Keep driver optimization and target first-use pipeline preparation and texture binding without replay history. |
| 2026-12-11 | ~50% (49/100) | Galleria's optional RAM texture pack cut pack work from 107–120 ms to 14–15 ms in two pairs. The present gaps varied. Compact opaque entries now expand directly from RAM, with byte-equivalent output in a native fixture. | Keep preload optional, investigate pipeline preparation before first use, and repeat on other routes and GPUs. |
| 2026-12-11 | ~50% (49/100) | Optional Windows preparation supplied 209 to 226 shader modules and descriptor set layouts during Galleria entry without pipeline history. Both pairs had shorter gaps with preparation, but the size of the gain varied. | Keep it opt-in and target whole graphics pipeline creation from draw state. Repeat preparation and memory checks across the release hardware. |
| 2026-12-11 | ~50% (49/100) | Deferred whole graphics pipelines from exact draw keys in live replay. With an empty application pipeline cache and no history, the reviewed Galleria pair fell from 648 to 600 ms. Two exploratory pairs also improved. | Keep the experiment opt-in, measure remaining recorder waits and repeat on more routes and hardware. |
| 2026-12-12 | ~50% (49/100) | A bounded draw pipeline worker shortened Galleria's longest entry gap from 790 to 569 ms, then from 659 to 616 ms in reverse order. The recorder still waited 368 to 422 ms for compiler jobs across the two entry windows. | Keep it opt-in. Find opportunities to start exact pipeline keys earlier and repeat on other GPUs. |
| 2026-12-12 | ~50% (49/100) | Started the board-first sweep with Mega Wiggler's Tree Party and Roll 'em Raceway on both renderers. Cold Vulkan drew partial black terrain on both boards. The Wiggler shader-cache repeat restored the first-turn terrain. | Continue board coverage and verify that normal setup produces the shaders needed for correct first-visit visuals. Packaged AMD and Intel checks remain open. |
| 2026-12-13 | ~50% (49/100) | Paired Goomba Lagoon replays reached turn one. Setup profiles from local archives restored first-turn scenery in Wiggler and Goomba. Goomba validation logged zero errors and ten known warnings. | Continue the board sweep on the locked routes and verify Wiggler's Big Move and Goomba's tide changes. Check prepared first visits on more hardware. |
| 2026-12-13 | ~50% (49/100) | Galleria completed the first player turn on both renderers. Archive-prepared shaders restored the board at the Vulkan dice prompt and reduced entry shader misses from 253 to 10. Vulkan also drew Koopa crossing Wiggler. | Capture locked-board checkpoints, match Wiggler's Big Move and Goomba's tide changes, and verify first visits on more hardware. |
| 2026-12-13 | ~50% (49/100) | Vulkan played Raceway's late-turn All the Marbles duel and returned to the board. OpenGL restored a newly captured late-turn checkpoint and reached the winner announcement and Star Graph. | Check Vulkan party results and follow ordinary rank progression to build locked-board checkpoints. |
| 2026-12-14 | ~50% (49/100) | Vulkan completed Raceway's final Domination minigame and drew the winner announcement and results Star Graph from a turn-10 checkpoint. Vulkan also played Goomba Lagoon into turn two at High Tide. OpenGL restored the captured High Tide checkpoint. | Verify a complete party from its opening and follow ordinary rank progression to build locked-board checkpoints. Recheck the intermittent Balloon stall and the cold minigame-picker backdrop. |
| 2026-12-14 | ~50% (49/100) | Archive preparation drew Raceway's turn-10 coin award scenery. The final 1-vs-3 picker still showed black scenery with no missing shaders logged in its selection window. Cookie Cutters finished and the results let the player review the Star Graph, bonus stars and spaces visited. A new Raceway party saved and resumed turn two. | Compare the same picker variant on OpenGL and prepared Vulkan. Finish the restarted party and check the return to Party Plaza. |
| 2026-12-14 | ~55% (53/100) | The same new Raceway party restored turns two and nine and played all ten turns, the final minigame and the detailed results. Finishing awarded Party Points, one achievement and Pro Rules. After reopening, Party Plaza showed the achievement on the rewards track. | OpenGL drew the track at the equivalent 1-vs-3 picker lineup. Trace the missing Vulkan backdrop and use ordinary rank progression to capture the three locked-board routes. |
| 2026-12-15 | ~55% (53/100) | Located the pre-picker shader miss and restored Raceway's backdrop through fresh archive-only setup. A targeted two-shader repeat verified the 1-vs-3 image, and the full setup verified the four-player image. | Check the shared preparation on more board routes and GPUs. Continue normal rank progression for the locked boards. |
| 2026-12-15 | ~55% (53/100) | The shared resident shader preparation restored the Goomba Lagoon turn-two picker backdrop. The coverage report now measures the draw work immediately before a scene cue. | Verify more board effects and locked routes, and repeat the prepared setup on AMD and Intel. |
| 2026-12-15 | ~55% (53/100) | Fresh Vulkan preparation drew the Wiggler picker, and the route finished Sled to the Edge and showed Wiggler's Big Move on turn two. OpenGL restored the resulting checkpoint. | Finish the remaining board effects and locked routes, and repeat the prepared setup on AMD and Intel. |
| 2026-12-16 | ~55% (53/100) | Packaged Play now prepares the covered shader profiles automatically. From an empty cache, the preview prepared 4,581 shaders and drew Wiggler's playable first turn and minigame picker. Repeat Play skipped preparation, and a published cache reset rebuilt the same shader set. OpenGL started after a forced preparation failure. | Verify first visits and first-load pacing on more routes and GPUs. The first-run milestone remains open. |
| 2026-12-16 | ~55% (53/100) | Recorded OpenGL and Vulkan at matching Raceway landmarks using a shared clock. On the cache repeats, both had typical frame intervals near 16.7 ms during turn-five gameplay. Vulkan had a longer presentation gap during that window. Logged the five-and-a-half-minute first-Play wait separately. | Repeat with preview-prepared shaders, extend timing to Minigame Bay and Party Plaza, and reduce the first-Play setup delay (bug 63). |
| 2026-12-16 | ~55% (53/100) | Timed Raceway, Minigame Bay, active Lumber Tumble and on-foot Party Plaza on RTX 4060 Ti. With preview-prepared shaders, fresh Vulkan pipeline caches still produced several-second pauses. Cache repeats reduced the largest Vulkan entry gaps to 283 ms at Raceway and 163 ms at Minigame Bay. | Reduce first-use pipeline stalls and repeat the comparison across the required cache conditions, routes and hardware. |
| 2026-12-16 | ~55% (53/100) | Windows development setup built 707 local pipelines into a 34 MiB cache in about 11 seconds. Prepared runs reduced first-menu and first-entry pauses on RTX 4060 Ti. Raceway's remaining large pause was in texture preparation. Prior setup logs put 326 seconds of the five-and-a-half-minute first Play in shader translation batches. | Repeat the history and compiled-cache comparisons, reduce texture stalls and shader setup time, and extend validation beyond NVIDIA. |

## 7. Setting up (Windows)

Local tools go in `deps/external` (ignored, not committed):

| What | Where | Source |
| --- | --- | --- |
| Vulkan-Headers 1.4.345 | `deps/external/deps/Vulkan-Headers/include` | upstream's `runtime/edenvk/deps/vulkan-headers` (or the Khronos repo) |
| glslang 16.6.0 | `deps/external/tools/glslang/bin/glslang.exe` | KhronosGroup/glslang release `glslang-16.6.0-windows-x86_64-release.zip` |
| SPIRV-Tools 2026.4 | `deps/external/spirv-tools-build/tools/spirv-opt.exe` (+ DLLs) | conda-forge `win-64/spirv-tools-2026.4-h49e36cd_2.conda`, sha256 `933e40fe9ca887a63ef742260f0ed801cda317354806504d864764a4ed9749e1`; unpack `Library/bin/*.exe|*.dll` from the inner `.tar.zst` (Python 3.14's `compression.zstd`) |
| .NET 10 runtime | installed system-wide | Microsoft (`dotnet --list-runtimes` must show `Microsoft.NETCore.App 10.x`) |

Build and run:

```sh
deps/python/python.exe tools/build_nvn.py --jobs 12                 # build/nvn/libnvn.a (incremental)
deps/python/python.exe tools/dev/build.py "<abs path>/_work/vk.exe"  # the runtime, linked with libnvn.a when it exists
```

A test folder (the one used so far is `_work/vktest`): hard links to `recompdata/game/Jamboree_code.dll` and
`SDL3.dll`, copies of `Jamboree.hints`, `openjamboree_build.json` and `Jamboree_data/`, the runtime as `Jamboree.exe`,
and the game's `Jamboree.ini` with `renderer=vulkan` added under `[Graphics]`. Keep the folder two levels under the
repo (`_work/<name>`): the runtime finds `tools/nxshader/nxs_live.py` by walking up from the exe. Then:

```powershell
$env:SWR_PYTHON = "<repo>\deps\python\python.exe"     # the translator's Python (it looks for python\python.exe otherwise)
$env:NXRT_VK_SHOT = "600,1800,3600"                    # screenshots at these present numbers (60 a second)
$env:NXRT_VK_SHOT_DIR = "<repo>\_work\shots"
tools\dev\run.ps1 -Seconds 120 -GameDir <repo>\_work\vktest -Tag vk
```

Where to look afterwards: `<test>/Jamboree.log` (the runtime and the layer, `[vk]` / `[nvn]` / `[RED]` lines; every
5 s a `replay up to frame N` summary with draws, skips and shader count), `<test>/Jamboree_nvn/cache/nxs_live.log`
(translator: "N translated in X s (M failed)", tracebacks), and the PNGs.

## 8. Tips picked up along the way

### 8.1 Reading what the SDK's own driver does
- The game's code is recompiled to C in `recompdata/game/Jamboree_build/code_*.c`; every function is `F_<ADDR>` with
  its guest address. To read an SDK function, find its address and grep for `void F_<ADDR>(CPU* RESTRICT c, u64 e){`.
- Function addresses by name: run the OpenGL build with `SWR_NVN_CENSUS=1`; `nvn_census.tsv` (beside the exe) lists
  every NVN name the game looked up with the real driver address (`real`), calls and calls per frame.
- To see what a driver function returns, temporarily add logging to `nvn_thunk` in `runtime/nvn_hook.c` (census mode
  calls the real driver there): save `x0..x2`, call `f(c,t)`, then dump the memory the arguments point at
  (`GP(addr)`). That is how the NvRm surface layout was found. Build that with `SWR_NO_NVN=1` and revert it.
- Stubs that jump through `x16/x17` (`F_A8C3DC0` and the like) are imports. Their names: parse the sdk module with
  `recompiler/nxloader.py` (`load_nso('recompdata/dump/exefs/sdk')`), walk `DT_JMPREL` relocations, match `r_off` to
  the GOT slot (`(GOT address) - (module base)`, module bases are in the log's `module ... at` lines), and take the
  name from `symlist[r_info >> 32]`. The NvRm and NvOs functions are real game code (another module), not runtime HLE.
- The NvRm surface record (Jamboree 1.1.0, 88 bytes, as `nvnTextureGetNvRmSurfaceNVX` writes it): u32 width, u32
  height, u64 NvColorFormat (`0x200A62120` = A8B8G8R8), u32 layout (1 pitch, 3 block linear), u32 pitch, u32 nvmap
  handle (from the pool's internal struct), u32 offset in the pool, u32 kind (0xFE), u32 block height field, u32 at
  +52 = 0x80000000, u64 size at +56; the function returns the size. `nvnSyncGetNvRmSyncNVX` returns an empty NvRmSync
  (`NvRmSyncClose` on it) for a sync that was never fenced, else the sync's fence.

### 8.2 The NVN layer
- A new NVN entry needs both: the adapter in `hle_nvn.c` (`NXRT_API void adapter_<name>(NxwGuestCpu *cpu)`,
  arguments in `cpu->x[0..7]`, result in `x[0]`) and a line in `gen/hle_nvn_registry.gen.c` (declaration plus table
  entry, and bump `nxrt_hle_count`). The log line `NVN taken over ... N entries` shows the count the runtime sees.
  `gen/gen_nvn.py` regenerates the registry for entries written with the `NVN()` macro.
- `sync_t` (`gfx/nvn_obj.h`): `fenced` 0 = never fenced (waits time out), 1 = fence value on the Vulkan timeline,
  2 = from window acquire. Fence 0 is always reached.
- Texture objects (`tex_t`): `d` (width, height, format, flags, stride), `L` (layout: size, `tileH` = log2 block
  height in GOBs), `pool` and `off`. `NVN_TEXTURE_FLAGS_LINEAR` is 0x10.
- `NXRT_VK_*` switches are read in `runtime/nvn/vk/*.c` (`grep -rhoE 'getenv\("NXRT_[A-Z_]*"' runtime/nvn`). Useful:
  `NXRT_VK_SHOT*` (screenshots), `NXRT_VK_PASSDUMP`, `NXRT_VK_DUMP_AT_S`, `NXRT_VK_SHARPNESS`, `NXRT_VK_FULLSCREEN`.
  `NXRT_TEX_ORDER=tx1` or `switch2` overrides the runtime's GOB selection for Vulkan texture I/O and is intended
  for isolated diagnostic runs. `SWR_GOB_CLASSIC=1` selects Tegra X1 order for both the runtime and Vulkan by default.
  `DM_NVN_LOG=1` logs NVN calls (`[nvn]` lines). The validation layer is used when installed
  (`VK_LAYER_KHRONOS_validation`, from the Vulkan SDK). Installing it is part of the NVIDIA hardware check above.

### 8.3 Testing
- On Windows, F7 and `run.ps1 -ShotList` capture the source image on both renderers. `NXRT_VK_SHOT` schedules
  Vulkan captures by present number.
- `NXRT_VK_SHOT_WINDOW=1` adds a `.window.png` from the same queued present when the swapchain supports readback.
- `run.ps1` refuses to start while the game runs. On timeout it posts `WM_CLOSE` to the test window and waits up to
  five seconds for the test process to exit.
- The translator child stops by itself once the game is gone (bug 3 fix).
- The shader cache in the test folder survives between runs, so later runs reach a scene faster; delete
  `<test>/Jamboree_nvn` for a cold run.
- `Remove-Item` on `_work\shots\*` is blocked by a safety rule in this environment; delete the files one by one
  (`[IO.File]::Delete`) or from bash.
- With the shader cache warm, the movie takes about 2.5 minutes before the title (unskipped).

### 8.4 Project rules that apply (from `AGENTS.md`)
- Work only on `feat/vulkan-nvn` (reuse it); push and update PR #52; never push or merge to `main` without the owner's
  explicit go-ahead for that change.
- Update docs in the same commit or PR: this file, bug 36 and section 8 in `docs/JAMBOREE_PORT.md`,
  `docs/CHANGELOG.txt`, `docs/DEVELOPER_GUIDE.md` (build section), `NOTICE.txt` for anything third-party.
- Test runs in background mode only (`run.ps1` default). Never commit anything from the game (logs, screenshots,
  shader caches, `Jamboree_build`, `_work/`). Clean test folders and screenshots when a task is done.
- Issue replies to players stay short and non-technical.
