# SwitchRecomp developer guide (for AI assistants and contributors)

SwitchRecomp is a static recompiler for Nintendo Switch games: AArch64 code becomes C (Python front end), GCC turns
that C into a native module, and a C runtime emulates Horizon OS (kernel, IPC, services) and the Maxwell GPU
(OpenGL 4.6). This guide covers how to build it, how the parts fit together, how to read the diagnostics users send,
and the bugs that are still open.

Rules of the project:
- The version is **0.4.1** (major.fix.sub: fix 40 is 0.4.0, 0.4.1 a sub-release) (`SWR_RUNTIME_VERSION` in `runtime/main.c`). Changes go in `docs/CHANGELOG.txt`,
  in English.
- No code from GPL-2.0-only or other incompatible projects. yuzu, Eden and similar emulators may be read to understand
  hardware behavior, but their code is not copied.
- Every source file keeps the header `SwitchRecomp - Copyright 2026 MZ Labs` (AGPL v3 with NOTICE.txt).
- Packages stay under 20 MB. Python, GCC and SDL2 are downloaded by `recompiler/Install.bat`, not shipped.
- A fix is not done until it is explained by a mechanism (log, trace or replay), not by trial and error.

---

## 1. What to install

### Linux (Debian/Ubuntu names; use your distro's equivalents)

```sh
sudo apt install build-essential gcc python3 \
    libsdl2-dev libx11-dev libgl-dev libegl-dev \
    mingw-w64 gcc-mingw-w64-x86-64-win32 \
    squashfs-tools p7zip-full zip imagemagick xdotool wine
```

- `gcc`, `python3`: the recompiler and the Linux runtime.
- `libsdl2-dev`, `libx11-dev`, `libgl-dev`: the Linux x11 runtime (audio uses SDL2).
- `x86_64-w64-mingw32-gcc` (the **win32 thread model** variant): cross-builds the Windows runtime and tool.
- `p7zip-full`: opens users' capture `.7z` files.
- `imagemagick`: converts the `.ppm` images in traces (`convert x.ppm x.png`, `montage`).
- `libegl-dev` and Mesa (llvmpipe): offscreen replay of captured shaders (section 5.4).
- `wine` (optional): runs the Windows build to check it starts.

### Windows

Run `recompiler\Install.bat`. It downloads Python 3.14 (NuGet) and GCC (conda-forge) into `deps/` and checks
each download against its SHA-256. `tools/get_deps.py` holds the pinned URLs and hashes.

---

## 2. Building

All commands run from the `SwitchRecomp` folder.

```sh
# runtimes (one per target/backend)
python3 recompiler/switchrecomp.py --build-runtime --target linux --backend x11      --cc gcc
python3 recompiler/switchrecomp.py --build-runtime --target win64 --backend win32    --cc x86_64-w64-mingw32-gcc
python3 recompiler/switchrecomp.py --build-runtime --target linux --backend headless --cc gcc
python3 recompiler/switchrecomp.py --build-runtime --target win64 --backend headless --cc x86_64-w64-mingw32-gcc
# outputs: recompiler/bin/runtime_linux_x11, runtime_win64_win32.exe, runtime_*_headless[.exe]
```

A game folder holds `<Game>` (or `<Game>.exe`), which is a copy of the runtime, plus `<Game>_code.so` /
`<Game>_code.dll` (the recompiled game), `<Game>_data/`, `<Game>.ini` and `<Game>.log`.

For a local Windows playtest, run `tools/dev/playtest-build.ps1` from the source checkout you want to test.
In a feature checkout, the scripts select `recompdata/branches/<branch>/` in the shared repository, with slashes
in the branch name written as hyphens. The `main` checkout selects `recompdata/game/`, which the start screen plays.
Prepare the branch's game folder first with its own runtime, compatible code DLL, config and working saves.

A successful build updates a closed install and saves the previous runtime in its `.playtest`
folder. Run `tools/dev/playtest-build.ps1 -ApplyPending` to apply a staged build without recompiling.
`tools/dev/run.ps1` starts the same branch install by default. Use `-GameDir` for an existing isolated test
folder, including one with `Recomp.exe`. Keep each test in its original folder. The builder refuses updates
to another branch's install or the launcher's install from a feature checkout.

`OpenJamboree.exe prepare` puts the runtime from `recompiler/bin/` in the game when only the runtime changed. Use the
playtest build command for source-branch builds. Use `tools/dev/build.py <output>` to build an isolated runtime without
updating a game.

### Native renderer (renderer=vulkan, in development)

Plan, status and the full setup are in `docs/PLAN_NATIVE_GPU.md`.

`runtime/nvn` (the NVN layer on Vulkan) builds into `build/nvn/libnvn.a` with `deps/python/python.exe tools/build_nvn.py`;
`switchrecomp.py` links it when that file exists. Rebuild this library before using `tools/dev/build.py`
to test changes under `runtime/nvn`. Confirm the intended renderer and diagnostic switches in the replay log.
The library build uses `deps/Vulkan-Headers/include`, `tools/glslang/bin/glslang.exe` and
`spirv-tools-build/tools/spirv-opt.exe` from `deps/external`. See bug 36 in the port notes for the versions.
The live shader translator (`tools/nxshader/nxs_live.py`) runs with the game and needs the .NET 10 runtime;
set `SWR_PYTHON` to `deps/python/python.exe`. Pick the renderer with `renderer=vulkan` under `[Graphics]` in the
game's `.ini`. Windows F7 and `run.ps1 -ShotList` save the source PNG on Vulkan and OpenGL.

Use `tools/dev/prepare-replay.ps1 -Renderer vulkan` for an isolated Vulkan replay. It selects the
renderer in the replay's INI and stages the replay directly under `_work` so live translation
can find the checkout's shader tool. Use `-Renderer opengl` for the comparison. For a runtime
snapshot already configured for Vulkan, `-AtWorkRoot` gives it the same placement. Pass the
returned folder to `run.ps1 -GameDir` and `finish-replay.ps1 -GameDir`.

An experimental setup option prepares Vulkan shaders from the player's extracted archives. It uses bundled
Python 3.14, the shader translator, .NET 10 and SPIRV-Tools. Run it with an isolated development install's
`--data` path while the game is closed.

```powershell
deps/python/python.exe launcher/prepare.py --game <game-folder> --data <development-install> --prewarm-vulkan bd~bd05.nx.bea --prewarm-vulkan bd~bd00.nx.bea
```

Repeat `--prewarm-vulkan` for each desired archive under `romfs/Archive`. On an existing prepared install you
can omit `--game`. The setup flag also runs when the game executable is current. It writes a local shader cache
under the selected install and reuses valid translations on repeat runs. It currently covers recognized Switch 1
shader records in selected archives. Other shaders can still be translated while playing. The optional Windows
Vulkan preview carries the same helpers under `deps/vulkan`.

Choose a shader profile to prepare the shared, menu and route archives together. Raceway includes the shared
board and Yoshi shaders used in the turn-five check. Galleria includes shaders for the board and its nearby
characters and props. The Wiggler and Goomba profiles include the board archives and first-turn
character and object shaders. The Lumber Tumble profile also prepares character shaders seen on
entry to Minigame Bay.

```powershell
deps/python/python.exe launcher/prepare.py --data <development-install> --prewarm-vulkan-profile lumber-tumble
deps/python/python.exe launcher/prepare.py --data <development-install> --prewarm-vulkan-profile raceway
deps/python/python.exe launcher/prepare.py --data <development-install> --prewarm-vulkan-profile wiggler
deps/python/python.exe launcher/prepare.py --data <development-install> --prewarm-vulkan-profile goomba-lagoon
deps/python/python.exe launcher/prepare.py --data <development-install> --prewarm-vulkan-profile galleria --prewarm-vulkan-textures bd~bd05.nx.bea
```

Add individual archives with `--prewarm-vulkan` if needed. Setup processes each
archive once and prepares shaders from the local game. The shared profile includes
the resident graphics archive, whose standalone BNSH assets can be untagged. Texture
and pipeline preparation use their own flags.

To prepare textures on Windows, use the same development install and the repeatable
`--prewarm-vulkan-textures` flag. You can combine it with shader preparation.

```powershell
deps/python/python.exe launcher/prepare.py --data <development-install> --prewarm-vulkan-textures bd~bd05.nx.bea
```

The tool builds a helper with the Windows NVN toolchain and reads single-layer, block-linear 2D
ASTC textures from selected Switch 1 archives. It uses the Vulkan runtime's conversion code and
writes `astc_cache/index2.bin` and `pack2.bin` beside the game executable. Close the target game
before preparing its pack. A second setup reuses existing levels. The current tool also prepares
small mip levels, including ones that may never use the runtime's disk pack.

To investigate missing objects, set `NXRT_VK_PASSDUMP` to the present immediately before the
captured frame. For example, pair `NXRT_VK_PASSDUMP=5569` with a source capture at frame 5570. Follow
the numbered draw attempts in the log. If a shader is unavailable, the trace names the program's
registered keys. Descriptor records show writes and reuse, including null texture views and array
bindings left unwritten. The trace counts written array bindings and reports how many elements
have real image views. The current indexed path handles combined texture and sampler words from
one uniform-buffer table with eight-byte entries on devices with null descriptor support. Empty
or invalid handles use null views. Use the same checkpoint, scene controls and shader cache for
a follow-up.

The Windows Vulkan control pipe accepts `texdump trace` for a live isolated replay. It
records the pass log and texture output for one frame from a single request. Match the
pass header's preceding present to the `.tex-<present>-...` filename. With
`NXRT_VK_TD_PASSES=1`, the per-pass `.pass-...` files use the following present's number.

For pixel tracing, add `NXRT_VK_PIXELTRACE=5569,1152,648,658,151` to a Vulkan replay. The
arguments select the preceding present, the colour target's width and height, and its pixel
coordinates. The trace samples colour attachment zero for eligible single-sample, four-byte
formats, along with depth when a compatible attachment is present. It logs the draw number,
shader key, image subresource and raw pixel value after each draw. The 1,024-sample limit bounds
readback work. Use the pass dump to identify the image format and relate the values to surrounding
draws, clears and copies. For the packed R11G11B10 HDR target, append `,mark` to set the probe pixel
to magenta before each eligible draw. This makes writes of the same colour visible in the log.
Collect a separate ordinary capture for visual comparison because the marker changes the probe pixel.

Use the fragment probe to display a sampled texture colour or selected intermediate values.
Pass an existing local SPIR-V file and a new output path.

```powershell
deps/python/python.exe -I tools/nxshader/nxs_probe_sample.py <source.spv> <probe.spv> --binding 5
deps/python/python.exe -I tools/nxshader/nxs_probe_sample.py <source.spv> <probe.spv> --rgb-values <R-id> <G-id> <B-id>
```

The tool supports direct vec4 samples from combined samplers in set zero. If the binding has
multiple sample sites, select one with the one-based `--site` argument. For intermediate colours,
use the numeric result IDs from `spirv-dis --raw-id` without the percent signs. Choose float32
values available on every path that returns from the fragment entry point. The probe retains the
original alpha and validates the modified shader. To test it, replace the matching `.spv` in a
fresh, isolated replay cache while keeping its reflection JSON and `CHAIN`. Use the ordinary
shader cache for the comparison run.

To find the OpenGL shader for an archived Switch 1 Vulkan graphics shader, pass a local archive,
the OpenGL replay's saved shader inputs, and one or more Vulkan keys.

```powershell
deps/python/python.exe -I tools/nxshader/nxs_match_gl.py <archive.nx.bea> <shader_inputs_v1.bin> <vulkan-key>
```

The matcher checks the stage and the recorded instruction bytes. Use the returned OpenGL key to
search a frame trace. Confirm the draw's target and vertex shader when the same material appears
in several passes. The script reads the local archive and shader cache in place.

You can also prepare pipelines using a history from a completed local replay made with this renderer.

```powershell
deps/python/python.exe launcher/prepare.py --data <development-install> --prewarm-vulkan-pipelines <recorded-history.tsv>
```

Look beside the replay's driver cache for `pipelines-v1-*.tsv`. Setup installs matching histories
as `pipelines-setup.tsv`. Repeat the option to combine routes in priority order. Duplicate rows
keep their first position, and histories with different renderer profiles cannot be combined.
At startup Vulkan checks the GPU and dynamic graphics settings recorded in the header, then builds pipelines
whose shaders are ready. The setup step works without a driver cache. Local pipeline history continues to
be recorded separately. Older unversioned `pipelines.tsv` still works in an existing install.
Fragment entries can include a recorded integer texel-fetch variant. The prewarm reconstructs the
variant from the original cached shader and leaves the shader cache itself untouched.
When a vertex and fragment pair needs default values for a missing varying, pipeline creation
derives the vertex variant from the two stages. Existing histories carry enough information
to rebuild it, including histories recorded before the fix.

To build a driver cache before launch, close the game and use an isolated Windows Vulkan preview install.

```powershell
deps/python/python.exe launcher/prepare.py --data <development-install> --prepare-vulkan-preview --prewarm-vulkan-pipelines <recorded-history.tsv> --compile-vulkan-pipelines
```

This first prepares or reuses the preview shader cache, then starts a windowless Vulkan setup process.
It compiles recorded pipelines whose shaders are ready, and writes the cache for the local GPU and
driver. Later launches can use the driver cache alongside the same background prewarm.
Use `pipeline-setup.log` beside the game executable to check completed entries, missing shaders and
build failures. A partial build is usable. An incompatible profile or zero completed entries fails
the opt-in step. Omit the history option to reuse the installed seed. Keep histories and cache
binaries local.

For a validation run, enable the Vulkan validation layer and give the completed replay to
the log checker. Use ordered RomFS landmarks to confirm the route reached its intended scene.

```powershell
deps/python/python.exe tools/dev/check-vk-validation.py --landmark /Archive/mgm~mgm00.nx.bea --landmark /Archive/mgm~mgm01.nx.bea <replay-folder>
```

The JSON groups emitted messages by Vulkan rule ID where the layer provides one. It
also includes the most recent runtime totals when available, which may precede the end
of the replay. The checker returns 1 for validation errors and 2 for an incomplete or
mismatched run. Check the matching gameplay capture to confirm the scene rendered.

Use a local replay log to find additional archives worth preparing for a scene.

```powershell
deps/python/python.exe -I tools/nxshader/nxs_archive_coverage.py <Jamboree.log> --romfs <romfs-folder> --scene bd~bd05.nx.bea
```

The report checks archives opened by the end of the measurement window and suggests the archives covering
the most remaining shader misses first. The default window is 20 seconds from the selected archive's first
read. Pass the suggested archive names to `--prewarm-vulkan`. Unmatched keys and unreadable archives are
reported separately for follow-up. Run another replay with the new cache to verify coverage on screen.

Use an exact RomFS endpoint for full-route comparisons when replays reach the same
scenes at different speeds. For Lumber Tumble, start at the minigame archive and
stop when the results track opens.

```powershell
deps/python/python.exe -I tools/nxshader/nxs_archive_coverage.py <Jamboree.log> --romfs <romfs-folder> --scene mgm~mgm01.nx.bea --until-romfs /stream/SM_BGM_MGM01_RESULT.dspadpcm.bfstm
```

For a scene that reuses the current board archive, use an exact `romfs:` path as the start
marker. Raceway's final minigame picker, for example, opens
`/stream/SM_BGM_BD00_MGSELECT.dspadpcm.bfstm` before it opens the selected minigame archive.
Use `--lead-in 1` to include the one-time backdrop draw before that music cue. The
ending landmark must still occur after the cue. A fixed duration still runs for the
requested time after the cue.

Add `--draw-skips` to include the cumulative shader, pipeline and target skip deltas
between the last sample at or before the start and the first sample at or after the
end. The report shows both sample timestamps. Positive counts can include draws just
outside the requested window. Zero deltas mean the sampled counters stayed constant
across the window. A missing pair of samples or regressing counters produces `null`.
Distinct missing shader keys are reported separately for the exact RomFS window.

The Raceway turn-five replay used `--prewarm-vulkan bd~bd00.nx.bea --prewarm-vulkan chara~pc07.nx.bea`
with its existing shader seed. The repeat restored the item balloons and filled the entry shader gaps
reported by the archive coverage check.

To prewarm a Vulkan replay from a previous run's local shader dumps, run this from the repo root while the
destination replay is closed:

```powershell
deps/python/python.exe -I tools/nxshader/nxs_live.py --prewarm --dump _work/previous/Jamboree_nvn/cache/dumps --cache _work/next/Jamboree_nvn/cache
```

The command takes a snapshot of complete `.ctl`/`.code` pairs and reports how many shaders it reused, translated,
or failed to prepare. It returns nonzero if there are no complete pairs or any translation fails. For an isolated
replay, use its normal cache path or set `NXRT_SHADER_CACHE` to the absolute path of the prepared cache before invoking
`run.ps1`. Shaders outside the capture set still translate during play. Keep shader dumps and caches local.

For Vulkan texture timing, use the first board archive open to align the logs. `NXRT_VK_SLOW_MS` sets the
slow-frame threshold in milliseconds (default 50). The slow-frame line's ASTC joins measure time spent
finishing queued ASTC work during uploads, including when the replay thread helps run a job. This time is
part of its texture upload total. Compare it with the five-second ASTC pack report for reads and transcodes.
The same slow-frame line reports wall time spent walking command lists. That interval includes work done
during the walk, such as pipeline creation and texture uploads, and can also include blocked time.
Set `NXRT_VK_OP_TIMING=1` before launch to log the busiest timed opcode on each slow frame. Decode the opcode
with the enum in `runtime/nvn/gfx/nvn_obj.h`. Time attributed to a draw includes work the draw calls, and
child commands are timed individually. Leave this switch off for frame-time comparisons.

Set `NXRT_VK_PHASES=1` to see the slow frame's draw totals at the same frame number. The report separates flight
recording, shader lookup and variants, render targets, pipeline creation and binding, draw state, draw issue,
and descriptor creation and binding. Flight recording may resolve shaders before the main draw looks them up.
Memory sync includes work across command replay, and texture binding is part of descriptor setup. Use the
timings to locate stalls within one replay, then turn the switch off for pacing comparisons.
The report also shows time spent reading shader-cache files and time spent creating Vulkan shader objects.
These totals can include background work.

On Windows, `NXRT_VK_SHADER_PREFETCH=1` lets the renderer read prepared shader pairs on a background thread.
It examines up to 3,072 entries and retains up to 160 MiB of prefetched file data. When a draw first uses
a prefetched pair, the runtime checks that its translation chain is still current. Use a fresh prepared
cache and empty pipeline caches to compare the first visit with and without the option.

On Windows, `NXRT_VK_SHADER_PREPARE=1` also lets a below-normal-priority worker make shader modules and
their descriptor set layouts from prepared files already in RAM. It uses keys finalized during
program registration and enables shader file prefetch. The worker can queue 512 keys at a time,
accept 8,192 requests, and make 1,536 shaders per run. It copies at most 2 MiB of input for one job.
The regular lookup checks the translation chain and only adopts an object made from the same file
pair. Missing or replaced files follow the normal lookup path. Compare cumulative made and used
counts before and after the board archive opens. Keep both replay settings on the same shader-file
prefetch mode when comparing the added preparation work.

Set `NXRT_VK_DEFER=1` and `NXRT_VK_DEFER_PIPELINES=1` to try deferred whole graphics pipelines.
The replay copies the exact draw key and resolves its layout. The recorder gets or builds the pipeline
at the bind's position in the command stream, before recording that draw. Failure suppresses graphics
draws until another graphics pipeline binds or the command buffer ends. The log reports deferred key
binds, time resolving them on the recorder, failed binds and skipped draws. The standard slow-frame pipeline total
can include recorder work while this option is active. Keep command deferral, shader preparation and
cache seeds the same in both runs when measuring the effect. Pipeline libraries, executable statistics
and per-draw GPU checkpoints use the synchronous graphics pipeline path.

With both recorder options active, set `NXRT_VK_DEFER_PIPELINE_WORKER=1` to try a separate pipeline
compiler thread. It can hold up to 32 draw keys pending consumption by the recorder. Only the
recorder binds the result. It can still compile jobs the worker has yet to claim, and it takes
the regular recorder path when the queue is full. Use `tools/dev/measure-vk-replay.py --pipeline-work`
to include the change in the cumulative recorder and worker counters over the same interval
as the present gaps. The renderer reports these counters periodically, so the interval boundaries
have that reporting granularity. Time resolving on the recorder includes waiting for the worker.

`NXRT_VK_GPL=1` enables experimental graphics pipeline libraries on devices that support them.
The Vulkan log reports how many pipelines were linked, how many fell back to whole pipelines, and
how much time it took to build the reusable parts. Those parts are saved in the local driver cache
by the same incremental writer used for whole pipelines. Keep this option off for ordinary play.

`NXRT_VK_ASTC_PACK_RAM_MB=64` preloads up to 64 MiB from the existing ASTC pack during Vulkan startup.
The limit defaults to zero and is capped at 1,024 MiB. Pack entries that fall outside the snapshot or arrive
later still use the disk path. Verify the preload size, time and per-window count served from RAM in the
Vulkan log. The pack's read time includes expanding compact opaque entries back to BC3 and can include
work on multiple threads. Compare it with slow-frame ASTC joins and archive-relative present gaps.

`NXRT_VK_SHOT=600,1800` with `NXRT_VK_SHOT_DIR=<dir>` schedules Vulkan PNGs by present number.
Set `NXRT_VK_SHOT_WINDOW=1` to also save the scaled, letterboxed window image beside each source PNG.
In background runs, post Q+E together for L+R at the title.
If Vulkan relaunches to reserve guest memory, the runner uses the restarted game's window for scheduled
input and captures, then checks the original process for the exit code.

### OpenJamboree release package and Recomp Launcher

To make a separate Windows Vulkan preview ZIP, run the following from a Vulkan development checkout:

```powershell
powershell -File launcher/make_release.ps1 -Version 1.0.6-preview.1 -VulkanPreview
```

Unpack the `-VulkanPreview.zip` into its own directory. The preview needs a Vulkan-capable Windows driver,
the .NET 10 Runtime (x64), and the Microsoft Visual C++ Redistributable (x64). It includes embedded Python,
the shader translator, SPIRV-Tools and the texture helper. The standard package still runs OpenGL.
Run normal game setup first. To enable Vulkan choose **Settings > Graphics > Renderer** in the preview launcher,
or set `renderer=vulkan` in `recompdata/game/Jamboree.ini`. Use the same control to return to OpenGL if Vulkan fails.
Play prepares the shared shaders and the Raceway, Galleria, Wiggler, Goomba Lagoon and Lumber Tumble
profiles from the player's local files. It reports progress in Game files. Play after a cancellation retries
and reuses completed shaders. A preview update or removal of `Jamboree_nvn/cache/vk` prompts another check.
Existing valid shaders are reused where available. The readiness receipt lives with the published shaders.
The `--play` shortcut uses the same preparation, and an OpenGL launch skips it.

To prepare shaders without starting the game, run
`OpenJamboree.exe prepare --data recompdata --prepare-vulkan-preview`. For a Raceway test with both
the route's shaders and optional textures:

```powershell
.\OpenJamboree.exe prepare --data recompdata --prewarm-vulkan-profile raceway --prewarm-vulkan-textures bd~bd04.nx.bea
```

Use a fresh directory if overriding `-Stage`. Number Vulkan packages as `x.y.z-preview.N` and install
them in their own folder. A preview checks for a newer preview ZIP, and a standard install checks for a
standard ZIP. The draft preview packages are local builds. To test the updater, point
`OPENJAMBOREE_UPDATE_API` at a loopback fixture that serves a release record and the preview ZIP with its
SHA-256. From the older preview, run `OpenJamboree.exe update` and `OpenJamboree.exe prepare`, then use
`OpenJamboree.exe update --undo` and prepare again to restore the earlier runtime.

`launcher/make_release.ps1 -Version <x.y.z>` builds `dist/OpenJamboree-v<x.y.z>-Windows-x64.zip`: the tracked and new
source (without `_work/`), `recomplauncher.json` at the top, the runtime built from this source with GCC,
`OpenJamboree.exe` and a clean embedded Python from NuGet (hash-checked), without the parts setup never imports
(pip, ensurepip, venv, pydoc_data, sqlite, the C headers and libraries: `$pyDrop`). It refuses to package any game file or
game folder. `OpenJamboree.exe` is published trimmed (`PublishTrimmed`, `TrimMode` partial, in the `.csproj`): no
reflection-based `JsonSerializer` (use a source-generated `JsonSerializerContext`, like `StateJson` in `Paths.cs`),
no `dynamic` COM, and COM interfaces declared in this program (trimming drops unused members of .NET's own
declarations such as `ComTypes.IPersistFile`, which shifts their methods; see `Shortcut.cs`). After changing the start
screen, test the published build, not a debug run: every page (`OPENJAMBOREE_SHOT`), `info` and `extract` on a
`.nsp`, a desktop shortcut, the file pickers, a setup from scratch, and an update unzipped over the last release's
built folder. `prepare.py` writes the release (`VERSION.txt`, `dev` in a checkout) into `openjamboree_build.json`;
when it differs from this folder's, `Paths.Stale` is true and Play (or `--play`) runs setup without `--game` first,
which puts in a new runtime or recompiles from the kept copy, then plays.

The start screen's **Update** (`launcher/app/Updater.cs`, issue #25; also `OpenJamboree update [--undo]`) installs the
latest GitHub release in place, after mkw-recomp's updater: it downloads the `-Windows-x64.zip` to
`recompdata/update/`, refuses it unless its SHA-256 matches the `digest` GitHub lists for the file, unpacks it (no paths
outside the folder, and it must hold `OpenJamboree.exe`, `recomplauncher.json` and a `VERSION.txt` matching the tag),
then moves each file it replaces into `update-previous/` and the new one into place. A running `OpenJamboree.exe` can be
moved, not overwritten. Files the old release listed in `release-files.txt` (written by `make_release.ps1`) and the new
one lacks move to `update-previous/` too; releases before it have no list, so nothing is removed for them. On any
failure every file goes back. Undo swaps `update-previous/` back the same way. Never touched: `recompdata/`,
`deps/gcc`, `deps/lib`. What was moved aside while running goes to `update-old/` and is removed on the next start.
Off with `RECOMPLAUNCHER=1` and without `VERSION.txt` (a source checkout). The program finds its folder once at start
(`Prepare.Home`): a lookup during a swap would climb to a folder above it. To test without a release, stage two
releases with `make_release.ps1 -NoZip`, serve the newer one's zip and a `releases/latest` JSON (`tag_name`,
`html_url`, `assets` with `name`, `size`, `digest`, `browser_download_url`) from a local HTTP server, and set
`OPENJAMBOREE_UPDATE_API=http://127.0.0.1:<port>`. It needs the GCC and G++ from `recompiler/Install.bat`, and the .NET 10 SDK. Use `-Stage <folder> -NoZip`
to stage a test install without zipping.

Cutting a release (owner approval needed for the merge and the publish):
1. On a `release/vX.Y.Z` branch: the version line at the top of `docs/CHANGELOG.txt`, `docs/RELEASE_NOTES.md`, the
   README status table. Pull request, owner review, merge into `main`.
2. Build from a fresh clone of `main` (not the working folder): `git clone`, copy `deps/` in (or run
   `recompiler/Install.bat`), then `launcher/make_release.ps1 -Version X.Y.Z`.
3. Set the zip up from scratch in an empty folder (from the `.nsp` and from a dump folder) and boot it in background
   mode.
4. `gh release create vX.Y.Z dist/OpenJamboree-vX.Y.Z-Windows-x64.zip --target main --title "OpenJamboree X.Y.Z"
   --notes-file docs/RELEASE_NOTES.md`. The start screen's update check reads `releases/latest`, so a pre-release
   (`--prerelease`) is never offered to players; use one to test a build first.

- `launcher/app` (C#, LibHac) builds `OpenJamboree.exe`; `launcher/build_launcher.ps1` puts it in the project folder,
  where a checkout runs it exactly like a release. Without arguments on Windows it is the start screen
  (`LauncherForm.cs`, drawn with GDI+, modelled on mkw-recomp's launcher): Play, the controller (XInput), Settings
  (the game's `.ini`, `Ini.cs`), Game files (the build), Tools (save backup, shortcut, folders, update check, report)
  and Quit, an update card from GitHub's latest release, and the game files' state. `--play` starts the game
  directly (passing any further arguments to it); when `RECOMPLAUNCHER=1` it waits and exits with the game's code, and
  the start screen hides its update check. `info` lists the games and updates in one or more `.nsp`/`.xci`, with each one's display version
  (`version <id> <title version> <x.y.z>`, from its control.nacp) and its code (`code <id> <title version> <sha256 of
  exefs/main> <NSO build id>`), read without unpacking (an update carries its whole exefs). `prepare.py` decides from
  those lines in about a second, before the 5 GB unpack: a base game with known code is built alone; otherwise an
  update in the picked files (`--game`, plus `--update` for a separate update file) whose code is known is applied
  (`extract --patch-version=<n>`); otherwise it refuses and names the version and what to add. Code is known by
  `KNOWN_MAIN` (file SHA-256) or `KNOWN_BUILD_ID` (the NSO module ID, the same code however it was packed).
  `extract` unpacks `exefs/` and `romfs/` (and `control.nacp` beside them) with the player's keys, and `prepare` runs `launcher/prepare.py` with the release's Python (the Recomp Launcher's setup
  step). `OPENJAMBOREE_SHOT=<file.png>|<page>[|<tab>|<focus id>]` draws a page to a PNG without opening a window,
  for checking the layout in tests. `update [--undo]` installs the latest release in place, or undoes the last update (Windows,
  release package only; see the Update paragraph above).
- `launcher/prepare.py` checks the copy, fetches GCC and SDL3 once, unpacks into `<data>/dump`, checks `exefs/main`
  against the supported code, and recompiles into `<data>/game`. `<data>` is the launcher's `{data}`
  (`recompdata/` in the release folder). It prints `progress <0..1> <text>` lines and prints
  `progress 1 Already built` when the copy, the recompiler and the runtime are unchanged. When only the runtime
  changed, it copies the new runtime without recompiling.
- `prepare.py` writes everything it prints to `<data>/setup.log` (the run before is `setup.prev.log`): a header with
  the release, system, Python, who started it (RecompLauncher and its version, the start screen or the command line)
  and the picked file and size, then each step and every line. An unexpected exception puts its traceback there and
  ends on "Setup stopped on an unexpected error (...). Please report it with setup.log ...".
- RecompLauncher before 0.90.0-beta.68 stops a setup step after 5 minutes (beta.64-65 also pass `{data}` unfilled
  and no `RECOMPLAUNCHER_VERSION`). `prepare.py` refuses those at once with an "update RecompLauncher" line, printed
  last because those versions show only the last line: a literal `{data}` before anything is written, and
  `RECOMPLAUNCHER_VERSION` below beta.68 only when a full recompile is needed ("Already built" and a runtime-only update
  still finish). The start screen's own builds set `OPENJAMBOREE_START_SCREEN=1` and are never refused, even when
  RecompLauncher started the start screen.
- `recomplauncher.json` follows RecompLauncher's `docs/ADD-SUPPORT.md`, `docs/DEVELOPERS.md` and
  `docs/SETUP-INPUTS.md`. Check it against `docs/recomplauncher.schema.json` from that repo after each change
  (any JSON schema tool). `start` runs `OpenJamboree.exe --play` (the program the release ships, never the built
  `Jamboree.exe`), `prepare` the same program's `prepare`. `settings` edit `{data}/game/Jamboree.ini` by
  `Section/key`, so keep their keys and values in step with the runtime's ini tables (`runtime/main.c`) and the
  start screen's Settings (`LauncherForm.cs`). No `check` or `dumps`: the launcher's `nup_build_id` check refuses
  `.nsp`/`.xci` files, Switch title IDs aren't an `ids` check, and No-Intro sizes and CRC32s aren't verified here;
  `prepare.py` checks the copy instead.

Regression checks (builds, unit tests, homebrew GPU tests, games) are in REGRESSION.md.

---

## 3. Where things are

| Path | What it does |
| --- | --- |
| `recompiler/`: `switchrecomp.py`, `a64.py`, `codegen.py`, `nxloader.py` (`bin/` holds the built runtimes) | Recompiler: loads NSO/NRO, decodes AArch64 (`a64.py`), emits C (`codegen.py`), compiles the module |
| `runtime/main.c` | Startup, `.ini` options (`INI_OPTS` table, `INI_ALIAS` for old Spanish keys), stall watchdog, `threads.txt` |
| `runtime/kernel.c`, `svc_*.c`, `ipc.c` | Horizon kernel, SVCs, IPC and HLE services (fs, hid, vi, am, audio, nvdrv...) |
| `runtime/nvdrv.c`, `host1x.c` | nvhost devices, syncpoints, GPFIFO submits, NVDEC/VIC |
| `runtime/gpu.c` | GPU thread front end: pushbuffer parsing, `gpu_submit`, semaphores, syncpoint waits |
| `runtime/gpu_engines.c`, `gpu_3d.c` | Maxwell engines (3D, compute, 2D, DMA, inline-to-memory, macros) |
| `runtime/gpu_gl.c` | The OpenGL renderer (~4000 lines): textures, render targets, draws, compute, traces, profiler |
| `runtime/shader.c` | Maxwell shader â†’ GLSL translator (`shader_to_glsl`) |
| `runtime/glq.c`, `glq_gen.c` | GL call queue: the GPU thread records GL calls, a GL thread runs them. Driver lock for Intel |
| `runtime/shader_proc.c` | Optional helper process that compiles shaders (Intel crash isolation) |
| `runtime/astc.c`, `bcn/` | Texture decoders |
| `runtime/audio.c` | audren mixer, audout, output (waveOut / SDL2) |
| `runtime/backend_win32.c`, `backend_x11.c`, `backend_headless.c` | Window, input, F-key menus |
| `runtime/settings_ui.c` | F1 settings menu (Controls and Graphics tabs): options, input, and its image (Hind through `runtime/stb/stb_truetype.h`), which `gpu_gl.c` blends over the game |
| `runtime/lsfg.c` | Lossless Scaling frame generation integration |
| `tools/get_deps.py`, `recompiler/Install.bat` | the pinned, hash-checked downloads into `deps/` (GCC, Python, SDL) |
| `tools/dev/replay.c` | Offline replay of one captured draw (section 5.4) |
| `tools/dev/tools_sym.py` | Symbolizes trace addresses against the game's modules |

### How a frame flows
1. The game writes GPU commands and calls `nvdrv` SubmitGpfifo â†’ `gpu_submit()` queues the work for the GPU thread
   (a submit with a wait fence is waited on by the GPU thread, not by the game thread).
2. The GPU thread parses the pushbuffer (`gpu.c`) and runs engine methods (`gpu_engines.c`, `gpu_3d.c`).
3. Draws, clears and dispatches become GL calls in `gpu_gl.c`. Those calls go through `glq.c` to the GL thread.
4. Shaders: `shader.c` translates on first use and the compiler thread compiles. A draw whose shader isn't ready is
   skipped ("waiting for shader") and drawn once it is.
5. Present: `vi` / `present_addr` shows the frame, then `frame_stats()` and the profiler run.

### GPU concepts that cause most bugs
- **Textures and render targets share guest addresses.** `tex_from_tic()` finds the texture for a TIC entry. If a
  render target (RT) exists at that address, the GPU copy is used instead of guest memory. Arrays, cubemaps and mip
  chains that the game renders level by level into separate RTs are assembled by `layered_from_rts()`
  (`gpu: ... assembled from its render targets` in the log). Missing mips are box-generated (`lvl_gen`).
- **Compute image writes (SUST)** bind a TIC; `img_level()` picks the mip from TIC word 7. Env
  `SWR_NO_IMG_LEVEL=1` writes everything to mip 0; `SWR_IMG_LEVEL_2D_ONLY=1` does that only for cubemaps and arrays.
- **Constant buffers** are uploaded into a persistent ring (`upload_cbufs_ring`). Reads past the bound size must
  return 0 (zero tail), or shaders read leftovers from other draws.
- **Shaders with jumps** run as `while(true){ switch(pc){...} }` with a loop guard (`loop_limit=` in the `.ini`,
  default 16384). A shader that hits the guard returns zeros and costs seconds per frame on small GPUs.
- **Intel on Windows**: "driver exclusive mode" (the GL thread and compiler take turns inside the driver). The Intel
  driver crashes or hangs when two threads are inside it.

---

## 4. Diagnostics users send

| File | Where | What to look for |
| --- | --- | --- |
| `<Game>.log` | game folder | The first lines (runtime version, GPU, driver checks). `warning: 6 s without a new image` blocks with the GPU thread, GL thread, compile thread and **GPU progress** (which pass the GPU didn't finish, with its shaders). `gpu:` lines about assembled textures, depth copies, failed shaders |
| `threads.txt` | game folder | Written every 15 s. Every guest thread's state, plus the GPU/GL/compile thread lines and GPU progress. A stuck game thread waiting on a mutex/condvar/event points to the blocked subsystem |
| `performance.txt` | game folder | Every 5 s: FPS, CPU, GPU thread breakdown, **GPU time of one frame** per render target / compute shader, blocking GL calls. Shows where frame time goes |
| `captures/traces/N/` | game folder, after **F5** | One frame, fully listed (section 5) |
| `captures/rt_*.ppm`, `screenshot_*.ppm` | after F5 | The render targets and the presented image |

Press **F5** for a trace of the next frame, **F6** to record on Windows, **F7** for a full-resolution PNG, or
**F8** to cycle fast-forward on OpenGL and **F10** to go back to 1x. **F1** opens the in-game settings menu (Controls, Hotkeys and
Graphics tabs), and **F11** toggles fullscreen. Those function keys are defaults: the Hotkeys tab rebinds them
(`settings_ui.c` `g_hk`, `[Hotkeys] key_*` in the ini), and the backends turn their key codes into `HK_*` and run
`hk_action()`.

Useful `.ini` options (the game's `.ini` lists them all with comments): `shadows`, `resolution`, `loop_limit`,
`driver_exclusive`, `shader_thread`, `shader_process`, `memory_gb`, `log=2` (verbose), `diag=1`.

Environment switches (`SWR_*`, set before starting the game) turn individual fixes off to bisect a regression. The
ones used most: `SWR_NO_IMG_LEVEL`, `SWR_IMG_LEVEL_2D_ONLY`, `SWR_NO_CUBE_MIPGEN`, `SWR_NO_UBO_RING`, `SWR_NO_GLQ`,
`SWR_SYNC_SHADERS`, `SWR_NO_GPU_PROF`, `SWR_NO_GPU_WATCH`, `SWR_LAYDBG`, `SWR_RTDBG`, `SWR_DUMP_SHADERS`,
`SWR_CS_SYNC`. `grep -n 'getenv("SWR_' runtime/*.c` lists all of them with the code they change.

---

### Keeping test artifacts small

Run `tools/dev/run.ps1` without `-ShotList` for input, performance and log checks. For a visual
check, request a few milestones with `-ShotList '36,70'`. For minigames, choose
practice, active play and results when each phase needs evidence.

Automated F7 schedules and `burst.flag` share a limit of 12 captures per launch
(`SWR_TEST_SHOT_LIMIT`). Set it to 0 to disable them or raise it for a targeted frame-by-frame
reproduction. Explicit F7 presses and `-ShotList` still work. `SWR_TRACE_EVERY` defaults to
one trace when enabled. Specify a larger maximum only for a problem that needs repeated traces.

#### Sharing replay binaries

Keep one immutable binary snapshot per build you still need to replay. A replay can use hard links to
that snapshot's executable and code DLL when both directories are on the same NTFS volume.
Create a new snapshot directory for a rebuild so existing replays continue to use their original binaries.
Avoid linking to a working executable or DLL that a build might overwrite.

Keep a separate working save for every replay because the game autosaves. Logs, settings, and
the hints file also belong to the individual replay. For a cold-load test, give the replay its own
empty shader cache. Restore the original start point by preparing a fresh replay from its named checkpoint.

The save-library helper can stage hard links from a prepared build snapshot. It accepts the
`Jamboree` and `Recomp` executable, code DLL, and configuration names and stages matching replay
paths. Pass `-CheckpointLibrary` when a linked checkout reads checkpoints from a shared save library.
The working save and the replay output stay in the checkout's own `_work` folder.

```powershell
$replay = tools/dev/prepare-replay.ps1 -Checkpoint raceway-turn-02 -RuntimeDir $snapshot -ShareBinaries
```

After an isolated replay closes normally, save its current autosave under a new checkpoint name.
Use the same `-CheckpointLibrary` for capture and staging when sharing fixtures across checkouts.
The command copies both save files and records their SHA-256 checksums. Stage the checkpoint
and verify what it resumes before relying on it for a follow-up test. The autosave may be
earlier than the final scene you saw.

```powershell
tools/dev/capture-checkpoint.ps1 -GameDir $replay -Checkpoint raceway-late-turn-10
```

When a background replay reaches an unscripted prompt, target its exact replay directory from
a second PowerShell session. Wait for any scheduled inputs or captures at that prompt before
sending new ones. The screenshot command returns the completed source PNG in the replay's
capture folder. Move the needed evidence before running replay cleanup.

```powershell
tools/dev/replay-control.ps1 -GameDir $replay -Shot
tools/dev/replay-control.ps1 -GameDir $replay -Keys '0x0D+0x08' -HoldMs 1500
tools/dev/replay-control.ps1 -GameDir $replay -Close
```

Add `-Wait` to `-Close` before capturing a checkpoint or starting another replay.
The command waits up to ten seconds for the game process chain to exit and checks
the replay log for a normal shutdown.

Once a dated replay is complete, keep the small set of evidence needed for review and record the
result in the port notes. Move selected screenshots into the evidence folder to avoid storing them twice.
Preview and clear generated artifacts by replay name. The script
keeps logs and saves, including text traces within the capture directory. It clears an isolated
NVIDIA driver cache in the replay's `nvcache` folder, the Vulkan shader cache and dumps in
`Jamboree_nvn/cache`, and the replay's `astc_cache` texture pack. The Vulkan translator log stays with the replay.
Pass `-Binaries` when the replay's copied executable and code DLL can be removed too. Prepare a fresh replay from
the original checkpoint. For other isolated copies under `_work`, supply their directory with
`-GameDir` instead of a dated replay name.

```powershell
tools/dev/finish-replay.ps1 -Replay minigame-bay-20261127-001232143
tools/dev/finish-replay.ps1 -Replay minigame-bay-20261127-001232143 -Binaries -Apply
```

### End-of-iteration scratch cleanup

Keep a list of the scratch folders used in the current iteration. Before closing it out:

1. Record the results in the roadmap and local handoff. Save the relevant logs, measurements, checkpoints,
   and the smallest set of captures that shows the result. Identify any shader or pipeline cache planned for reuse.
2. Preview completed replays with `tools/dev/finish-replay.ps1 -GameDir <isolated-game-dir>` or `-Replay <name>`.
   Review the list, then repeat with `-Apply`. Add `-Binaries` in both calls if the replay's runtime is expendable.
3. Review this iteration's packaging and build folders and any older scratch folders used in the batch. Clear
   temporary build output and duplicate extracted packages after checking the retained ZIP or the means to rebuild
   them. Preserve the evidence, saves and checkpoints from completed playtests. Clear superseded caches only after
   checking which ones the handoff calls for.
4. Record what was cleared and why any large artifact was kept. A hard-linked DLL may show up under several
   paths, so the preview's file sizes can exceed the amount of disk space recovered.

Keep this pass inside the branch checkout's `_work` folder. Check resolved paths before moving or removing
directories. The branch playtest install and shared save library are outside this cleanup scope.

### Board-load timing

Compare completed replays with the same settings, save, input sequence and equivalent cache conditions.
Set `SWR_TRACE_PRESENTS=1` for the same build on OpenGL and native Vulkan, then use the exact archive
from the log:

```powershell
deps/python/python.exe tools/dev/measure-vk-replay.py --host-presents --archive /Archive/bd~bd04.nx.bea _work/opengl _work/vulkan
```

The host trace measures when the graphics API returns from a successful presentation call. It uses the
same clock as the archive log, whose timestamps are rounded to 10 ms. Check the captured gameplay to
confirm what actually rendered. Record entry and later gameplay separately, and flag a run if the
renderer skipped scene draws. The timestamps describe presentation calls and leave display latency
and the first playable frame to separate checks.

Add `--largest-gaps 3` to report the start and end of the longest pauses on the log clock. Look
for slow-frame diagnostics near those timestamps. When a scene transitions to results or another
mode, `--end-before` requires a later RomFS cue and rejects a sample that reaches it.

The NVIDIA benchmark used seconds 0–8 and 11–18 after the Raceway board archive opened,
seconds 0–8 after the Minigame Bay archive, and seconds 26–35 after the Lumber Tumble archive,
before the win jingle. For Party Plaza, leave the Balloon map and confirm the character is
on foot by Guide Toad during the sample. When first-use pauses delay a menu, cue the next inputs
from the scene load and verify the selected activity before collecting timings. Capture outside
the measurement window.

For the legacy Vulkan guest-pacing trace, leave off `--host-presents`:

```powershell
deps/python/python.exe tools/dev/measure-vk-replay.py --archive /Archive/bd~bd04.nx.bea _work/control _work/candidate
```

The report aligns present timestamps to the log using shared frame numbers and measures the 20 seconds
after the first matching archive open by default. Use `--seconds` to change the duration for all supplied
replays. Use `--offset 10 --seconds 10` to compare seconds 10 through 20 after the same archive opens.
Compare the longest gap, gaps over 50 ms, and median and 95th-percentile frame times. Check that
every replay reached the intended gameplay landmark as well. Include the cache condition when recording
the results.

Run a separate replay with `SWR_LOAD_TIMING=1` and match the route and cache seeds used for the performance
run. The Vulkan slow-frame line labeled `outside replay` reports time accumulated since the previous frame
sample in memory-pool add/remove, submission setup and commit, frame upkeep, and present handoff. Other
threads may contribute, so these are sampled operation totals. Do not sum them as a complete frame breakdown.

Search for `load timing:` to find RomFS reads and lock waits of at least 25 ms and individual NVN pool
initializations of at least 5 ms. NVN pool initialization includes some of the Vulkan pool work. Shorter
operations can accumulate without appearing in those individual logs.

Use `SWR_GUEST_TIMING=1` on a diagnostic replay to trace gaps of at least 50 ms between the same thread's
NVN present calls. The `guest timing:` line shows host CPU time for that thread and elapsed time in NVN,
guest sleep, synchronization, service requests and other guest syscalls. Host CPU time includes work
inside those calls. Nested calls are charged to the outer call. Other threads can work during the interval,
so use these totals to follow the presenting thread and compare the same route with diagnostics off for
end-to-end measurements.

For a closer look at board entry, set `SWR_GUEST_FOCUS` to a path substring such as
`/Archive/bd~bd04.nx.bea` and replay from an extracted RomFS. The first matching file read opens a
three-second window. `guest focus wait:` reports the longest actual kernel wait of at least 1 ms from
each traced main-thread call, its caller and the thread that woke it, when available. The result is the
return value of the whole call. A zero waker ID indicates a timeout or a wake without a guest thread.
On Windows the same trigger writes `load-samples.tsv` beside the executable. It samples the main
thread from 0.8 to 2.3 seconds after the file read. Join samples to the slow frame by time and symbolize
the module-relative offsets with the binaries from that replay. Use diagnostics-off runs for player timings.

## 5. Reading an F5 trace

Background F5 traces retain the draw log, shader files and constant-buffer data. Image dumps
are off by default in background mode. Set `SWR_TRACE_IMAGES=1` for a targeted pixel comparison
or an offline replay that needs texture images. Foreground F5 keeps its image dumps by default.

`captures/traces/1/trace.txt` lists every operation of one frame in order:
- `#N CLEAR ...`: clears (target address, color, depth, layer).
- `#N DRAW vs=<hash> fs=<hash> ...`: then its render targets (`rt0 <addr> WxH fmt`), depth (`z ...`), blend state,
  every texture (`fs texK: ... tic fmt ... addr=... -> RT #n` or `-> tex #n`), every constant buffer
  (values and the offset of its bytes in `cbdata.bin`), and `result rt0: dNNNN.ppm`.
- `COMPUTE <hash> grid ... buffers ...`: a dispatch. The `image K: <addr> ... mip M (tic levels a..b)` lines just
  **before** a COMPUTE line belong to that dispatch.
- `DMA`, `BLIT2D`: copies.
- At the end: `tex #n` for every texture used. Cubemaps and arrays list the **mean and max of every mip**, and shadow
  arrays list min/mean/max **per layer**. A black or NaN level shows up there.

Files next to it:
- `dNNNN.ppm`: the result of draw N, at reduced size, **color on the left, alpha on the right**.
- `sh_<hash>_vs.glsl` / `_fs.glsl` / `cs_<hash>.glsl`: the translated shaders. `.bin`: the Maxwell code.
- `texNNN_<addr>_WxH_f<fmt>[_rt].ppm`: thumbnails of the textures.
- `cbdata.bin`: the bytes of every constant buffer the trace lists.

### 5.1 Finding where an image goes wrong
1. Make a contact sheet: `montage -label '%f' d04*.ppm -tile 6x -geometry 320x90+2+2 sheet.png`.
2. Find the first draw whose result looks wrong, and read its entry in `trace.txt`.
3. Check its inputs: the textures it samples (`-> RT #n`), and which earlier draw or compute wrote them (search for
   that address).
4. Check the shader: the GLSL of its `fs=` hash. The G-buffer flags, the constants it reads, and its loops.

### 5.2 Constants
`fs cbN @addr bound=... data=cbdata.bin+OFF (SIZE bytes)` â†’ read with Python
`struct.unpack_from('<4f', data, OFF + 16*index)` to get `cbN.d[index]`.

### 5.3 Comparing two runs
Take a trace with the fix and one with it switched off (an `SWR_*` switch), and compare the same draw number:
results (`convert dNNNN.ppm -format '%[fx:mean]' info:` on each half), texture mips at the end of the trace, and
constants.

### 5.4 Replaying a draw offline (no game needed)
`tools/dev/replay.c` draws one captured fullscreen pass with Mesa's software renderer, so you can change inputs and
see what the shader does:

```sh
gcc -O1 -o replay tools/dev/replay.c -lEGL -lGL -lm
# the shader: replace binding=113 (render scale UBO) with binding=80, llvmpipe has fewer UBO slots
sed 's/binding=113/binding=80/' captures/traces/1/sh_<fs>_fs.glsl > fs.glsl
EGL_PLATFORM=surfaceless ./replay fs.glsl captures/traces/1/sh_<vs>_vs.glsl captures/traces/1/cbdata.bin config.txt out.ppm
```

`config.txt`, one line per input (the bindings come from the GLSL: textures 32+K for fs `texK`, UBO bindings from
the `layout(std140, binding=...)` lines):

```
size 320 180
ubo 21 681b0 1c00                       # binding, offset in cbdata.bin, size (hex)
ubof 80 1 1 1 1                         # a UBO with one vec4
ssbo 8                                  # an empty storage buffer
tex2d 32 captures/traces/1/tex167_..._rt.ppm   # a texture from a trace thumbnail
texcube 39 c 0.5 0.5 0.5 1              # a constant cubemap (CUBE_MIP0ONLY=1: only mip 0 filled)
texcubearr 38 c 0.5 0.5 0.5 1
tex2darr 42 c 1 1 1 1
```

It prints the mean/max of the output. Changing one input at a time shows which one the result depends on: that is
how the Frontiers lighting was traced to the sky cubemap.

---

## 6. Open bugs (status at the time of this package)

### Sonic Frontiers (Linux, AMD RX 470): world lighting black
- The G-buffer is correct. The deferred lighting pass (`fs=1b0fb8fff1cc3963`, around draw #456) outputs black
  except emissive objects. In the build without the cubemap mip fix, it outputs nearly white, and the final image
  looks washed out and blue.
- An offline replay shows that pass's output scales directly with the sky cubemap `5ff960000` (128x128, 7 mips,
  sampled as `tex7` with `textureLod`). With only mip 0 filled, the result is fully black.
- Compute shaders build the cubemap mips (`7bdab8afd8b212db` writes mip 0 of a probe cube, `755f7a0611293bb6`
  writes mips 1-6 in one dispatch, `48c3e0b42e09bacf` prefilters). The image-level fix now writes each mip where the
  TIC says. Find out why the result is black: check the mip means at the end of an F5 trace, with and without
  `SWR_IMG_LEVEL_2D_ONLY=1`.
- Also check: the shadow cascades (`5f0580000` + n*0x400000, array assembled from 4 depth RTs; per-layer min/max at
  the end of the trace), and whether the cubemap's sampled TIC has a base level different from 0.
- Reference: Sky Sanctuary should be bright and green with sharp sun shadows.

### Super Mario Odyssey and Tomodachi Life on Intel HD Gen11 (Windows): freeze when 3D starts
- When the 3D scene starts, the frame never completes on the GPU (GL thread stuck in the driver > 12 s, audio keeps
  playing). Tomodachi measured about 6 s of GPU time in one pass on its 3D map.
- Leading theory: a shader runs into the loop guard on every pixel. That can come from garbage constants read past
  a buffer's end (the zero-tail fix for indexed reads is in), or from a translation bug.
- What to ask for: the log and `threads.txt` from the current build. Its GPU watchdog prints the unfinished pass and
  its shaders. Also a run with `loop_limit=2048` in the game's `.ini`: if the freeze goes away, a shader is looping.
  Fix that shader's translation or data.

### Official GBA emulator (NSO): fixed
SubmitGpfifo fences are waited on by the GPU thread, and new channels start with color masks enabled. It shows the
Game Boy Advance menu now.

---

## 7. How code, comments and text are written

Everything in the project should read like one person wrote it. New code that looks generated stands out right away
next to the old code, so match what is already there.

### 7.1 Code
- **Plain C (C99 with GNU extensions)** in the runtime and **Python 3** in the recompiler. No C++ except where a
  library needs it (`lsfg_spvc.cpp`, `bcn/`).
- **Dense layout, like the surrounding code.** Short functions on one line, several statements per line when they
  belong together, braces on the same line, no blank lines inside functions:
  ```c
  static u32 hkey(u64 gva){ return (u32)((gva>>8)^(gva>>20))&(TEXH-1); }
  if(!t || t->target!=GL_TEXTURE_2D) return 0;
  u32 lw=t->w>>l, lh=t->h>>l; if(!lw) lw=1; if(!lh) lh=1;
  ```
- **Types:** `u8 u16 u32 u64 i32 i64`. GL names are `GLuint`, `GLenum` and so on.
- **Names:** lowercase with underscores, short and specific (`tex_from_tic`, `bl_level_size`, `cs_cb_read`). Globals
  start with `g_`, counters for the stats with `st_`. Locals can be one or two letters when their use is obvious
  (`t` texture, `r` registers, `c` context, `w`/`h` sizes).
- **Logging:** `LOG(...)` for facts the user's log needs, limited with a static counter so it can't flood:
  ```c
  { static int said; if(said<4){ said++; LOG("gpu: compute readback in flight for 4 s, letting %d held fence write(s) go\n",n); } }
  ```
  Log lines start with the subsystem (`gpu:`, `audio:`, `nvdrv:`) and say what happened in plain words.
- **Switches:** a new behavior that could break something gets an `SWR_NO_...` environment switch to turn it off,
  read once into a static.
- **No new dependencies**, no new files for small things, no abstraction layers, no defensive checks for cases that
  can't happen, no dead code left behind. Change only what the fix needs.
- **Every new file** starts with the three-line MZ Labs header (copy it from any `runtime/*.c`).

### 7.2 Comments
- **Lowercase, short, in English**, written like notes from the person who debugged it. A comment says **why** the
  code does something, or what broke without it, usually naming the game:
  ```c
  /* reads past the bound size give 0 on hw. the ring had an older upload there: tomodachi's mii shaders read past
     a small bound buffer and got leftovers from other draws */
  /* glGen*: object names don't need the GL thread's answer right away. I grab 256 at a time, so making textures and
     buffers mid frame doesn't drain the queue every time */
  ```
- First person ("I", "we") is fine. Contractions are fine.
- **No comments that repeat the code** (`/* increment the counter */`), no section-by-section narration, no
  "Note:", "IMPORTANT:", "TODO: consider", no emoji, no banners other than the existing
  `/* ============================================================ name */` ones.
- **Don't describe history in the code** ("this was changed to...", "previously..."). Comments describe the code as
  it is. History goes in `docs/CHANGELOG.txt`.
- **No bug IDs or chat references** ("as discussed", "per the user's request", "fix #3").

### 7.3 Changelog, release notes and messages (the humanizer rules)
The changelog, Discord announcements and anything the user publishes have to sound like a person wrote them. Before
handing text over, check it for these AI patterns and rewrite them out:

1. **No em dashes (â€”) or en dashes (â€“).** Use a period, comma, colon or parentheses.
2. **No inflated words:** crucial, pivotal, vital, robust, seamless, comprehensive, leverage, delve, enhance,
   foster, showcase, underscore, testament, landscape, tapestry, vibrant, groundbreaking, game-changer, elevate.
3. **No sales tone** ("boasts", "stunning", "breathtaking", "a major step forward", "exciting times ahead").
4. **No "not just X, it's Y"** or "not only... but also" constructions, and no forced groups of three.
5. **No "-ing" add-ons that fake depth** ("..., ensuring smooth gameplay", "..., highlighting the progress").
6. **Plain verbs:** "is", "has", "fixes", not "serves as", "stands as", "features".
7. **No filler or hedging:** "in order to" â†’ "to"; cut "it's important to note that", "basically", "could
   potentially".
8. **No chatbot leftovers:** "I hope this helps", "Let me know if...", "Great question", "Here's a...".
9. **No bold mini-headings in lists** ("**Performance:** improved..."), no emoji bullets, no Title Case Headings.
10. **No vague endings** ("the future looks bright"). End on the last concrete fact.
11. **Straight quotes** ("), not curly ones.
12. **Concrete over general:** name the game, the symptom and the GPU ("Odyssey froze on its first 3D frame on Intel
    HD"), not "improved stability on some hardware".

Changelog entries follow the existing style: one fact per line or short paragraph, past symptom then what changed:
```
Intel on Windows: Tomodachi Life froze a few seconds after it started using compute shaders. The GL thread checked
the compute fences without the driver lock while the compile thread was inside the driver. It takes the lock now.
```

Discord and Threads posts are in English, short, in the user's voice: what's new, what's fixed, what still doesn't
work. If the user gives a sample of their own writing, match its tone, sentence length and punctuation over these
rules.

---

## 8. Working method

1. Reproduce from the user's files: log first, then `threads.txt` / `performance.txt`, then the F5 trace.
2. Find the first wrong thing (first wrong draw, first stalled thread, first slow pass) and its inputs.
3. Prove the cause: an `SWR_*` switch, a replay, or a trace comparison. Say what is proven and what is a guess.
4. Fix it in `runtime/`, build all four runtimes (section 2), add a line to `docs/CHANGELOG.txt`.
5. Send the user the runtime to copy over the game's executable, with exactly what to test and what to send back.
