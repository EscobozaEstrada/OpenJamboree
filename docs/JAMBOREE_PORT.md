# Super Mario Party Jamboree (Switch 1, v1.1.0, title 0100965017338000): PC port notes

Working log and spec for the static recompilation of Jamboree with Switch2Recomp 0.4.1 (MZ Labs).
The runtime source in `runtime/` is patched here; every change is in git (`git log` in this folder).

## 1. Status

Last updated 2026-12-16. Keep this table current with every change (see `AGENTS.md`).

| Area | State |
| --- | --- |
| Boot, loading screen | works |
| White screen freeze after the loading screen | **fixed** (bug 1) |
| Intro movie (bq_op.mp4, H.264 via NVDEC → OpenH264) | 60 FPS source, ~3 min 16 s, unskippable on first boot (same as console). See bug 24 for measured playback. |
| Title screen ("Press L+R") | renders, music plays (SM_BGM_TITLE) |
| Title screen load | **fixed** (bug 3): no stall, balloon characters no longer black |
| Pressing L+R at the title | **fixed** (bug 4): save is created, player-count screen, Party Plaza hub |
| Experimental Vulkan renderer | Title and Offline Data backdrops render. Roll 'em Raceway reached turns 1, 5 and 10 from checkpoints. Lumber Tumble reached Free Play results from a fresh development setup profile. F7 captures the source image. The Raceway development setup profile drew the turn-five item balloons with its prepared cache. Galleria, Raceway turn five and Lumber Tumble through results reported zero Vulkan validation errors on RTX 4060 Ti. See bugs 36–55 and `docs/PLAN_NATIVE_GPU.md` |
| Vulkan longer board routes | Raceway completed a new 10-turn party with save restores at turns two and nine. It reached detailed results, awarded Party Points and unlocked Pro Rules. Goomba Lagoon returned from its first minigame to a playable turn two at High Tide. See the board sweep in section 9. |
| Vulkan first-visit scenery | The optional Wiggler and Goomba Lagoon profiles restored early turn-one terrain and water. The shared shader preparation drew the minigame picker backdrop in Raceway, Goomba Lagoon and Mega Wiggler's Tree Party. Raceway preparation also drew the coin award scenery (bug 40). |
| Vulkan first-visit pacing | On RTX 4060 Ti, a local pipeline list cut the longest Raceway entry pause from 4.13 seconds to 1.03 seconds. The optional setup-compiled cache also removed pipeline work from that frame. Texture preparation still paused entry in both runs. See bugs 54 and 64. |
| Vulkan performance comparison | The shared trace now covers Raceway, Minigame Bay, Lumber Tumble and Party Plaza on RTX 4060 Ti. Fresh pipeline caches still produced several-second pauses on entry to Raceway and Minigame Bay. Both renderers drew the Party Plaza fountains and paving at the same on-foot prompt. See bugs 49, 51 and 64. |
| Vulkan whole-pipeline creation | The optional draw pipeline worker shortened the longest Galleria entry gap in both launch orders on RTX 4060 Ti. The repeat gained 43 ms, and the recorder still waited 422 ms for compiler jobs across the entry window. See bugs 54 and 60. |
| Vulkan shader preparation | Windows can optionally prepare shader modules and descriptor set layouts from registered keys before first use. See bug 54. |
| Vulkan ASTC pack | The optional RAM snapshot expands compact opaque levels directly into BC3 blocks. Entries appended during play still read from disk. See bug 47. |
| Vulkan graphics pipeline libraries | The optional path now keeps each pipeline with its matching layout during background preparation. Normal preview play uses whole pipelines. See bugs 54 and 58. |
| Saves | `bqSaveData`, `bqSaveData2` written to `<name>_data/save/user/`; intro skippable (+) once a save exists |
| Windows Vulkan preview package | First Play prepares the shared shaders and five route profiles when Vulkan is selected. Clean recompilation, upgrade and Undo passed on RTX 4060 Ti. Graphics settings can switch to OpenGL after a Vulkan startup failure. |
| Menus | player count, character select (3D preview), Party Plaza hub (walk, talk, Toad's tutorial), balloon tour and mode list (`menu01.nro`), party rules, opponent/board setup |
| Party Plaza flyover | repaired blocky paving and reduced harsh water highlights on Windows OpenGL (bug 27) |
| First-hover character previews | improved, limited by the driver (bug 28): with both shader caches empty, each new character's preview waits for its own 0.8 s program and appears after about 1 s. Passing through several characters no longer queues their programs behind each other. With the runtime cache filled, previews appear within about 0.3 s. Revisits are immediate |
| Boards | all seven load and play their first turn (section 9). Mega Wiggler's Tree Party (`bd01.nro`) plays further: intro, dice/items/board menu, HUD, CPU turns, minigame and back, autosave, 55-60 FPS. Full 10-turn parties not played through yet |
| Minigames | **107 of 112** played from practice to the results in Minigame Bay (section 10); the other 5 are locked on the test save. Sandwiched also played inside a party, back to the board |
| Fast-forward | The owner confirmed fast-forward works on the updated OpenGL runtime. Heavy scenes in the opening fell short of the targets |
| Motion minigames (25) | **fixed** (bug 19): play as one Joy-Con with F9; right stick tilts, O shakes. Feel still to be checked by the owner (M10) |
| New party | works: party rules tutorial (scroll with the D-pad), board and settings, turn order, first turn, autosave |
| Pause menu on the board | works (Resume, exit to the balloon or plaza with its confirmation) |
| Load hitches | OpenGL texture preparation is faster (bug 26). On NVIDIA, cold shader compiles no longer stall the OpenGL thread (bug 29). The older 2.7-7.2 s first-entry gaps on other boards (section 9) need a recheck. Individual compressed 2D upload timings can now be logged on the OpenGL queue |
| Raceway first load | **fixed on the tested NVIDIA driver** (bug 29): with both shader caches empty, the longest frame gap fell from 4.2 s to 0.56-0.57 s and the board is complete about 5 s after entry instead of 11 s. The ground can still be black for about 1 s while its programs compile. The board looks unchanged with warm caches |
| Save dates | **fixed** (bug 6): parties were dated 12/31/1969 |
| Incomplete game data | **reported** (bug 31): a romfs missing the game's top-level entries is named at startup and in the closing message instead of a bare svcBreak |
| Mode list backdrop | not reproduced: the gray panel seen there is the game's own Offline Data dialog |
| Reading the user's dump in place | works (`game_dump=`), nothing copied |
| Start screen, setup from a `.nsp`/`.xci`, Recomp Launcher | `OpenJamboree.exe` (start screen: Play, Settings, Game files, Tools) and `recomplauncher.json` build the game from the player's own `.nsp`/`.xci` and `prod.keys`, or an unpacked folder (section 5). The start screen updates itself in place (Update, Undo). Windows release package only so far; Linux packaging and a real Recomp Launcher install are still to do |
| Dialog boxes, text bubbles, dice counters | **fixed** (bug 7): they were clipped away. Coin change popups ("-5" when buying at the shop) show too |
| Characters missing (Mario in character select and on the board) | **fixed** with bug 7: all previews render |
| Title movie / attract cutscene choppy | **fixed** (bug 8): the video texture now updates every decoded picture |
| Board spaces | **fixed** (bugs 9 and 10): the spaces along the paths show, near and far |
| Results star graph | **fixed** (bug 17) |
| Minigame Bay sea | **fixed** (bug 18): no more black stripes |
| Input | Windows reads Xbox and Switch Pro Controllers through SDL3, with XInput fallback. Local multiplayer is done: each controller is its own player (bug 36, owner-confirmed with real controllers, M20): the first is player 1 (with the keyboard), the next player 2, up to 8; `multi_controller=0` makes every controller player 1 again. A confirms Dice Block, X opens Look Around, and Y opens Board. `pad_buttons=1` forces Switch positions. F9 switches to one Joy-Con mode |
| Button prompts | Windows OpenGL follows the active controller for the shared face-button glyphs and balloon destination icons (bugs 11 and 22) |
| Minigame select background | worked around (bug 12): the board shows behind the list instead of black; the real cause is open |
| Esc | no longer quits on a tap: hold it 1.5 s (the title bar says so) |
| Audio | audren mixer runs (DSP-ADPCM voices, BFSTM streams); a stalled output device no longer freezes the game (bug 20). Not checked by ear |
| Background test evidence | Explicit milestone screenshots, bounded automatic captures, and cleanup for finished replays (bug 23) |
| In-game settings (F1) | **F1** opens one settings menu, drawn by the renderer inside the game window on Windows and Linux. It reopens on the tab used last, and Q/E, Tab, L/R or a click switch tabs. Controls: right stick from the mouse or IJKL, mouse direction and sensitivity (Windows), smooth audio slowdown, and the key list. Graphics: resolution scale (25-400%), dynamic resolution and its lowest scale, texture filtering, shadows, the FPS limit (30, 60, 90, 120 or unlimited) and an FPS counter. Changes apply immediately and are saved to the `.ini`. Scales that don't fit in free video memory are refused. The owner confirmed the in-game Graphics panel (M14, M16). The Controls tab needs a check (M17), and Linux has only been compile-checked |
| Local Windows playtest builds | `tools/dev/playtest-build.ps1` installs a successful build when the game is closed and stages it while the game is running |
| Owner checks | M1-M10, M12, M13, M15, M17 and M18 pending. The owner confirmed M11 on the updated runtime and M20 (several controllers) (section 7) |

Fastest path to a board with a save (keys): + skips the intro, Q+E at the title, A through the plaza, then in the
balloon pick Mario Party; ~2.5 min from launch. With `tools/dev/run.ps1`: `-Keys` = `12:0x0D@500,22:0x51+0x45@500,
26:0x51+0x45@500`, then `0x20` (A) every 3 s from 34 to 100 s, `104:0x28,108:0x5A,114:0x5A`, then A every 4 s.
With a party in progress the menus are shorter: A every 3 s from 34 s resumes it (board at ~70 s) and keeps playing
turns and minigames. Don't send + (Enter) on the board: it opens the pause menu. The path depends on the save, so
check screenshots rather than trusting a fixed schedule.

Keyboard (runtime defaults): arrows = D-pad, WASD = left stick, X/Space = A, Z = B, C = X, V = Y, Q = L, E = R,
1 = ZL, 3 = ZR, Enter = +, Backspace = -. The title needs L+R = **Q+E together**.

## 2. Bugs

### Bug 1: white screen after the loading screen (fixed)
- Symptom: loading screen, then white window forever. Log: `6 s without a new image`, GL thread stuck in
  `glCompressedTexSubImage*`, compile thread stuck "loading a cached shader".
- Evidence: an external stack dump (`_work/stackdump.c`) showed one NVIDIA driver thread deep in recursion (its GLSL
  compiler) while every other GL thread waited on the driver's global SRW lock. Compiling each dumped shader alone
  (`_work/glcompile.c`) found two fragment shaders (`5e9b4b7872bf24a6`, `dccc83b42d9056a8`) that never finish (> 20 s).
- Cause: they use an indirect branch (`BRX`, a switch jump table). The translator finds the table through the `LDC`
  that loads it, but looked only 8 instructions back. Jamboree loads it ~30 instructions earlier, so the translator
  made every instruction a `case` of a `while(true){switch(pc)}` loop (1211 cases), which NVIDIA can't structure.
- Fix (`runtime/shader.c`, `brx_targets2`): search up to 64 instructions back, stop at another write of the
  register or at control flow. 1211 → 23 cases, compiles in ms, the intro plays.

### Bug 2: dropped bindless texture fetch in the board vertex shader `e79ac5262cbfd67d` (fixed)
- `TEX.B (untracked handle)`: the handle comes from `IADD r19 = RZ + c[11][0x140]`; the tracker only followed RZ.
- Fix (`runtime/shader.c`, `track_src`): `IADD`/`LOP` (cbuf form) with RZ and no negate/invert is the cbuf value.
  Untranslated instruction count in the log went from 2 to 0.

### Bug 3: ~70 s freeze when the title screen loads, shader `1f72046c692943ee` (fixed)
- Same shape as bug 1 (1163 switch cases; NVIDIA works ~70 s then fails with "too many instructions", so that
  effect is also missing). Its three `BRX` all have their `LDC` close by.
- First cause found: the "another write of the register" check read bits 0-7 as a destination on every opcode. On
  `ISETP/FSETP` those bits are two predicates (P1 + PT reads as r15, the table register). Fixed.
- Second cause (from the new `shader: BRX at N: ...` log line): a predicated `BRA` between the `LDC` and the `BRX`
  stopped the search. The switch's `LDC` dominates its `BRX`, so only another write of the register stops it now.
- Result: no stall, no compile failure, and the title's balloon characters (drawn with that shader, black before)
  render correctly.

### Bug 4: pressing L+R at the title aborts the game (fixed)
- Log: `svcBreak` from `nn::diag::detail::AbortImpl(Result)` called by
  `bq::flag::GameFlagModule::On(GameFlag, bool, PlayerID)` at `0x81e0ccc`, because
  `bq::save::SaveDataMgr::FindPreselectedUserSaveData()` returned null (slot flag at `+0xE6C0` unset): the game never
  mounted a save (no `EnsureSaveData`, no fsp-srv 51).
- Chain, found with the new `SWR_TRACE_DYN` (below): `boot.nro` calls `bq::AccountMgrModule::EntryAppBootAccount`,
  which takes the uid stored at `nn::bezel::AccountModule` impl `+0` and asks the save manager to load it
  (`0x8245e90`). That needs `AccountModule::IsAccountValid(uid)`; the stored uid was **zero**, so it failed, the slot
  flag was cleared and nothing was mounted.
- Why zero: `AccountModule` init (`0x878e3e0`) first calls `nn::account::PopOpenUsers` (acc:u0 131
  `ListOpenContextStoredUsers`). Only if that returns nobody does it call `OpenPreselectedUser` and store that uid.
  The runtime answered 131 with the user, which on a console only happens when another application stored an open
  user before jumping to this one. The game took the "relaunched" path and never stored a boot account.
- Fix (`runtime/svc_core.c`): cmd 131 returns an all-zero list, as on a normal launch. `SWR_OPEN_CONTEXT_USER=1`
  brings the old answer back in case another game needs it.
- Result: `EnsureSaveData` + `OpenSaveDataFileSystem` at boot, `bqSaveData`/`bqSaveData2` written to
  `<name>_data/save/user/`. L+R loads `menu00.nro`: "How many people will play on this system?", then the Party
  Plaza hub with Mario walking. With a save, the intro shows "−/+ Skip" and + skips it.

### Bug 5: ~40 s freeze when boarding the Party Plaza balloon (fixed)
- `menu01.nro` loads, then no new image for ~40 s; GL thread inside the driver, compile thread on one shader.
- Log: `shader: BRX at 389: no LDC of r12 found before it` and `BRX at 328: no LDC of r9 ...`. With
  `SWR_BRX_DUMP=1` (lists the 64 instructions before such a BRX) neither register is written in those 64: the table
  loads are even further back than on the boards.
- Fix (`runtime/shader.c`): the search runs back to the start of the program (it still stops at another write of the
  register or at BRX/CAL/RET/JMP). No BRX warnings left, no freeze; the balloon tour plays straight through.

### Bug 6: saved parties dated 12/31/1969 (fixed)
- The party list (Mario Party, Offline Data) showed `12/31/1969` for a party saved that day: Unix time 0 shown in a
  US time zone.
- `SWR_TRACE_TIME=1`: the game never asks the time service for the clock; it maps the time shared memory (`time:u`
  cmd 20) and the SDK reads clocks from it. `SWR_TRACE_FN=a6bd2d0` (`GetStandardUserSystemClockCurrentTimespec`, called
  by libc `time()`) returned success with a zero timespec.
- `SharedMemoryClient::CalculateSystemClockCurrentTimespec` reads the 17.0+ `ContinuousAdjustmentTimePoint` at
  shared memory 0xD0: `{u32 counter; pad; 2 x 0x38}`, each `{clock_offset, multiplier, shift, SystemClockContext}`,
  and fails with 52340 unless the context's steady clock id (+0x28) matches the user clock's. The runtime wrote the
  entries 0x48 apart with the id at +0x20, so the check always failed and `time()` gave 0.
- Fix (`runtime/svc_core.c`, `time_shm_update`): 0x38 entries, id at +0x28, the rest zero (no adjustment). `time()`
  now returns the PC's time. Checked: a party started after the fix is listed as 11/24/2026 (its save called
  `StandardUserSystemClock::GetCurrentTime`, which returned the PC time). The game stamps the date when a party is
  created, so parties started before the fix keep 12/31/1969.

### Bug 7: dialog boxes, text, dice counters and some characters invisible (fixed)
- Reported from a playthrough: no text when Toad talks in the plaza or at a shop, no remaining-spaces number while
  walking, no coin change popup, Mario invisible in character select and on the board.
- F5 trace of the plaza with Toad talking: the dialog's draws are all there (window, 50-glyph text draw, choices),
  each with `result rt0: (no change)`. No scissor, no stencil, depth test off, alpha 1. Their vertices come out at
  clip z -0.003 (layout projection `cb3 d[2].w = -0.003024`), with the depth mode zero-to-one.
- `SET_VIEWPORT_CLIP_CONTROL` (method 0x1138, register 0x44E) was ignored. Its `GEOMETRY_CLIP` field decides
  near/far clipping: only PASSTHRU, FRUSTUM_XYZ_CLIP and FRUSTUM_Z_CLIP clip in z; the reset value 0 (WZERO_CLIP),
  which Jamboree leaves set, clamps depth. GL clipped the whole UI layer at z < 0.
- Fix (`runtime/gpu_gl.c`, `apply_state`): `GL_DEPTH_CLAMP` unless GEOMETRY_CLIP is 1, 3 or 5 (yuzu's
  `depth_clamp_disabled`), with the register in the state signature. `SWR_NO_DEPTH_CLAMP=1` turns it off.
- Checked: Toad's plaza dialog ("Climb aboard the Hot-Air Balloon...") and choices, the Item Shop bubble, Toad's
  "not enough coins" message, dice counters over the players, and Mario, Luigi, Daisy, Waluigi, Toadette and Toad in
  character select all render. Title, menus and the board are unchanged otherwise.

### Bug 8: title movie and attract cutscene at ~10-20 FPS (fixed)
- The movie decodes at 60 pictures a second (`video: N NVDEC jobs`), but the VIC writes each picture into guest
  memory on the CPU, and the texture over it was only re-checked on the texture cache's schedule (every 4-20 frames).
- Fix (`runtime/host1x.c`, `runtime/gpu_gl.c`): the VIC reports each output picture (`gpu_note_ext_write`); a texture
  over it is checked again on its next use. A 7 s recording of the cutscene went from 224 to 288 distinct frames,
  and the gaps of 3-4 frames between pictures are gone.

### Bug 9: board spaces missing, part 1 (target-less draws)
- Each board frame starts with two draws that have no color or depth target and no fragment shader: vertex shaders
  (`9fe02e952fb8622e`, 62 vertices; `3247054149f32e6f`, 3 vertices) that write storage buffers (an `atomicAdd`
  counter, then 0xB4 bytes of arguments the next GPFIFO entry feeds to a draw macro). The runtime dropped every
  target-less draw (`DRAW SKIPPED: no target`).
- Fixes: such draws now run with `GL_RASTERIZER_DISCARD` (`SWR_NO_SIDE_DRAWS=1` drops them like before), and a draw
  held back for instance merging is flushed before a GPFIFO entry is read, so reading the entry waits for the draw's
  storage writes (`SWR_NO_ENTRY_FLUSH=1` turns that off).
- Result: the space under the current player and some nearby ones render; most of the path's spaces still don't.
  Ruled out: depth bias (no draw uses it), EQUAL-after-prepass depth mismatch (forcing LEQUAL changed nothing), the
  buffer caches (`SWR_VB_FULLCHECK=1`, `SWR_NO_SSBO_CACHE=1`), zero-length vertex streams, occlusion queries (the
  runtime always reports visible). The rest was bug 10.

### Bug 10: most board spaces missing (flow instructions ignored their condition codes)
- Evidence: the target-less pass `9fe02e952fb8622e` is GPU culling, one vertex per board object (80 byte records):
  frustum test, then a distance bucket 0..2, an `atomicAdd` on that bucket's counter (`532b7d100`, 3 words) and the
  record copied into a per-bucket instance list (`53351b700`, 128 slots per bucket). `3247054149f32e6f` then copies
  the counters into 9 indirect draw commands at `532b7d200` (3 meshes x 3 buckets, `count, instances, first, base
  vertex, base instance`); the draw macro reads them and the space shaders (e.g. `b5973422978f2692`) take their
  matrix from slot `gl_InstanceID + base instance` (NVN keeps the base instance in `c0[0x644]`). In a trace the
  counters were `(0, 2, 42)` but every bucket 2 command had 0 instances: most spaces were in bucket 2.
- Cause: the copy loop ends with `ISET.CC RZ, R0 >= N` then `@!P0 EXIT CC.NE` (exit only when all N are done). The
  translator ignored the condition code test of flow instructions and the `.CC` of `ISET`, so the EXIT always ran and
  the last bucket's count was never written. Found with `_work/sdis.py` (a listing from the translator's opcode table).
- Fix (`shader.c`): BRA/EXIT/BRK/CONT/SYNC/KIL/RET test their condition code (`cc_test_expr`, the same flow-test
  table yuzu uses, overflow taken as clear); a flow instruction with a test no longer counts as unconditional (stack
  resolution, dead code, structured if/else); `ISET.CC` and `FSET.CC` set the Z and S flags. Translated shaders are
  cached by their GLSL, so the old ones are rebuilt by themselves.
- Result: the spaces along the paths render, near and far, at 60 FPS.

### Bug 11: button prompts showed the Switch positions with an Xbox pad
- Symptom (playtest): with `pad_buttons=0` (Xbox A = A) the "View Board" and dice prompts showed the four-dot icon
  with the Switch position lit, so they pointed at the wrong Xbox button.
- Evidence: the prompts are characters of the picture fonts `Parts.lyt/Font/bqfont_{small,middle,large}_extension.ffnt`
  (in `romfs/Archive/font~font.nx.bea`, zstd). Each has one BC7 sheet (512x1024, 512x1024, 1024x1024 x2 layers) with
  cells (cw+1)x(ch+1) apart from (1,1), rows stored bottom-up. Glyphs 6-9 are the A/B/X/Y letter buttons, glyphs 2-5
  the diamond with the right (A), left (Y), top (X), bottom (B) button lit; the same order in all three sizes. The
  playtest screenshot's "View Board" icon has the left dot lit (Switch Y).
- Fix (`gpu_gl.c`, `k_icon_sheets`): the three sheets are recognised at texture creation by a sampled hash of their
  guest memory, uploaded decoded (BC7 -> RGBA8 on the CPU, as the BCn fallback already does) and, while the pad is
  mapped by label, cells 2<->5 and 3<->4 are swapped (right<->bottom, left<->top), which is where Xbox A/B/X/Y sit.
  The letter icons already match by label. `pad_buttons=1` keeps the original sheet; a change re-uploads it. Nothing
  of the game's art is added or shipped, the cells are only moved. `SWR_NO_ICON_SWAP=1` turns it off.
- Initial result: the graphics followed the original Switch button assignments. Bug 22 updates the board
  assignments and handles the balloon selector's separate confirm icon. Approach credit:
  mkw-recomp / SavageWindRecomp redraw their games' icon sheets on upload (MIT); this port only moves cells.

### Bug 12: minigame select background black (workaround)
- Symptom (playtest): the "4-Player Minigame" roulette showed on black instead of the blurred board, most of the time.
- Evidence: `SWR_TRACE_ON_FILE=SM_BGM_BD00_MGSEL_ROLL@1200` traced the screen. The background is draw
  `vs bc44ac40d42fc49d / fs 58ee2bd91d125591` sampling a 960x540 R11G11B10F snapshot RT, which held black.
  `SWR_PROBE_FS=974265260d1f959e` showed the copy of the board view (`513010000`, 1152x648) into the snapshot was
  correct (99% non-black). `SWR_WATCH_RT=960x540` then showed the sequence for the new snapshot RT in one frame, all
  on channel 20: created, cleared, copied, **cleared again** (full surface, colour 0, render enable override on).
  Earlier snapshots for other menus get one clear before the copy and are fine.
- Cause: not found yet. The second clear is what the command stream says; why the console keeps the copy (or does
  the copy later) is open. Candidates: CPU-side capture logic that depends on GPU fence/semaphore timing.
- Workaround (`gpu_gl.c`, clear path): a colour clear of an RT whose last write in the same frame was the snapshot
  copy shader is skipped (`SWR_KEEP_DRAWN_FS=<fs>` picks the shader, `0` turns it off). With it the board shows
  behind "Bonus Minigame!", the roulette list and the result banner.

### Bug 13: the background test runner could close a live game (fixed)
- The runner stopped every process named `Recomp` before launch, including an existing play session. It also
  stopped its own process forcibly at the time limit, bypassing runtime shutdown.
- The runner now refuses to start if Recomp is active. It requests a normal exit at the end and force-stops only
  its test instance if the request fails or the instance is still running after five seconds. `-GameDir` lets
  repeat tests use a separate save and configuration while reading the dump in place.
- During the round 3 replay, a second invocation was rejected and the first test kept running. At the time limit,
  the test process handled the close request and exited with code 0.

### Bug 14: Waluigi's initial character preview can distort (fixed)
- With Waluigi already highlighted on entry, large triangles obscure the preview across multiple frames. It
  also occurs with a warmed shader cache and with `SWR_VB_FULLCHECK=1`. Moving right to Yoshi and back to Waluigi
  restored the preview in the traced run.
- The F5 captures show the distortion in the 1232x440 preview render target, before compositing. It is visible
  after draw 31 and grows after draw 33. Both frames use vertex shader `c97c90f30af7f047`, fragment shader
  `f21a173c54461431` and the same vertex attribute formats.
- Reproduced on initial selection with `SWR_CS_SYNC=1`, `SWR_NO_UBO_RING=1` and `SWR_NO_GLQ=1` in separate
  background runs. Reselecting Waluigi restored the preview in each run.
- Paired mesh captures had identical index data for draws 31 through 33. The only differing vertex stream was
  draw 33 slot 13, a 44-byte-stride buffer at `5bef3e600`. On initial selection, 288 of the 369 referenced
  vertices had a finite position component with magnitude over one million, and 5 had a non-finite position
  component. After reselection, all referenced positions were finite and their component magnitudes were below 3.
- The GPU write log recorded three writes to that range on reselection through `cs_apply`, the shared GPU
  buffer readback path. It recorded no overlapping writes before the distorted draw. The three writes came
  from draws using vertex shaders `9d08ac149b01f6cc` and `3ef66eed5c63a8a4` with the empty fragment shader.
- With `SWR_SYNC_SHADERS=1`, all three writes ran on first entry and the preview rendered correctly. While
  shaders were pending on the default asynchronous path, those one-time draws could be skipped. The renderer
  now uses its existing bounded shader wait for draws that write storage buffers, even when they have render targets.
- Verified correct first-entry Waluigi previews in background tests with an empty runtime shader cache and a
  warmed cache. Three shader compiler threads were active in both runs. The rebuilt runtime also resumed a
  Roll 'em Raceway save and reached the turn 1 dice menu in a background replay.

### Bug 15: cached shader jobs looked unfinished in compile traces (fixed)
- Board-load triage needs to distinguish driver time spent loading a binary from time spent compiling source.
  `SWR_CMP_LOG=1` labeled all cache attempts as binary work and omitted the completion line on cache hits.
- The shader worker now identifies cache attempts and logs completion times for successful binary loads and
  source compiles. This fixes the diagnostic output used to correlate worker jobs with presentation gaps.
- The rebuilt runtime reported both completion types during the background board tests.

### Bug 16: first-visit character switching can freeze on NVIDIA OpenGL (fixed on the tested Windows driver)
- The original roster replay recorded a 1.33 s frame gap as three source shader jobs completed. Clearing only
  the runtime shader cache did not reproduce it. Appending a diagnostic comment to those three GLSL sources
  forced a driver cache miss and reproduced a 1.23 s gap with no required-draw wait over 20 ms in that window.
- One in-process worker still produced a 1.09 s gap. Its trace put 756 ms into linking the fragment shader
  (`c47f8e986c9e72e5`); the two vertex links took about 260 and 211 ms. The render context was held up during
  compilation in another context of the same process.
- The existing helper process isolated the compilation from rendering, but routing every job to it caused
  multi-second pauses before the roster. Windows NVIDIA auto mode now queues separable shaders of 48 KiB
  or more for the helper when their draws can be skipped while compiling. The first compiler worker stays
  available for the regular queue. Explicit `shader_process=0` or `1` still selects in-process or full helper mode.
- Superseded by bug 29: every skippable compile now goes to a helper, with more helpers and a rescue path for
  required draws. Full helper mode still sends required compiles to the helper too.
- In a forced-cache-miss background replay, all three shaders compiled in the helper. The same switching
  sequence stayed below 50 ms per frame gap even while the fragment shader took 856 ms. Waluigi's initial
  preview rendered correctly and the title-to-roster replay peaked at 166 ms.
- A clean build with an empty runtime shader cache rendered the initial Waluigi preview and resumed a
  Roll 'em Raceway save through active turn 1 play.

### Esc quit the game on a stray press
- Esc now has to be held 1.5 s (the window title shows "Hold Esc to quit" while it is down). Closing the window and
  Alt+F4 work as before.

### Recompiling with the hints file: slower, not adopted
- Rebuilding `Recomp_code.dll` with `Recomp.hints` (109 addresses) took the board from 60 to ~42 FPS with the GPU
  thread ~25% busy (CPU bound), and fixed nothing visible. The previous DLL stays.

### Controller: Xbox A acted as Switch B
- The XInput mapping was by position (Xbox B = Switch A), so the confirm button was on the right and Xbox A went back.
  New `[Controls] pad_buttons`: 0 (default) maps by label (Xbox A = A confirms), 1 restores the Switch positions.
  Jamboree's four-dot prompts are position glyphs; with `pad_buttons=0` they are swapped to the Xbox positions (bug 11).

### Bug 17: the results star graph had no lines (fixed)
- Owner-confirmed in the 2026-11-26 Roll 'em Raceway playthrough: the Star Graph (finale and results) showed axes
  and grid but no line for any player. Reproduced every time from a turn-10 save (`raceway-finale` in the local save
  library), about 7 minutes of background play to the results.
- F5 trace: four draws, one per player, `vs=c3378efdaffd03aa fs=df003795311b14d2`, 14 vertices, topology 11 (line
  strip with adjacency), and `result rt0: (no change)`. The vertex data was right (one point per turn). The fragment
  shader draws an anti-aliased stroke from flat segment ends and a per-pixel position, which only a geometry shader
  supplies, and stage 4 (geometry, `cfg=41`) was enabled.
- The geometry shader (`6fc84d3a1da6997a`, lines adjacency in, triangle strip out) had three untranslated
  instructions: `VMAD`, `VSETP`, `ISBERD`. They turn the input vertex number 0..3 into a vertex handle. Once they
  were translated, the attribute loads still read vertex 0: `ALD Rd, a[Ra + off], Rv` takes the vertex in `Rv`
  (bits 39-46), and the translator took `Ra` (bits 8-15, RZ here). Every vertex of every segment was vertex 0, so the
  strokes had no area.
- Fix (`shader.c`): `VMAD` and `VSETP` (byte/half selects, signedness, the `.shr7`/`.shr15` scale; fields from
  envytools `gm107.c`), `ISBERD` default mode passes its source through, and a geometry shader `ALD` uses `Rv` as the
  vertex (falls back to `Ra` when `Rv` is RZ, the old behaviour). The shader cache is keyed by the translated source,
  so stale programs aren't reused.
- Result: the graph draws its four lines (flat at 0 stars, then the bonus star step at turn 10). No other
  untranslated instruction was left among the 709 shaders that run used.
- The December 14 Vulkan replay reached the Raceway winner announcement and the results Star
  Graph. The horizontal histories and final bonus-star steps were visible on RTX 4060 Ti.
- A first guess (the provoking vertex, register `0x5A1`) was ruled out: the game sets it to "last", GL's default.

### Bug 18: black horizontal stripes across the sea at Minigame Bay (fixed)
- Found in the 2026-11-26 minigame review: on the Free Play pier and the minigame list, the open sea behind the pier
  was banded with black rows, denser towards the horizon. The beach view of the same visit was clean.
- F5 trace: the bands appear at draw `vs=01f78bc6b3571c2b fs=5c4e5aab06012d80` (the sea surface) on the 1152x648
  scene target. Its slot 0 is the bound depth buffer (`501400000`) read through TIC format `0x0e` (G24R8) with the R
  component UINT and the swizzle taking R: the stencil, as an integer. The shader does `texelFetch`, tests
  `value & 0x80` and discards where it's set (stencil bit 7 masks the pier and characters out of the water).
- Cause: GL returns the depth from a depth-stencil texture unless `DEPTH_STENCIL_TEXTURE_MODE` is `STENCIL_INDEX`,
  and the translator declared a float sampler. The shader tested bit 7 of the depth's float bits, which flips with
  distance: black rows wherever the bit was set.
- Fix (`gpu_gl.c`): a depth-stencil texture read through a TIC whose first swizzle source is a UINT component is a
  stencil read. The fragment shader key marks that slot as an integer texture (`usampler2D`), and the bind uses a
  texture view of the depth texture with `DEPTH_STENCIL_TEXTURE_MODE = STENCIL_INDEX` (kept per texture, nearest
  filtering). `SWR_NO_STENCIL_VIEW=1` turns it off.
- Result: the sea renders clean on the pier and behind the minigame list. The log notes the first stencil views
  (`gpu: depth-stencil ... read as stencil`).

### Bug 19: motion minigames could not be started (fixed)
- Found in the 2026-11-26 Minigame Bay sweep: Tilt-a-Golf, Night Lights, Hammer It Home, Twist and Sort, Shuttle
  Scuttle, Tiny Triathlon and Pickax Dash (the second row of the "All" list) answer Play with "Use one Joy-Con to play
  motion minigames. Change controller settings?". Yes and No both returned to the minigame card.
- Evidence: the runtime reported controller 1 as a Pro Controller only, with a six-axis sensor fixed at rest, and
  answered the controller applet with "1 player, controller 1" without changing anything. The game calls
  `ShowControllerSupport` from one place (`87f4e94`) with the same arguments (1..1 players, single mode and dual both
  allowed) at boot, on menu changes and on Yes, so the call can't tell that a motion minigame wants a Joy-Con.
  `SWR_TRACE_FN` on the `nn::hid` six-axis functions showed the game takes handles for Handheld and JoyRight at boot
  and reads both every frame through `GetSixAxisSensorStates`.
- Fix (`svc_hid.c`, `kernel.c`, `backend_win32.c`): a single Joy-Con mode for controller 1. It reports style JoyRight,
  device type right Joy-Con, single assignment, the right-connected attribute, its own button LIFO and six-axis LIFO,
  and `IsSixAxisSensorAtRest` false. The six-axis state follows the right stick (orientation matrix, gravity,
  angular velocity and angle, 1/60 s steps), and the right stick button adds a shake. The handheld sensor gets the
  same motion. Turned on by F9 or `single_joycon=1`, by `SWR_SINGLE_JOYCON=1`, by `SetNpadJoyAssignmentModeSingle`
  on controller 1, or when the game allows only single Joy-Con styles; `SetNpadJoyAssignmentModeDual` and F9 turn
  it off. `SWR_NO_SINGLE_JOYCON=1` disables it.
- Two things the first try got wrong, kept here: switching on every applet call that allowed single mode left the
  title screen waiting for L+R (a right Joy-Con has none: SL/SR now stand in). Pushing the handheld sensor twice per
  sample (at rest, then moving, same sampling number) froze the game at boot; it gets one entry per sample now.
- Result: after switching to one Joy-Con, Tilt-a-Golf starts without the prompt. A drops the ball, the right stick tilts the board and the
  ball rolls. Menus and an ordinary minigame (Lumber Tumble) work in this mode with the normal keys.

### Bug 20: the game froze when the audio device stopped taking sound (fixed)
- Found in the 2026-11-26 minigame sweep: during Blame It on the Crane, about 86 minutes into the session, the frame
  rate fell from 60 to 17 and 8 FPS and then stopped. The log's hang report: "the GPU finished everything sent to
  it (the stop is on the CPU side)"; the main thread waited on a light event that thread 86 signals, and thread 86
  waited on the sound system. A native stack dump (`_work/stackdump.exe` + `resolve.py`) of the frozen process showed
  the game's audio thread in `swr_audio_submit_at` (from `audren_update`), sleeping until the output queue had room,
  and the output worker in `host_write`, waiting for the waveOut device to hand back a buffer.
- Cause: the Windows audio device stopped consuming buffers (the likely trigger is the audio endpoint going away
  with no one at the PC, such as a monitor with HDMI/DP audio going to sleep). Both waits had no limit, so the
  device's stall stopped the audio thread and with it the whole game.
- Fix (`audio.c`): a buffer the device holds 250 ms gets `waveOutReset`; still held 500 ms in, or 200 ms of write
  errors, closes the device and opens the default one again. With no device, audio is dropped and a new one is tried
  every 2 s. The game's side waits at most 100 ms without progress, then drops the rest of that packet. Each step
  logs an `audio:` warning.
- Result: `SWR_AUDIO_STALL_AT=50` (pauses the device after 50 s, a stand-in for a dead endpoint) logs "stopped
  taking buffers, reset" 0.3 s later and the game stays at 60 FPS. The old code waits forever at that point.

### Bug 21. The installed runtime still used the old hotkeys (resolved)

- The owner reported that fast-forward did not engage and heard lower-pitched audio after trying the keys.
  The log identified a November 25 build, recorded screenshots from F8, and showed smooth recording starting
  during the session. No speed changes were logged.
- The branch had the new shortcuts, but the prior background tests used rebuilt executables in isolated replay
  folders. The installed game still launched the older runtime. Its F7 shortcut could start smooth recording,
  which can slow the game clock and live audio when the host falls behind.
- Rebuilt and installed the branch runtime with a rollback copy. Verified the installed executable in an isolated
  background replay. F8 logged 2x, 4x and 1x in order, and F7 saved two full-resolution captures.

### Build fixes (the source as shipped didn't build with the bundled GCC 16)
- `plat.c`: missing `#include <math.h>`; `svc_core.c`: `ipc_warn_once` used before its declaration.
- `plat.c`: prebuilt `vp9/win/libvpx.a` calls `_setjmp`, which the UCRT import library no longer exports; a jump shim
  to `__intrinsic_setjmp`.
- The GCC from `Install.bat` had no C++ compiler (the runtime needs it for `bcn/*.cpp`): `tools/get_deps.py gxx` now adds
  conda-forge `gxx_impl_win-64 16.2.0` (sha256-checked) to `deps/gcc/`. This belongs in `tools/get_deps.py`.
- The rebuilt runtime is ~5 MB; the shipped one was ~20 MB because it also had the optional `renderer=vulkan/eden`
  libraries, whose prebuilt archives aren't in this package. `renderer=opengl` (default) is what's used.

### Bug 22: Xbox board shortcuts and balloon destination prompts

- The owner's board turn menu highlighted X for Dice Block and B for Look Around. A and X both opened the
  dice. The balloon destination highlighted the right button even though Xbox A confirmed the selection.
- The board turn menu registers an X shortcut for Dice Block in addition to the usual A selection.
  It registers B for Look Around and Y for Board. Dice Block and Look Around use localized text with inline
  face-button glyphs. The balloon selector uses standalone 64×64 BC4 and BC5 masks for its normal and
  highlighted confirm icons.
- The Windows runtime removes the extra dice shortcut and registers guest X for Look Around for either layout.
  It patches the leading glyph in a copy of each resolved label, preserving the localized text. The hooks
  target the v1.1.0 main and shared board module build IDs. OpenGL rotates the identified balloon masks on
  upload so the bottom dot is filled in both states for Xbox. The Nintendo layout uses the stock texture
  positions. Keeping the guest shortcuts and glyph codes consistent lets the prompt positions update
  during a turn when switching controllers. `pad_buttons=1` forces Switch positions.
- The Windows backend uses SDL3 gamepad types and recent button or deliberate stick activity to select
  the active pad. A board replay and native SDL3 startup are separate from a physical USB/Bluetooth test.
  If an input remapper exposes a Switch pad only as a virtual Xbox controller, the game sees the Xbox layout.

### Bug 23: completed test runs accumulated too much evidence

- The owner found 7,064 images in one Minigame Bay replay. That sweep captured a frame roughly every
  1.3 seconds. The original captures stayed on disk even after evidence was collected. Replay folders
  also kept shader caches and full copies of the locally built code DLL.
- The runner takes screenshots only at requested milestones. Automatic screenshot schedules share a
  per-launch budget. Background frame traces keep draw data and omit images by default.
- Use `tools/dev/finish-replay.ps1` to review and clear captures, caches and optional binary copies from
  a completed replay. The original checkpoints, run saves and logs stay available.
- The save-library replay helper supports sharing binaries from one immutable build snapshot. Each
  replay still gets its own working save, configuration and hints.
- A background validation run wrote one draw trace with zero images. A three-image automated budget
  held with both schedulers enabled, and an explicit F7 request still produced a separate screenshot.
  Opting in to F5 images restored the trace previews.

### Bug 24: uneven playback during Kamek's opening island flyover

- The reported forest scene is in the opening 1920×1080, 60 FPS H.264 movie. The isolated background
  replay reached the same scene. It presented below 60 FPS even with a warm shader cache.
- The CPU emulates VIC by converting each decoded NV12 picture to RGBA before upload. On x86-64,
  the converter now handles eight pixels at a time with SSE2. A byte comparison against the scalar
  path passed for both channel orders and widths from 1 to 1920.
- Across six five-second samples ending about 27–52 seconds after launch, background OpenGL playback
  averaged 53.9 FPS before the change and 58.5 FPS afterward on the same machine with a warm cache.

### Bug 25: intermittent freeze entering Look Around

- The owner's image shows Look Around active on Mega Wiggler's Tree Party, turn 2. The available
  foreground log ended normally and did not contain a matching crash, so the cause is open.
- An isolated Windows OpenGL replay on the same turn opened Look Around, moved the cursor and
  returned to the turn menu repeatedly. The game closed normally. The intermittent stall remains open.

### Bug 26: texture preparation during board entry

- A cold-cache replay selected the first slot of the `galleria-opening` checkpoint. It opened
  Roll 'em Raceway (`bd04`) and recorded a 668 ms
  gap between frames. The GPU thread spent 297 ms on texture work in that frame. That timing includes
  more than untile work, so the full frame is tracked separately from the CPU routine.
- The OpenGL runtime now checks the bounds of a complete GOB row segment run once and copies four
  fixed-size segments per group. Partial groups and truncated sources still use the per-segment checks.
  Tightly packed 2D levels now use one CPU staging allocation and avoid a second copy before upload.
- A standalone comparison matched the previous untile routine byte for byte in 4,000 cases covering
  both GOB layouts, depth slices, odd widths and truncated sources. On the test PC, the median of five
  trials of 500 repeats on one 2 MiB level dropped from 87.7 ms to 49.5 ms.
- In one matched cold-cache pair, the longest frame gap in the 20 seconds after the board archive
  opened fell from 668 ms to 622 ms. Both runs had six gaps over 50 ms. Texture work in the slowest
  frame was 297 ms before and 316 ms after, so the pair does not isolate a board-wide speedup.
- The earlier timing script matched `bd04`. The Galleria party is in the fourth slot of the
  checkpoint's Offline Data menu and opens `bd05`. Use the archive opened on each run to
  identify the board when comparing timings.
- In the original Galleria run, the watchdog sampled a compressed 2D upload, about 32 MB of queued
  GL calls and 14 held guest fence writes. Its 2.4 s timing was for the whole GL batch. The readback
  timeout released the held writes about 3.2 seconds before the next frame, leaving part of the stall
  unexplained. The opt-in trace times each completed compressed 2D upload on the GL thread. It records the
  dimensions, mip level, format and byte count so the delay can be matched to the surrounding frame.

### Bug 27: blocky paving and bright fountain reflections in the Party Plaza flyover

- Reproduced the dark blocks across the paving in the first-visit overview and during the approach to
  balloon departure, on Windows OpenGL with an RTX 4060 Ti. The user's console reference shows regular
  paving and less intense fountain highlights.
- Decode-to-RGBA mode, disabling anisotropic filtering, and forcing shadow comparison to pass all
  left the paving pattern visible. The trace showed a 2048 × 2048 RGBA16F render target sampled through
  a 12-level lighting atlas. Clamping that atlas alone to level 0 restored the paving and lawn shading.
- Pixel readbacks matched the copied source render targets exactly at each checked level. The game builds
  the lower levels with corner-origin, bilinear Fermi 2D blits. For the 2:1 copies it passes `(1,1)` as the
  first sample. OpenGL expects source rectangle edges, so passing `(1,1)` directly shifted the sampling
  footprint one texel on each axis. Each mip was used as the next source, so the
  shift accumulated down the chain. [NVIDIA Fermi 2D sample-mode fields](https://github.com/NVIDIA/open-gpu-kernel-modules/blob/main/src/common/sdk/nvidia/inc/class/cl902d.h).
- The GPU blit now converts the corner-origin position to integer rectangle edges by subtracting the whole
  texels in half a sampling step. The trial reduced the mean error against a 2 × 2 average of the parent
  level to the scale of half-float rounding and restored the paving with lower levels enabled. Removed
  the plaza-specific mip clamp.
- A trial that clamped every cubemap to level 0 darkened the jets. The proper correction is in the Maxwell
  shader translator. `TEX.B` has separate bit positions for the LOD and immediate-offset fields. Reading
  the bound `TEX` positions made the bindless samples use implicit mip selection. The corrected decoder
  restores the encoded levels for the water shaders while leaving ordinary filtering enabled. Translating
  three traced plaza shaders restored 49 explicit LOD samples with zero unsupported instructions.
  [Maxwell texture instruction encoding](https://github.com/envytools/envytools/blob/master/envydis/gm107.c).
- The combined Windows OpenGL build displayed regular brick courses around the fountain in the first
  overhead dialogue and in the departure shot. The basin retained its ripples with less white glare, and
  the jets stayed visible through takeoff. A warm replay reached the island tour. The cold replay
  still recorded multi-second gaps while loading the island scene.

### Bug 28: character preview is blank on first hover (improved, driver-limited)

- On a fresh start, first hover over a character took about 700 ms to show the 3D model. The owner
  reported immediate previews on revisiting characters in the same session. The screenshot shows
  Boo's name and highlighted portrait with an empty 3D preview. The delay is the owner's estimate.
- The screenshot captures the menu update before the model appears. It has no matching input or
  frame timestamps, so whether presents continued through the wait is unknown. The NVIDIA shader
  helper was active in the available playtest log. Bug 16 established that source shader compiles
  could interrupt presents on an earlier runtime, but that fix did not measure time to a visible model.
- Replays on 2026-11-28 (RTX 4060 Ti, driver 610.88) sampled the character select every six presents
  (about 100 ms). Each character's preview needs two separable programs of its own.
- With an empty runtime shader cache but the machine's warm NVIDIA cache, helper compiles took 7-13 ms and
  previews appeared within one sample. The exception was Monty Mole, whose second program missed the driver cache
  and took 817 ms: its preview stayed blank for the whole 460 ms highlight.
- With both caches empty (the driver cache redirected to a new folder with `__GL_SHADER_DISK_CACHE_PATH`), the two
  programs took about 300-380 ms and 800-900 ms. Boo stayed blank for 1.36 s after its name appeared. Its jobs
  queued behind those of the three characters passed on the way, so it took longer than the 0.93 s for Spike, which
  was hovered on its own. The model appeared 0.5-0.6 s after its second program completed.
- The menu kept presenting at 60 FPS throughout. The largest frame gap in the hover window was 258 ms. The skipped
  draw counter (`waiting for shader`) rose by 370 while the previews were blank. The preview draws are skipped until
  their programs are ready. They are not drawn incorrectly, and the frame does not stall.
- Revisits to Boo, Spike, Bowser Jr. and Monty Mole showed the model in the first sample. The programs are kept in the
  runtime cache, so a later launch loads their binaries. The owner's 700 ms estimate matches a cold driver compile.
  The remaining questions are what follows the compile and why the game shows the model about half a second later.
- The half second was mostly queueing. In the old auto mode, each character's two programs waited behind those of
  the characters passed on the way. With the bug 29 change, they compile in parallel helpers. In a cold run the larger
  program still took 760-800 ms in the driver. The first frame drawn with it then stalled for 160-190 ms, and the model
  appeared on the next sample. Boo appeared after 0.97 s (was 1.36 s) and Spike after 0.93 s.
- With the runtime cache filled and the driver cache empty, binaries loaded in 6-9 ms. Each new preview's first
  draw still stalled the frame for 145-256 ms, and the model appeared within about 0.3 s of the highlight. That stall is
  inside the NVIDIA driver. A cold compile takes the same time in-process, and an in-process compile would stall
  every frame. The remaining first-ever delay is the driver's compile time, and later launches use the runtime cache.

### Bug 29: assets briefly black on first Raceway entry (fixed on the tested NVIDIA driver)

- On the first Roll 'em Raceway load, the owner saw multiple assets black for about a second and
  a substantial frame-rate drop. They did not see the same black assets on the volcano board.
  There is no capture of the bad Raceway frames. The board and session conditions remain open.
- In the owner playtest logs, `bd04` opened 113.60 s after launch. Frame gaps of 1,858 ms and 3,801 ms
  followed. The slowest frame recorded 1,753 ms of GPU-thread texture work and 1,626 ms of buffer work.
  These categories include work and waits on the runtime thread. They do not time individual driver calls.
- The count of draws skipped while shaders were compiling increased from 8,965 to 11,421 in the
  five-second sample spanning the end of the longest gap. Those counts identify a candidate for the black assets, but
  do not identify the affected draws or distinguish skipped draws from a texture or material problem.
  The earlier short, cold-shader-cache Raceway resumes (417-500 ms) did not capture the visual symptom.
- Reproduced on 2026-11-28 with a new party on Roll 'em Raceway (`bd04`), using a new background replay
  with empty runtime and NVIDIA driver caches (driver cache redirected with `__GL_SHADER_DISK_CACHE_PATH`).
  In the 20 s after the archive opened there were 38 frame gaps over 50 ms. They included gaps of 1,161 ms,
  2,382 ms, 4,242 ms (3,758 ms of GPU-thread texture work) and 732 ms. The board then appeared with the track surface, tire stacks, pit
  floor and crowd black for about 0.5 s (296.7-297.2 s). The track rendered at 297.2 s and the rest followed.
- 166 shader jobs completed in that window, 130 compiled in the game process and 36 in the helper.
  27 compressed 2D uploads took 20 ms or more, for a combined 5.1 s; the longest took 1,033 ms. Every slow
  upload finished in the same log tick as an in-process source compile. On NVIDIA, a compile in a worker
  context holds up driver calls on the GL thread (as in bug 16), so the upload queue stalls behind the compiles.
- With the machine's warm NVIDIA cache and an empty runtime cache, the same route had four gaps over 50 ms and a
  402 ms maximum. This is consistent with the earlier 417-500 ms Raceway resumes, which also ran with a warm driver cache.
- Full helper mode (`SWR_SHADER_PROC=1`) with both caches empty cut the longest gap to 872 ms, with five slow uploads
  and a 94 ms maximum. However, its three helper processes compiled the 188 programs more slowly. The screen was fully
  black for about 1.8 s and then 4.3 s, and the ground stayed black for another 2 s. It is not a fix as is.
- The owner's session (`bd04` at 113.60 s) recorded 2,456 more skipped draws waiting for shaders across the gap, so
  its runtime cache was also missing programs for that party. Their cache holds 82 of the 188 programs this replay compiled.
  The cause of the gap differs by run, so the volcano-board comparison and both launch orders have not been run yet.
- Fix (NVIDIA auto mode in `gpu_gl.c`): every source compile for a draw that can be skipped goes to a helper process,
  not only programs of 48 KiB or more. Each extra compiler thread feeds its own helper: six on 20 or more
  hardware threads, four on 16, three on 10 and two on 4. Up to nine compiler threads get shared contexts on NVIDIA,
  with three elsewhere. Programs requested by draws of six vertices or fewer (full-screen and post passes) go to a
  priority helper queue, so the image does not stay black behind a long queue. If a draw that cannot be skipped
  needs a program still queued for a helper, a second job compiles it at the front of the in-game queue. The first
  to finish is used. The background pack precompile also runs in the helpers. Compiles for required draws stay in the game.
- Results with both caches empty on the same route, measured over the 20 s after `bd04` opened:

  | Build | Longest gap | Slow uploads | Black frames |
  | --- | --- | --- | --- |
  | before | 4,242 ms | 27 (5.1 s, max 1,033 ms) | track, tires, crowd for ~0.5 s after the 4.2 s freeze |
  | all to helper, 3 helpers (`SWR_SHADER_PROC=1`) | 872 ms | 5 | fully black ~1.8 s and ~4.3 s |
  | skippable to helper, 4 helpers | 859 ms | 3 | fully black ~1 s and ~3 s (FIFO queue) |
  | + full-screen priority | 914 ms | 3 | ground ~1.3 s, tires as silhouettes ~2 s |
  | + 6 helpers, required-draw rescue (final) | 559-573 ms | 0-2 (max 66 ms) | ground ~1 s, one or two frames at a camera cut |

- The 860-910 ms gaps in the intermediate builds came from a required draw waiting for an 810 ms cold compile during
  the camera transition. The baseline had a 900 ms gap at the same point. With the rescue, the title screen's 3.6 s
  pause became a 453 ms gap. A required draw had waited out the 3 s limit for a shader queued behind the burst.
- With warm runtime and driver caches, the final build's Raceway entry had four gaps over 50 ms and a 393 ms maximum.
  The earlier build had 402 ms. All 188 programs loaded from the runtime cache.
- Precompiling the owner's 2,001-program pack with an empty driver cache, which happens after a driver update:
  the old build ran at 0.4-2.6 FPS for the whole 150 s test with a 4.6 s maximum gap and never finished. The fix
  stayed at 52-60 FPS and finished in 81 s.
- Each helper process uses about 130 MB and starts on its first job. After a cold board, six helpers add about 800 MB.
- Shader preloading across runtime updates: the runtime now also saves each shader's translation inputs in
  `shader_cache/shader_inputs_v1.bin`. Those inputs are the guest code, the stage, the attribute, texture and
  render-target masks, the GS vertex count, whether a GS is bound, and the constant-buffer words the translator
  read for jump tables. At startup the records are translated with the current runtime, about 270-300 ms for 600
  records at 2 ms a frame. Programs with no binary are precompiled in the helpers. This covers translator changes,
  which made the GLSL pack's keys useless.
- Test: one run on the cold route recorded 588 records (2.8 MB; the GLSL pack is 22 MB). A new replay with only that
  file and empty caches translated all 588 in 299 ms and had them compiled by 26 s. At Raceway entry all 186
  programs came from the binary cache, matching 100%. The board was correct from its first frame, with no black
  ground or silhouettes. With all caches warm, the 603 records all matched existing binaries and the entry peaked at 392 ms.
- Frame gaps on that first entry stayed at 0.8-1.1 s, similar to a fully cold entry. With NVIDIA's own cache empty,
  each binary load in the game process took 20-36 ms on average and up to 710 ms. With a warm driver cache the same
  loads took about 4 ms. Two attempts to warm that cost ahead of time were measured and dropped. Loading each binary
  once in the helper did not change the game's load times. Loading it once in the game during the background
  precompile did not either: the board-time loads still totaled 5.5 s.

### Bug 30: the FPS counter read 60 with the 30 FPS limit (fixed)

- Owner playtest: with the FPS limit at 30 the game visibly ran at 30 FPS, but the top-left counter stayed at 60.
- Cause: the counter counted game frames. The 30 FPS limit keeps the game at 60 steps a second and skips every
  other image, so the game frame count didn't change.
- Fix: the counter counts images put on the screen (window swaps), the same figure as "window swaps/s" in the
  log's performance line. Frame generation's extra images count too, since they reach the screen.
- Check (background test): the counter read 61, 30, 90, 64 and 96 FPS at the 60, 30, 90, 120 and unlimited limits.

### Bug 31: incomplete game data closed the game with only "svcBreak" (fixed, issue #32)

- Report (issue #32, v1.0.2 started from RecompLauncher): the game closed with code 1 after 7 s. The log tail shows
  the game open its romfs, read the header and the four tables at 0x50, 0x5c, 0xb0 and 0x6e4, then call
  `IApplicationFunctions` cmd 22 (SetTerminateResult) with 0x2a2 (2162-0001) and svcBreak.
- Cause: the romfs folder was not the game's whole data. The runtime builds the tables from the folder, so the
  offsets give its shape: dir hash 3 slots (2 folders), dir table 0x54 bytes (one subfolder, a 33-36 character
  name), file hash 397 slots (about 390-397 files). A complete copy has 24 folders and 1539 files. The game misses a
  file it needs and stops itself; nothing said why.
- Fix: `romfs_check` (`runtime/svc_fs.c`) checks the top-level entries every copy of a known game has (for
  Jamboree `Archive`, `movie`, `nro`, `stream`, `boot.nbinit`, `ac.nx.archiveconfig`). When any is missing, the log
  warns at startup with the folder and file counts, and the svcBreak closing message names what's missing and says
  to set the game up again. Complete data is unaffected; unknown games and `romfs.bin` images are not checked.
- Check (background tests): a romfs with only `Archive` and `nro` (junctions to the owner's dump) reproduced the
  report exactly (same reads, SetTerminateResult 0x2a2, svcBreak at 2 s) and closed with the new message listing
  `movie, stream, boot.nbinit, ac.nx.archiveconfig`. The complete dump loaded without the warning and ran 25 s.
### Bug 32: old RecompLauncher versions cut setup off after 5 minutes (fixed: setup says to update)

- Owner report and the owner's own install: RecompLauncher showed "That Copy Didn't Work: Its setup step took too
  long." The launcher was 0.90.0-beta.64. Its trail log and the install folder showed the dump unpacked, then the
  compile stopped at 96 of 554 objects about 5 minutes after the step started, and everything had gone into a
  folder literally named `{data}`.
- Cause (RecompLauncher source at its tags): up to beta.67 a setup step had a `timeout` that defaulted to 300 s
  (`profile.rs`, `lib.rs` `run_prepare`); beta.68 removed it (current docs: no limit, stopped only after an hour
  without output). `{data}` and `RECOMPLAUNCHER_DATA` came in beta.66, so beta.64-65 passed `--data={data}` as is.
  Our build takes 10-30 minutes, so those versions can't finish it. Current schemas reject a `timeout` key, so the
  manifest can't ask the old ones for longer.
- Fix: `prepare.py` stops at once with "This RecompLauncher (<version>) is too old to set up OpenJamboree ...
  Update RecompLauncher to 0.90.0-beta.68 or newer, then press Set Up again." For a literal `{data}` it stops before
  writing anything; for `RECOMPLAUNCHER_VERSION` below beta.68 it stops only when a full recompile is needed. The
  start screen's own builds (`OPENJAMBOREE_START_SCREEN=1`) are exempt.
- Checks: the version test over beta.64-70, 0.95.0-beta.1, 1.0.0, unreadable and missing versions. Runs of
  `prepare.py` imitating beta.64 (`--data={data}`, no version) and beta.67 each stopped in under a second with the
  message as the last line and wrote nothing; imitating beta.70 it went on to the recompile. The start screen builds.

### Bug 33: setup refused a copy only after unpacking it, without saying its version (improved, issue #34)

- Report (issue #34, game713, `.nsp`, Windows 10): "This copy has game code OpenJamboree does not support yet
  (exefs/main f474d60da145ba0b)". Its package said `0100965017338000 v0 Application, no update`, the same title and
  title version as the supported copy (display version 1.1.0, `exefs/main` 3d58c3215ca0e8e8). So it is either another
  build of the base game (Nintendo can replace a base game's code without changing its title version) or a modified
  copy; the message couldn't tell which, and the player had waited through the 5.3 GB unpack before seeing it.
- Change: `OpenJamboree info` also prints each game's display version (control.nacp) and the SHA-256 of its
  `exefs/main`, read from the package without unpacking. `prepare.py` refuses an unknown code at once from those, and
  every refusal names the version: "Your copy is version X of the game (code ...); OpenJamboree supports 1.1.0 only."
  followed by "Other versions are not supported yet ..." or, when it says 1.1.0 with other code, "it may be modified or
  damaged: dump it again". `extract` writes `control.nacp` beside `exefs/` and `romfs/`; for a folder,
  `control.nacp` or `control/control.nacp` in it is read.
- Checks: `info` on the owner's `.nsp` printed version 1.1.0 and code 3d58c321... in 1 s. With the supported list
  emptied, `prepare` refused that `.nsp` in 1 s with the new message and wrote nothing; with the real list it went on
  to unpack (with `control.nacp`, read back as 1.1.0) and recompile. The 1.0.0-style and unknown-version messages were
  checked as text.
- Open: which version game713's copy is. Asked on the issue; supporting another base build would need its code
  checked against the port's version-specific fixes.

### Bug 34: crash 3 s after start on AMD graphics (cause found in the compute readback; fix to be confirmed)

- Report (issue #32, game713's log): complete dump (24 folders, 1539 files, same `main` size), AMD Radeon RX 9070,
  driver 26.11.2, OpenGL 4.6. About 30 ms after a DMA copy at 2.88 s: `Crash at host pc=00007ffd28634047, access to
  000000000001001b`, no game thread and no game function, so it was on a runtime thread inside a DLL, most likely the
  AMD OpenGL driver. Their log also shows `shader_thread=0`. AMD graphics have never been tested here.
- Change: the crash report names the program file and offset (`in atio6axx.dll +...`), says whether it was a game
  or a runtime thread, and what the OpenGL thread was running (the queued call and the GPU thread's wait). A crash in
  a known graphics driver DLL tells the player "The game crashed inside the graphics driver (<dll>). Update the
  graphics driver ..." instead of only "invalid memory access". `SWR_CRASH_TEST=driver` reproduces one (section 4).
- Check (background, RTX 4060 Ti): `SWR_CRASH_TEST=driver` logged `in nvoglv64.dll +6f0a89, on a runtime thread`,
  `OpenGL thread: ... (glGetIntegerv)`, and the driver message.
- Open: the cause. Needs a log from this build on the AMD card, or AMD hardware to test on. Asked on the issue.
- Lead (2026-12-04): the address read, `0x1001b`, is tiny and odd, far from any memory the game or runtime has. That
  is what a driver does when a draw's vertex attribute or index read has no buffer behind it: it takes the offset
  into the buffer for a memory address. In `gpu_gl.c` that could happen if `buf_cached` gives back no buffer (it
  returns 0 when its staging copy can't grow) and the attribute is still set up, or if the buffer bound when an
  attribute is set isn't the one we made. Not confirmed: nothing showed it on NVIDIA.
- Guard (2026-12-04): a vertex attribute whose buffer couldn't be made is turned off (a constant 0,0,0,1) and an
  indexed draw without its index buffer is skipped, each logged (`gpu: vertex attribute N: no buffer could be made
  ...`). A check asks the driver which buffer is bound each time an attribute is set up and before each indexed draw,
  binds ours again if it differs and logs it (`gpu: vertex input check: ...`). Each check waits for the GL thread, so
  it runs only for the first 20000 checks and only on non-NVIDIA cards (`SWR_VA_CHECK`, section 4). Check
  (background, RTX 4060 Ti, `SWR_VA_CHECK=1`, 45 s through the intro, 11755 draws): no mismatch found and no
  attribute without a buffer; frame rate the same as with `SWR_VA_CHECK=0` in the same folder. If an AMD log shows
  either message, that's the cause; if AMD still crashes with neither, the cause is elsewhere.
- Second report (issue #32, pretoleane, 2026-12-05, a 1.0.3 log): AMD Radeon RX 7800 XT, Adrenalin 26.11.2,
  Windows 10, default settings (`shader_thread` on, so not that). The same crash: the same address `0x1001b` and the
  same instruction (host pc ending `...4047` in both logs), now reported as `in atio6axx.dll +714047, on a runtime
  thread` and `OpenGL thread: ... in a batch for 38 ms (call at runtime+acf00), the GPU thread waits on it for 38 ms
  (glGetBufferSubData)`. `runtime+acf00` in the 1.0.3 release runtime is `q_sync_ex`, the queued synchronous call, so
  the driver crashed inside `glGetBufferSubData`. "video driver messages: none": the driver reported nothing first.
- Which readback: three places call `glGetBufferSubData` (compute results in flight `cs_complete`, the pending
  compute results `cs_flush_pending`, texture reads `gl_teximage_n`). A background run that logged each one showed the
  first readback of the game is `cs_complete` (269312 bytes of compute results) at about 3 s, beside the same
  `dma: lin->lin ... remap=1(34444)` clear seen right before both AMD crashes. So the AMD driver crashes on the first
  read back of compute results, not on a draw; the vertex input guard above doesn't cover it.
- Fix (2026-12-05): every buffer readback goes through `gl_buf_read`. Outside NVIDIA it maps the buffer for reading
  (`glMapBufferRange`, `GL_MAP_READ_BIT`), copies the bytes and unmaps it, a different path in the driver;
  `glGetBufferSubData` stays the fallback if the map fails (logged) and the path on NVIDIA. The log says which is used
  (`gpu: buffers are read back with ...`); `SWR_GL_READBACK=map` or `=get` picks one on any card (section 4). Check
  (background, RTX 4060 Ti, 65 s through the intro flyover with each): `map` and `get` both drew the flyover right at
  57-60 FPS, no map failure logged. Not confirmed on AMD: if it still crashes there, the crash report will name
  `glMapBufferRange` or the next call, and the next step is to stop reading compute results back on AMD at all.
- 1.0.4 result (issue #32 pretoleane, issue #47 game713, 2026-12-05): the same crash, `atio6axx.dll +714047`,
  address `0x1001b`, now inside `glMapBufferRange` (`call at runtime+ad780` is `q_sync_ex` in the 1.0.4 runtime). Two
  different read calls crash at one driver instruction, so the fault is in the driver's handling of the staging
  buffer the GPU copied the results into, not in the read call.
- Legion Go (owner's, Ryzen Z1 Extreme, Radeon 780M, Lenovo driver 25.10.20, 2026-12-05): 1.0.1-era and 1.0.4
  runtimes both run without the crash, through the first readback and compute in game. AMD's 26.11.2 package refuses
  the device (error 182, OEM lock) and forced onto it ends in Code 43, so the crash isn't reproduced locally; the
  driver version (26.x) is the likely trigger.
- Fix 2 (2026-12-05): outside NVIDIA the compute staging buffers are made with `glBufferStorage` (read, persistent,
  coherent), mapped once when made, and read with a `memcpy` once their fence has signaled (`cs_complete`), or after a
  fence and wait made on the spot (`cs_flush_pending`): no driver call on the read. A new buffer is made on growth
  (fixed storage). If the map fails it says so and falls back to the driver call. The log says which
  (`gpu: compute results are read back ...`); `SWR_CS_READBACK=persistent` or `=call` picks one (section 4). Check
  (background, RTX 4060 Ti): forced `persistent` 70 s through the intro to the Raceway flyover at 58-60 FPS, drawn
  right; default (`call` on NVIDIA) 45 s, unchanged. Legion Go: see the playtest log.
- Also added for the next report (owner's list, 2026-12-04), see section 3 "Diagnostics for bug reports": the log
  header, `Jamboree.prev.log`, `setup.log`, the pre-filled report form, the video driver's own messages, the one-time
  untested graphics note and the opt-in crash dump.

### Bug 38: the balloon map runs at 43-50 FPS (investigated, not fixed; older than local multiplayer)
- Symptom (owner, 2026-12-07, RTX 4060 Ti, i7-13700F): 60 FPS on the title, menus and Plaza, then 40-45 FPS from
  the Hot-Air Balloon map (Mario Party, minigames, Bowser, Koopathlon) on, at any resolution (100% gave 43-51 too).
- Evidence: background replays from `raceway-turn-02` to the balloon map (~1260 draws, ~134k methods per frame).
  Each run settles at either 60 or 48-50 FPS and stays there: the multi-controller branch 2 of 3 runs slow, `main`
  2 of 3, the reference build from 84a1534 (2026-11-26) 1 of 3. Not the second controller (a run with
  `SWR_VIRTUAL_PADS=1` held 60, one without dropped to 48), not P/E cores (P-cores only was slow once in three).
  With `fps_limit=0` every run (4 of 4) was 47-50: the game misses its 60 Hz vsync slot about one frame in five,
  and the present limiter (`vi_show_addr`, its own 60 Hz clock) sometimes lands in a phase that hides it.
  `profile=1`: the game threads mostly wait (49k active of 2M samples), so it isn't CPU bound; GPU time of a frame
  reads 14-25 ms, most of it one 1920x1080 pass (`rt 519c40000`, fd6) whatever the resolution.
- Next: find what the game waits for each frame on this screen (the GPU fence/semaphore vs the vsync event) and why
  that 1080p pass costs 10-14 ms; see next steps.

### Bug 37: button prompts showed player 1's controller layout for every player (fixed: they follow the player who pressed last)
- Symptom (owner, after bug 36): with player 1 on a Switch controller and player 2 on an Xbox controller, the
  four-dot prompts kept the Switch positions on player 2's turn.
- Cause: the prompt swap (bug 11) works on the game's shared button icon font sheets, which every player's prompts
  use. With one controller per player, `win_gamepads_poll` took the icon layout from player 1's gamepad only.
- Fix: the icons follow the gamepad pressed last (`active_pad` in `runtime/pad_win32.c`); on the board that is the
  player whose turn it is, from their first press. They pass to another player only after the one who has them has
  been idle for 1 s, so players pressing together in minigames don't re-upload the icon sheet every frame. Log:
  `input: button icons follow player N (Xbox|Nintendo layout)`. Limit: one shared sheet means one layout on screen at
  a time; a prompt shown before the turn player presses anything still has the previous player's layout. Showing
  each player's layout on their own prompts at once would need the game's turn/player data at draw time.
- Check: builds; background runs ignore real pads, so the mixed-controller check is part of owner check M20 (local
  multiplayer confirmed by the owner 2026-12-07; mixed-layout prompts not reported on separately).

### Bug 36: several controllers all played as player 1 (fixed: one controller per player)
- Symptom (owner): with two or more controllers paired, the game treated them as one player. Every pad drove
  controller 1, so local multiplayer needed one shared controller.
- Cause: `runtime/pad_win32.c` opened up to 8 SDL3 gamepads but merged them: the one pressed last became the
  "active pad" and fed `g_pad`, and `svc_hid.c` wrote only npad No1 (plus Handheld) as connected; No2-No8 always
  carried empty, disconnected states. The controller applet HLE (`kernel.c`) also always answered "1 player".
- Fix, after mkw-recomp's `runtime/input/input.c` (MIT, https://github.com/adriadam10/mkw-recomp; NOTICE.txt): one
  gamepad per player. A new gamepad takes the first player without one, in connection order, and keeps it while it
  stays connected; player 1 also keeps the keyboard. `win_gamepads_poll` returns each player's state and a mask of
  players with a controller (`g_pad_player`, `g_pad_players` in `rt.h`). `hid_update` sets up No2-No8 for those
  players as connected Pro Controllers (Joy-Con pair when the game doesn't take a Pro Controller, like No1),
  pushes their buttons and sticks into the full-key and Joy-Con-pair LIFOs and an at-rest six-axis state, and
  clears the style and signals the npad's style event when a controller leaves. Losing window focus keeps players
  connected and only mutes their input. The controller applet answers with the number of players with a
  controller, at most the game's maximum (Jamboree asks for "4..4" after 4 is picked on "How many people will play
  on this system?"). Without SDL3, XInput user index N is player N+1.
  `multi_controller=0` (`.ini`, start screen Settings > Controls) restores the old single-player behavior: every
  controller plays as player 1 and the one used last counts. Linux (X11) still has one player.
- Check (background, `raceway-turn-02` checkpoint, 4 picked on "How many people will play on this system?"): with
  `SWR_VIRTUAL_PADS=3` the four player cards each show a controller with its player lights (1-4) and the game goes
  on to the four-player "Change guest settings?" screen. Without, only card 1 has a controller and the game stays
  on the count screen. Owner check M20: the owner confirmed with physical controllers that each one plays as its own
  player (2026-12-07).

### Bug 35: players with the launch build (1.0.0) couldn't set up (fixed: setup applies the 1.1.0 update)

- Evidence (RecompLauncher reviews of 1.0.2, 2026-12-04, from before the new logs): both "Plays great" reviews say
  they had to install the 1.1.0 update first ("precisa do update 1.1.0", "Install game v1.1.0 update! Perfect!").
  Four "Won't run" reviews: "It does not get the NSP" (RTX 4080 SUPER), "Won't run with both the NSP and XCI, nor
  extracted folders, prompts me for the prod.keys" (RTX 4070), "An error occurred while opening, SVC Error", and
  "Game won't boot ... something was trying to write to somewhere it shouldn't" (Radeon RX 9070 XT, the crash report's
  invalid memory access). Issue #34's unknown code `f474d60da145ba0b` fits the same story.
- Cause: the port is made for the code 1.1.0. The owner's copy is a later base game that already has it (title
  version 0, display 1.1.0), so setup only ever accepted that and threw updates away (`--base-only`). Copies of the
  launch build (1.0.0) get 1.1.0 from an update, so every one of them was refused, with or without the update. Issue
  #32's romfs (2 folders, about 395 files) also looks like an update's romfs unpacked on its own (an update only
  carries the changed files).
- Fix: setup reads the code of the base game and of every update in the picked files (`info`), builds from the base
  alone when its code is known, else applies the update whose code is known (base + update, `--patch-version`), and
  only then refuses, saying what to add ("Your copy is version 1.0.0 ... Add the game's 1.1.0 update ..." or "the
  update in your files is 2.4.0 ... add the 1.1.0 update itself"). Code is also known by its NSO build ID
  (`5a7a5826...`). The start screen has "Add the 1.1.0 update..." under a picked file, and `recomplauncher.json` an
  optional `update` input (`--update=`), valid against the launcher's schema (0 errors).
- Checks: the owner's 1.1.0 `.nsp` still goes straight through (base only). With a stand-in for the unpack tool that
  reported a 1.0.0 base: no update refused with the add-the-update message; a 1.1.0 update (the owner's code) was
  applied (`--patch-version=65536` with both files); a 2.4.0 update alone was refused; 1.1.0 and 2.4.0 together picked
  1.1.0. The Game files page was drawn with the new row (`OPENJAMBOREE_SHOT`).
- Folders: an update is applied while unpacking a package, so a picked folder can't take one. A 1.0.0 folder is
  refused with "A folder can't take an update: pick your game's .nsp or .xci instead, and add the game's 1.1.0
  update ..., or unpack the game again with the 1.1.0 update applied", and an update passed with a folder is noted
  as not used.
- Open: no real 1.0.0 copy or 1.1.0 update here, so the update's code is assumed to match the 1.1.0 base's (same
  display version); if it differs, setup refuses it with the version named and the log says why. Players whose
  console only has the newest update (2.x) can't get 1.1.0 from the eShop anymore; that needs the 2.x code supported
  (issue #24). The RTX "won't run" reviews most likely were 1.0.0 copies; the keys prompt for folders came from the
  launcher's shared keys, replaced by per-game keys in 1.0.3 (#35). The RX 9070 XT review is the same crash as issue
  #32 (bug 34): AMD remains untested.

### Bug 36: native renderer (renderer=vulkan) bring-up

Full status, setup, bugs, next steps and tips for whoever continues: `docs/PLAN_NATIVE_GPU.md`.

The goal is to replace the OpenGL GPU emulation with the game's NVN calls drawn directly by Vulkan (no command
decoding, shaders translated ahead of time, no AMD OpenGL driver). The Switch2Recomp repository has this renderer
(`runtime/nvn`, `tools/nxshader`); the 0.4.1 release package this port started from left both out.
- Imported (2026-12-06, branch `feat/vulkan-nvn`): `runtime/nvn`, `tools/nxshader`, `tools/build_nvn.py` and
  `tools/s2r_paths.py` from upstream 63e385b. The path helpers look in `deps/` first. Local tools in
  `deps/external`: Vulkan-Headers 1.4.345 (from upstream's Eden deps), glslang 16.6.0 (KhronosGroup release),
  SPIRV-Tools 2026.4 (conda-forge, sha256 933e40fe...). The translator needs the .NET 10 runtime.
- Fixes so far: `build_nvn.py` quoted the object list for `ar` (paths with spaces); `nxs_live.py` checked that the game
  was still running with `os.kill(pid, 0)`, which on Windows sends CTRL_C_EVENT and raised, so the translator quit
  right after "ready" and nothing was translated: it uses `OpenProcess`/`GetExitCodeProcess` now.
- First runs (background, RTX 4060 Ti, `renderer=vulkan`): the game takes the NVN path ("NVN taken over ... 746
  entries"), Vulkan 1.4 comes up and presents at a steady 60 per second. 89 shaders translated (0 failed, about 3 s
  per batch of 48) and 228 draws a frame reach Vulkan. It stops at the opening movie: the "-/+ Skip" prompt is drawn
  (its text looks blocky) but the movie stays black and the game doesn't move on, and Enter (+) doesn't skip it. The
  log has no `video:` line, so the movie decoder (NVDEC/VIC) isn't running in this mode; upstream's glue stubs
  `vdec_playing()`. The test window also doesn't close by itself at the end.
- Opening movie (2026-12-06): the movie player asks for `nvnTextureGetNvRmSurfaceNVX` and `nvnSyncGetNvRmSyncNVX`,
  which the NVN layer didn't have, so it got NULL and stopped after three frames. Added both (`hle_nvn.c`): the surface
  record copies what the SDK's own driver writes (logged from the OpenGL path: 1920x1080, A8B8G8R8 `0x200A62120`,
  layout 3 block linear, pitch 7680, nvmap handle, offset, kind 0xFE, size at +56), with an nvmap handle made over the
  texture's pool (`swr_nvmap_handle_for` in `nvdrv.c`) so the runtime's VIC writes the frames into the pool; the sync
  entry waits for the GPU work and leaves the NvRmSync empty. Then decoding still stopped after 4 jobs: a sync made by
  `nvnSyncInitializeFromNvRmSyncNVX` was never signaled, and the player waited on it; it is signaled now (fence 0),
  since the runtime runs NVDEC / VIC jobs at submit. `build_nvn.py` also missed changed files (gcc writes spaces in
  dependency paths as `\ `). Result: the movie plays (5760 frames decoded in 100 s), and after 3 minutes the game is
  at the title screen, 393 draws a frame, 147 shaders translated, none failed.
- Follow-up (2026-12-06): the prompt reads “Press L+R”. Simultaneous Q+E in the background runner advances to player
  count. The baseline and rebuilt Vulkan runtimes both exited with code 0 when the runner posted `WM_CLOSE`.
- Census (OpenGL, 80 s intro to the Raceway): 537 NVN functions looked up, 200 called; busiest per frame are uniform
  buffer binds (1000), buffer addresses (528), buffer maps (352), command list calls (345), texture handles (277).

### Bug 37: striped textures and lettering in Vulkan (fixed)

- Evidence: the title logo and the player-count prompt had repeating gaps even in the source PNG with standard bilinear
  presentation selected. The same scenes rendered cleanly after selecting Tegra X1 GOB order. Forcing
  `NXRT_TEX_ORDER=switch2` on the rebuilt runtime reproduced the stripes.
- Cause: the NVN layer came from a Switch 2 renderer and defaulted to its byte order inside each 512-byte GOB. This
  exchanged address bits 5 and 6 on Switch 1 textures, rearranging 16-byte runs inside the block.
- Fix: initialize NVN texture I/O from `gob_native_on()`, the existing runtime selection also used by OpenGL and VIC.
  `NXRT_TEX_ORDER` remains available for Vulkan texture diagnostics.

### Bug 38: Vulkan window screenshots timed out (fixed)

- Evidence: `NXRT_VK_SHOT_WINDOW=1` saved the source PNG but left out its `.window.png` companion in the background test.
- Cause: the producer requested and waited for a swapchain readback before it queued that frame for presentation.
- Fix: the readback path travels with the queued present. The present thread copies that frame's scaled swapchain image
  before presenting and writes the PNG after the copy fence signals.
- Verified on RTX 4060 Ti: all five source and window PNG pairs matched byte for byte with a 1280×720 source and
  window, using standard bilinear presentation. Resizing the off-screen window produced a 984×661 window capture
  paired with its 1280×720 source.

### Bug 39: Vulkan title and Offline Data screens have black backdrops (fixed)

- Evidence: on the same Windows PC, a background OpenGL run shows the animated sky and balloons behind the title logo.
  The Vulkan source and window captures show the corrected logo and button prompt over black. Vulkan replay around
  the capture reports one skipped draw per frame, with zero skips attributed to missing shaders, pipelines or targets.
- The title readbacks showed sparse color in the 1152×648 scene target and an all-black target after composition.
  The composition shaders' reflection supplied scalar `tex_ubo` and `samp_ubo` bindings, which were left empty.
- Replay now reads reflected handles from their bound uniform-buffer slots and byte offsets, checking the range before
  each read. It resolves the texture and sampler through the usual descriptor path and rebuilds sets whose handles can
  change in place. The animated title and Offline Data backdrops returned on the same RTX 4060 Ti. Array bindings and
  cube-view mismatch warnings remain open.

### Bug 40: Vulkan Raceway shows its HUD over black during first-entry shader translation (open)

- In a background resume with the board's shader cache cold, the Roll 'em Raceway archive opened at 78 seconds.
  At 87 seconds the board showed the turn HUD over black while replay was still skipping hundreds of draws per frame.
  Live shader translation published the board shaders and the 116-second capture showed the course, kart, dice and HUD.
- With the shaders cached, the same copied save reached a visible course by the frame-4900 capture at about 87 seconds,
  with zero missing-shader skips up to that point. The warm replay still skipped 16 draws per frame for missing targets.
- A later pair on the same Vulkan build used the same checkpoint, settings and input schedule. At present 4,900,
  the empty-cache run showed the first-turn dice and HUD over black. The prewarmed run drew the course and kart
  at that present. Over 120 seconds, the final replay samples reported 1,100,253 versus 400 cumulative
  missing-shader skips. Two shader keys outside the prepared capture set translated during the prewarmed run.
  The first-entry picture is verified for this checkpoint. Fresh installs still need shader discovery during setup.

- On the first board sweep, the current Vulkan build reproduced the cold scenery issue beyond
  the earlier Raceway checkpoint. Roll 'em Raceway showed black scenery around the moving kart
  and Mega Wiggler's Tree Party showed black ground during the CPU's first movement. Both drew
  their terrain later in turn one. The cold Vulkan logs recorded missing-shader skips while
  live translation filled each cache. The paired OpenGL replays drew early turn-one scenery.
  Repeating Wiggler with only its generated shader cache copied from the first run restored
  the paths and ground during the first CPU turn. This identifies shader availability as a
  first-visit visual issue to address in normal setup.
- A matched turn-10 checkpoint reproduced the issue at Raceway's coin award. OpenGL drew
  Bowser's kart and the finish-line scenery, while the cold Vulkan replay showed black
  silhouettes in those areas. The kart and course drew later in the same Vulkan run.
- A subsequent cold Vulkan replay showed the final minigame picker and characters over a
  black backdrop. Domination and the awards ceremony drew after the picker. The picker
  logged five distinct missing shaders between its music cue and the minigame archive open.
  All five match the shared board archive already included in the Raceway setup profile.
- A fresh Vulkan replay of the same turn-10 checkpoint used the Raceway profile built
  from local archives, with empty texture and application pipeline caches. It drew
  Bowser's kart and the finish-line scenery at the coin award. The 1-vs-3 final picker
  still showed a black backdrop. The log recorded no distinct missing shaders between
  the picker music cue and the Cookie Cutters archive open. The surrounding replay
  counters also showed no additional shader, pipeline or target skips. The earlier cold run
  presented the four-player picker before Domination. A same-build OpenGL replay of
  that turn-10 checkpoint drew Raceway behind the four characters while the 1-vs-3
  title was visible and before the teams separated. Vulkan showed a black backdrop
  at that stage. The 1-vs-3 runs chose different solo characters and minigames, so
  compare the draw paths at a common capture size to locate the first missing
  backdrop output. A separate fresh Raceway party also
  showed a black picker at the end of turn one. Its 1-vs-3 match loaded
  Unfriendly Flying Object, then drew the board behind the minigame standings.
- The decisive miss happened about a third of a second before the picker music. Vulkan
  rendered the course into an HDR image, but two missing shaders skipped the draw
  that produced the smaller backdrop image. The picker then sampled the black
  image. Preparing only that vertex and fragment pair in the old profile restored
  the 1-vs-3 backdrop.
- The pair comes from standalone, untagged BNSH assets in the local resident graphics
  archive (`libbex~libbexgfx~libexgfx_resident.nx.bea`). Shader setup now reads those
  assets and includes the archive in the shared profiles. A fresh Raceway setup
  generated 2,783 shader pairs from local archives with empty texture and pipeline
  caches. Its four-player picker lineup showed the board behind the characters.
  The fresh setup replay loaded Stamp Out! afterward. This verifies the prepared
  route on RTX 4060 Ti. Empty shader caches without preparation still need separate
  coverage, as do other boards and GPUs.
- A Goomba Lagoon pair used the same turn-two High Tide checkpoint and fresh texture
  and pipeline caches. Both started with the same prepared board shaders, and the
  second run also prepared the resident graphics archive. The control showed the
  lineup over black and missed the same two shaders just before the picker cue.
  The repeat drew the island behind the lineup. The runs selected different
  minigames, and both opened the selected minigame archive and exited cleanly.
- A fresh Wiggler profile with the resident archive drew the first-turn picker
  backdrop, finished Sled to the Edge and reached turn two. The log reports no new
  missing shader keys from one second before the picker cue to the minigame archive.
  The same replay showed Wiggler's Big Move with the model, flowers and movement
  effects visible. The game exited normally and OpenGL restored the turn-two save.
- The `wiggler` setup profile prepared 2,171 shader keys from the player's archives and used
  no replay cache, texture seed or pipeline history. The early CPU turn showed Wiggler's
  dirt paths, grass and pond. Distinct shader misses in the first 20 seconds after the
  board archive opened fell from 261 to 15. The replay reached Mario's dice prompt and
  exited normally.
- Goomba Lagoon showed black water and missing scenery during the first CPU turn on the
  cold Vulkan replay. OpenGL drew those surfaces, and cold Vulkan recovered by the later
  first-turn captures. The `goomba-lagoon` setup profile prepared 2,149 shader keys from
  local archives, with an empty pipeline cache and no texture preparation or pipeline history.
  It drew the board and water during early CPU actions, with distinct entry misses reduced
  from 229 to 13. The prepared Goomba replay ran with Khronos validation and reported zero
  errors and ten known unused-fragment-output warnings. Other routes and unprepared first visits
  still need coverage.

### Bug 41: Vulkan skipped draws with empty color slots (fixed)

- The warm Raceway baseline skipped 16 draws per frame for missing targets even while its first turn rendered and
  its shaders were ready. The replay counted color slots as supplied attachments even if every slot was null.
- When the guest supplies no textures, replay now opens an attachment-less pass over the viewport. It still rejects
  a pass when the guest supplies a target and no supplied target can be attached. The same warm save resumed with
  zero missing-target skips. The pass trace showed a single empty color slot in 36×21 and 614×614 passes.
  `NXRT_VK_PASSDUMP` identifies empty slots and logs the supplied targets for future skips.

### Bug 42: Windows F7 capture produced no file with Vulkan (fixed)

- The Win32 hotkey only set the OpenGL capture request. Vulkan testing used separate present counters or the control pipe.
- The configured capture hotkey now queues the next Vulkan source frame as `captures/F7_*.png` through the existing
  capture path. The request is nonblocking and the window can continue handling input. The background runner looks
  for the source PNG when Vulkan also writes a scaled companion.
- The background runner captured two PNGs at 8 and 24 seconds on each renderer. Both Vulkan source PNGs matched their
  1280×720 window companions byte for byte. The build without the NVN layer fell back to OpenGL and saved both F7 PNGs.

### Bug 43: published Vulkan metadata could keep an incomplete shader from being rebuilt (fixed)

- The live worker skipped every shader with a published JSON file, even when the SPIR-V file was missing or
  the metadata named an older translator chain. It now checks both files against the current chain and checks
  the SPIR-V header before reusing an entry.
- The same checks support `nxs_live.py --prewarm`, which fills a local cache from captured shader pairs
  before launch. The developer guide documents the command and replay setup.
- An offline run prepared all 1,153 captured shaders in about 129 seconds. The SPIR-V bytes and parsed reflection
  matched the existing local cache for every shader. A repeat reused all 1,153 in about half a second. Removing one
  module, marking another entry stale, and corrupting a module and a JSON file caused exactly four entries to be
  rebuilt. A live-worker smoke test translated a pair that appeared after startup and exited with its parent.
  The paired Raceway gameplay test is recorded in bug 40. The Minigame Bay check is in section 7.

### Bug 44: first-entry Vulkan texture work can stall a prewarmed board (open)

- The prewarmed Raceway replay logged a 1,965 ms frame shortly after the board archive opened. Of that frame,
  902 ms were in texture uploads and 153 ms in pipeline creation. The nearby five-second texture summary
  recorded 934 ms waiting for ASTC workers and 131 transcodes. Neither run started with a replay-local texture cache.
- A follow-up on RTX 4060 Ti used the same prewarmed shaders, runtime, settings, checkpoint and key schedule.
  Each run started with an empty Vulkan pipeline cache and either an empty ASTC pack or a copy with 294 entries.
  The run order was cold, warm, warm, cold. Maxima are from the first 20 seconds after the Raceway archive opened.

  | Texture pack | Longest present gap | Largest slow-frame texture upload |
  | --- | ---: | ---: |
  | Cold, first pass | 2,352 ms | 866 ms |
  | Warm, first pass | 1,027 ms | 66 ms |
  | Warm, second pass | 1,072 ms | 68 ms |
  | Cold, second pass | 1,783 ms | 795 ms |

- In the first five-second report with board texture traffic, the cold runs logged 200–202 transcodes and
  968–1,015 ms of ASTC join time. The warm runs logged 118–202 pack reads, zero transcodes and 14–15 ms of join
  time in that report. The remaining one-second gaps included up to 230 ms of pipeline creation. The timings
  leave part of those gaps unaccounted for. See bug 46 for the pipeline-cache comparison.
- Slow-frame logs now include ASTC join time as part of the texture upload total. The rebuilt runtime logged
  817 ms of ASTC join time within 876 ms of texture uploads on a 1,953 ms cold-pack entry frame.

### Bug 45: background runner could target the wrong process after a Vulkan restart (fixed)

- The first prewarmed Minigame Bay attempt kept playing the intro despite scheduled input. The process tree
  confirmed that the first instance was waiting for a restarted instance of the same executable. Vulkan can
  restart this way when a host mapping occupies the reserved guest address space.
- The runner follows same-executable descendants of the launched process and uses the actual game window for
  input, screenshots and shutdown. A test fixture relaunched twice, received the scheduled key in its child
  window and exited cleanly when the runner closed that window. A separate fixture saved a scheduled F7 capture
  from a relaunched window. A later Minigame Bay replay relaunched twice, reached the Bay and closed with exit code 0.

### Bug 46: first-use Vulkan pipeline preparation contributes to the Raceway entry hitch (open)

- Four background replays on RTX 4060 Ti used the same runtime, checkpoint, input schedule and prewarmed shader
  and texture seeds. The driver cache and pipeline list came from an earlier replay on this GPU and driver.
  The longest present gap was measured in the first 20 seconds after the Raceway archive opened.

  | Seed files | Longest present gap | Pipelines built ahead |
  | --- | ---: | ---: |
  | Empty cache | 1,067 ms | 0 |
  | Driver cache only | 849 ms | 0 |
  | Pipeline list only | 320 ms | 534 |
  | Driver cache and pipeline list | 276 ms | 534 |

- With just the driver file, the slowest entry frame logged 10 ms of pipeline creation inside an 855 ms
  replay-tick interval. In the two runs with the list, 534 of 537 recorded pipelines were built ahead of play.
  Three entries needed shaders missing from the prepared cache. The in-game translator still handled misses.
- This is one replay per condition. In this sample, prewarming from the pipeline list gave the larger gain.
  The largest gap with both files still exceeded a quarter of a second.
- The rebuilt driver-cache-only replay logged 697 ms in command replay during an 887 ms entry frame, with
  11 ms of pipeline creation. The following long frame logged 732 ms of command replay out of 754 ms.
  The replay interval can include texture uploads, pipeline work and waiting within the walk. It gives a
  narrower scope for profiling the remaining time.

### Bug 47: warmed ASTC pack reads contribute to the Raceway entry hitch (open)

- A warm-shader, warm-texture and warm-pipeline trace put 331 ms of a single entry frame inside indexed draw
  commands. The texture report for that window recorded 202 pack reads and zero transcodes. In a separate
  unprofiled run during host activity, the pack reported 2,712 ms reading cached data, and the longest entry
  frame logged 2,752 ms of ASTC joins.
- Slow frames can now log their busiest command type with `NXRT_VK_OP_TIMING=1`. The timed draw includes the
  operations it calls, including texture preparation. This profiling mode is separate from the unprofiled timings.
- An optional startup preload holds an immutable prefix of the existing ASTC pack in RAM. A fixture confirmed
  byte-identical plain and compact entries and verified disk fallback for an appended entry. A background
  Raceway run loaded the 56 MiB pack in 17 ms, served 240 of 240 pack hits from RAM in the first board-entry
  texture report, and recorded a 423 ms longest present gap after the archive opened.
- The same-build disk control completed after other game sessions closed. The first report with board
  texture activity recorded 27 ms for 251 disk-path pack hits and 21 ms for 240 RAM hits. The longest
  present gaps in the first 20 seconds after archive open were 349 ms on the disk path and 423 ms with
  RAM preload. The pair verifies disk bypass while showing that the remaining gap needs further profiling.
- Two background Galleria pairs on RTX 4060 Ti used the same shader and texture preparation and empty
  application pipeline caches. A 64 MiB cap loaded a 56.7 MiB snapshot at startup in 15.9 and 16.9 ms.
  The pack served all 178 and 183 entry hits from RAM. Pack work fell from 107 to 14 ms and from 120
  to 15 ms. ASTC joins on the slowest frame fell from 50 to 9 ms and from 57 to 11 ms.
  Longest present gaps were 820 and 842 ms in disk-then-RAM order, then 682 and 892 ms in RAM-then-disk
  order. This supports keeping the preload optional.
- Compact opaque entries now expand directly from the snapshot, removing a copy before BC3 expansion.
  A native fixture compared every output byte for compact and full entries read from disk and RAM,
  including an unaligned destination and a compact entry appended after preload. Four alternated
  samples on a synthetic 4 MiB output level measured 0.281–0.346 ms per read before the change and
  0.147–0.177 ms afterward. These timings isolate pack reads and expansion.
- The rebuilt runtime reached the turn-one dice prompt from both disk and RAM with diagnostics off.
  Those two verification runs measured 726 and 727 ms, respectively. A separate RAM-path replay
  reached Galleria with Vulkan validation enabled and reported zero errors and ten previously seen
  warnings about unused fragment output. Its lower frame rate put the scheduled capture beyond
  the run, so the diagnostics-off runs provide the turn-one captures.

### Bug 48: repeated memory-pool sorting during Vulkan board entry (fixed)

- Raceway removes and adds hundreds of memory pools while the course loads. The first timed run measured
  30.5 ms in Vulkan pool changes during a 165 ms early entry frame. Each pool registration sorted the full list.
- New pools are now inserted at their address in the already ordered list. A fixture reproduced 261 registrations
  with 1,517 existing pools and checked the resulting order against the full sort. It also verified lookups for
  overlapping pools.
- On the same warmed replay, the two full-sort controls spent 30.5 and 30.6 ms on pool changes in the first
  slow frame after the archive opened. The updated renderer spent 2.8 ms. The longest present gaps over the
  next 20 seconds were 286 and 294 ms in the controls and 287 ms with ordered insertion.
- The optional load timing measured 98 ms of replay on a later 287 ms frame. The timed renderer work outside
  replay was under 1 ms on that frame. No individual RomFS read or lock wait crossed 25 ms around entry in
  this run. The remaining time is still unexplained.

### Bug 49: two pauses remain during warm Vulkan Raceway entry (open)

- Two background replays used warmed shader, texture and pipeline caches on the RTX 4060 Ti. The first
  pause lasted 165–166 ms just after the course archive opened. The presenting game thread spent 148–150 ms
  in synchronization calls, with no single call over 6 ms and no timed Vulkan command replay.
- About 1.6 seconds after archive open, the second pause lasted 289–356 ms. The same thread used 234–297 ms
  of host CPU time. NVN calls took 97–147 ms including 92–142 ms replaying commands, and synchronization
  calls took 51–60 ms. CPU time includes work inside the calls. The CPU use exceeds the total time in
  the timed calls, so there is also CPU work to investigate outside those calls.
- The same build with diagnostics off made it to turn one and recorded a 286 ms longest present gap
  over the first 20 seconds after archive open. Use this control for the visible pause.
- Two focused follow-up traces identified the same guest worker as the main source of early wakeups.
  It released 25 and 27 condition waits of at least 1 ms, accounting for 124 and 134 ms, respectively.
  The late pause used a different worker for the observed address waits. The exact jobs running on those
  workers still need tracing.
- Samples during the later pause repeatedly landed in recompiled game code and its vector-instruction
  helpers, in Windows, and in Vulkan texture staging (bug 50). Samples include blocked threads, so
  use the independent CPU timer to estimate active work.
- The cross-renderer host trace on RTX 4060 Ti captured one fresh replay and one repeat per renderer
  from the same turn-five checkpoint. On the repeats, the longest gap in the first eight seconds
  after archive open was 446 ms on OpenGL and 264 ms on Vulkan. In seconds 11–18, the median was
  about 16.7 ms on both and the longest gaps were 35 ms on OpenGL and 193 ms on Vulkan.
  The warm Vulkan entry logged no new skipped draws in the measured window. Its slow-frame log showed
  texture uploads and pool copies on the late entry pause. The first Vulkan replay skipped scenery draws
  while shaders translated, so its frame timings represent a different workload. Retest with prepared
  preview shaders, repeat each condition, and extend to the other release routes.
- The longest gap in that Vulkan repeat's gameplay window ended at 96.1184 s. The slow-frame record at
  96.12 s measured 197 ms, including 173 ms in pipeline creation. Two smaller nearby gaps also
  coincided with pipeline work. This gives the prepared-cache follow-up a specific gameplay stall to check.
- A follow-up using the preview's archive-prepared shaders and fresh pipeline and texture caches reached
  turn five using scene-driven inputs. The trace measured separate 4.86 s and 5.01 s presentation gaps.
  The matching frames reported 2.55 s and 3.50 s of pipeline creation, with additional texture upload
  and decompression work. A capture confirmed the turn-five board and HUD after the pauses.
- Repeating that Vulkan route with the caches retained lowered the longest gaps to 283 ms at entry
  and 27 ms later on turn five. The entry frame with the largest pause showed texture and pool work.
  The sampled window produced no new skipped draws.

### Bug 50: default Vulkan texture uploads still scan for optional BC1 hints (fixed)

- The optional BC1 path uses alpha checks to decide whether an opaque texture can use a smaller format.
  In both focused Raceway runs, the default BC3 path still spent time in the same opacity scan with BC1 off.
- Texture creation now enables those upload scans only when the BC1 option uses them. A fixture verified
  byte-identical BC3 staging with the option on and off, including transparent blocks, and verified that
  the optional BC1 path still flags a transparent block for fallback.
- With diagnostics off and identical cache seeds, one matched Raceway pair measured a 291 ms longest
  present gap in the 20 seconds after archive open before the change and 268 ms after it. The updated
  build rendered the first-turn sequence. Repeating the pair in reverse order measured 286 ms before
  and 295 ms after. Median present intervals were 16.67 ms in all four runs. The change reduces texture
  work as verified by the staging fixture, while the whole-pause timing varies across these replays.

### Bug 51: Minigame Bay entry can pause with prewarmed Vulkan shaders (open)

- With the preview shader set, a fresh Vulkan pipeline cache and a fresh texture cache, the Bay entry
  trace recorded a 5.13-second gap. The matching frame spent 3.51 seconds building pipelines and
  44 ms on texture uploads. The counters bracketing the entry showed no skipped draws. Later active
  Lumber Tumble had a 16.67 ms median and a 76 ms longest gap in the nine-second sample before
  results. The OpenGL first-run sample reached the same minigame and results.
- A Vulkan repeat that retained the caches reached Free Play through the observed activity menu
  and finished Lumber Tumble. Its longest Bay entry gap was 163 ms. In the active gameplay
  window the median was 16.69 ms and the longest gap was 19 ms. The draw counters stayed flat
  across both measured windows. The matched OpenGL repeat measured 243 ms on entry and 22 ms
  during active play. Earlier fixed-input repeats entered Tag Match and were excluded from the
  Lumber Tumble comparison.
- The Windows preview's Lumber Tumble profile now prepares five additional character archives seen during Bay entry.
  The same packaged route and texture setup missed 46 distinct shaders between Bay entry and the minigame archive
  with the previous profile, and nine with the updated profile. Both runs drew Lumber Tumble and reached Free Play
  results. Soundtrack and results landmarks were used to separate the Bay entry and minigame windows.

- On the updated RTX 4060 Ti build, Minigame Bay opened with the shared shader seed and fresh Vulkan
  texture and pipeline caches. The first 20 seconds contained a 1,544 ms present gap. The corresponding
  1,545 ms frame included 1,473 ms in command replay, including 232 ms for pipelines and 49 ms for
  texture uploads. The remaining replay time still needs tracing.
- The entry capture showed the water, banks and docks, and the route reached the Free Play screen.
  A repeat of the entry route on the same build using the first run's shader, texture and pipeline caches
  built all 491 listed pipelines ahead and measured a 174 ms longest present gap in the same window.
  The pair verifies a large drop with the caches warmed together. Isolate the cache types and investigate
  how to prepare the useful entries during normal setup.

- The validated Lumber Tumble route requested 122 distinct shaders between the minigame
  archive opening and the results track. Preparing two local archives over the same seed
  brought that to seven (94% fewer), the same seven keys the archive report could not match.
  Both replays rendered gameplay and results and logged zero Vulkan validation errors.
  They used the same checkpoint, runtime and texture pack with no replay pipeline seed.
  CPU opponents varied. The standard archive reader found no exact key for the remaining
  seven in the 934 local archives. Default first-run setup and those remaining shaders are open.

- The Lumber Tumble development setup profile now prepares shaders from eight local
  archives. A first-run test used the existing game build with fresh graphics caches.
  Setup produced 1,861 shader entries and the separate texture option prepared 21 levels.
  A repeat repaired one damaged shader and reused the rest. Normal Vulkan play reached
  results and the live translator prepared all 11 minigame misses. Earlier Bay entry
  recorded 46 misses, of which the archive report matched 36. Broader first-run coverage
  and release packaging remain open.

### Bug 52: Rainbow Galleria can reach turn one before Vulkan has its scenery ready (open)

- On December 13, a matched OpenGL and cold Vulkan replay played Waluigi's first turn and advanced
  to CPU play. At the first dice prompt, Vulkan had black floor and path surfaces while OpenGL
  showed the board. Vulkan logged 253 distinct missing shaders in the first 20 seconds after
  board open. The live translator prepared shaders during play. The scenery, the Lucky Space
  roulette, and Bowser's movement were visible later in the Vulkan replay.
- Repeating the first dice prompt with a Galleria shader cache prepared from local archives drew
  the floor, paths and fountain. Both Vulkan runs started with empty texture and pipeline caches.
  The prepared replay logged 10 distinct shader misses in the same 20-second window.
- Resumed Offline Data slot four with the shared shader seed, Raceway's pipeline seed and an empty
  texture cache. The Galleria archive opened and the turn-one HUD and characters rendered. At 12 seconds
  after the archive opened, much of the board was still black. At 20 seconds, the later capture showed the
  floor, paths, fountain and surrounding scenery. The translator was publishing missing shaders in this window.
- The longest present gap in the first 20 seconds was 1,133 ms, with 16 gaps over 50 ms. The corresponding
  frame spent 924 ms creating pipelines. Another frame recorded 662 ms of ASTC worker joins. Repeat with
  Galleria's own warmed assets and verify the scenery at the same turn-one prompt.
- With the prior replay's shader cache, Vulkan prepared 507 of 508 recorded pipelines before play.
  The trace for frame 5570 recorded 1,152 draw attempts and no unavailable shaders, pipeline failures,
  or unusable render targets. Boo's face, the Toad by the fountain, and parts of the upper-right planter
  still rendered black. On the same checkpoint and turn-one prompt, OpenGL drew those areas in color.
- The Vulkan frame logged 210 unwritten texture-array bindings across 32 distinct shader bindings.
  These include indexed cube maps and 2D textures obtained from uniforms in the material shaders.
  The trace also recorded 324 null sampled views. Trace the affected objects to their draws and verify
  the texture handle layout before changing how Vulkan fills those arrays.
- The translated shaders index the material handle table in eight-byte steps. Vulkan now writes
  the indexed arrays whose texture and sampler come from the same handle word. Both follow-up
  replays wrote all 210 previously unwritten array bindings at the turn-one frame. Across their
  6,720 entries, 102 resolved to image views on the tested NVIDIA device. Boo, the Toad by the
  fountain and parts of the planter still rendered black. The longest entry gaps were 484 and
  320 ms, compared with 316 ms in the earlier trace, so a consistent timing change is undetermined.
- A pixel trace targeted the Toad by the fountain. Two ordinary traces showed black at that point in
  the scene's HDR target. In the marked trace the selected colour changed from magenta to black on
  one opaque draw. Two later full-screen passes changed the marker to another value. The opaque
  draw declared a 3D texture at one binding that Vulkan left null because the registered texture
  was 1x1 and 2D. The same point in the OpenGL capture was pink. Verify what the shader should
  sample through that binding before changing texture view handling.
- A trial supplied the 3D lookup with the same neutral mapping used by OpenGL. The trace confirmed
  the binding was written, and the Toad's pixel stayed black. A separate sample probe displayed
  the fragment shader's sampled base colour at that pixel. The base texture returned colour before
  the shader's remaining material work.
- At the same pixel, all three colour channels were already zero before the final material branch,
  which was skipped. The final colour calculation received a nonzero base-colour term and zeros
  for both lighting-derived terms. The two lighting accumulators also entered the second lighting
  stage at zero, and a zero mask read from the fragment storage buffer skipped that stage's loop.
  Compare the light-list index and mask, and the earlier lighting inputs, on the matching OpenGL
  draw to locate the first difference.
- The matching OpenGL and Vulkan draws addressed the same first light-list word (5260) and
  both saw zero masks. OpenGL still had nonzero values in both lighting accumulators before
  the second loop. The directional contribution also differed at the sample, about 0.83
  on OpenGL and zero on Vulkan. The base texture alpha and the red light colour both read 1.
- Two ambient lighting inputs (bindings 9 and 11) were square, six-layer NVN textures
  registered as 2D arrays. OpenGL sampled them as cubemaps. Vulkan had supplied 2D array
  views to the cube samplers. Vulkan now creates compatible arrays with cube-view support
  where the GPU supports the original format and usage, and binds matching cube views.
- With the original material shader, Vulkan's selected HDR pixel gained colour on the same
  Toad draw. The Galleria capture shows a shaded Toad, Boo and planter. Lighting still differs
  from OpenGL in this capture, and first-run loading and the other boards still need coverage.
- An NVIDIA validation replay reported cube-view mismatch errors on the previous runtime
  and none on the candidate. Both runs reported the same shader-interface error. Validation
  also reported a float-versus-integer texture-format mismatch on the candidate during board
  entry. Its origin is still open.
- The next validation replay identified the writer as `d15bc2ce354e4287`. Its output
  carries integer register bits to an integer attachment through a float declaration.
  Vulkan now selects an output-0 variant of the correct signed or unsigned type and
  preserves those bits. The matching diagnostics-enabled replay no longer reported the
  integer-attachment writer warning. The ordinary turn-one replay kept the cube lighting fix.
- Six fragment shaders use unfiltered texel fetches to read integer flags or indices from
  colour textures. Vulkan now selects an integer variant for scalar fetch-only samplers
  when their bound texture is integer. It keeps the original register bits for later shader
  operations and preserves the regular shader for floating-point textures. The variant is
  selected during replay and can be reconstructed from pipeline history. A Galleria validation
  replay selected all six variants from the original shader cache and reported no sampled-image
  format mismatch. Signed, unsigned and multiple-fetch variants also passed SPIRV-Tools checks.
- The two shader-interface errors came from pipeline pairs whose fragments declare
  location 3 while their vertex shaders export only locations 1 and 2. A live replay
  observed both pairs drawing with the third-texture flag clear and the slot unbound.
  Vulkan now declares the missing full float-vector output on the vertex stage and
  writes the existing NVN default, (0,0,0,1). The ordinary pipeline and replay prewarm
  derive the variant from the pair. Aggregate interfaces and intermediate stages are
  outside this correction. The matched Galleria replay cleared both stage-link errors.
- With the same current validation layer, both runs still logged the warning about
  an unused colour output on draws without that attachment. An older layer had also
  reported multisample-state messages on both earlier builds.

### Bug 53: setup has no shader cache for a board's first visit (partially addressed)

- The preview launcher now prepares all five existing shader profiles from the local copy before the
  first Vulkan launch. It marks the cache ready after all archives have passed and reuses completed
  work on retry. A preview update or shader-cache reset rechecks preparation. OpenGL skips this step.
- With an empty shader cache on the RTX 4060 Ti test system, the unpacked preview prepared 4,581
  shaders from 41 archives. Play reached the game window in 5 minutes 31 seconds. The bundled
  translator continued to fill runtime misses. A separate missing-archive test stopped before
  creating a ready receipt. Switching to OpenGL let that test install launch without retrying.
- Resetting the published Vulkan shader cache while keeping the intermediate translation data rebuilt
  all 4,581 setup shaders and opened the game in 2 minutes 53 seconds. Repeat Play before the reset
  reused the prepared cache and skipped the setup process.
- During the reset replay's close, a renderer worker logged one more shader after the normal exit line.
  Replay control now looks for the exit line in the current log after all replay processes have stopped.
- The opt-in Windows preview ships SPIRV-Tools, the texture helper and embedded Python for setup and live
  translation. Setup can populate fresh graphics caches from the player's archives using the unpacked launcher.
- The experimental setup flag reads selected Switch 1 archives in place. It finds shader assets in
  the SCNE table, reads the BNSH program descriptors and publishes through the existing Vulkan shader
  cache. It uses the same key as the runtime. Of the 200 shader pairs captured by the Galleria
  control replay, 171 matched the extracted records byte for byte.
- Four selected archives produced 1,378 distinct shaders with zero translation failures. A fresh
  Galleria replay started with only archive-built shaders and empty texture and pipeline caches.
  At the same turn-one dice prompt, the floor, paths and fountain drew where the control had largely
  black scenery. Some objects were still black and 70 distinct shader keys were first missed in
  the 20 seconds after archive open, compared with 169 in the control with the earlier shared seed.
- The archive-built replay still recorded a 2,555 ms longest gap with empty texture and pipeline
  caches. Its slow frame logged 882 ms of texture upload work, including 843 ms waiting for ASTC.
  These runs used different cache seeds. Use a matched cache test for an end-to-end speed comparison.
  Setup still needs broader shader coverage and a plan for first-use texture and pipeline work.
- The replay archive report found 60 of those 70 missing keys in twelve additional archives, mostly
  shared and character assets. Preparing them increased the seed from 1,378 to 1,933 shaders with
  zero translation failures. The expanded seed left 10 distinct misses over the same entry window.
- The Windows preview's named Galleria profile includes the shared startup shaders and prepares 2,376
  shader pairs. With the same turn-one checkpoint, texture preparation and empty pipeline cache, the
  four-archive setup missed 70 distinct shaders in the first 20 seconds of entry, and the profile missed
  10. The board and HUD rendered at the dice prompt in both runs. The longest entry gap was 1.99 seconds
  in the control and 1.85 seconds with the profile in this single pair. The first large hitch remains.
  None of those 10 live code blobs exactly matched a shader record found by the current archive
  reader. Some black silhouettes still appeared at the turn-one prompt.
- A fresh isolated setup fixture published 195 Minigame Bay shader entries and produced the
  same set after resetting its shader cache. A damaged shader was repaired on retry and a
  missing archive failed the preparation step while preserving the already prepared build.
- The updated Galleria replay used archive-prepared shaders with empty texture and pipeline
  caches and retained the restored Toad, Boo, and planter shading at the dice prompt. In a
  20-second window after the board archive opened, it logged 10 distinct shader misses.
  The same build with the warmed replay cache logged zero in that window.

### Bug 54: Galleria's cold textures and pipelines delay entry with shaders prepared (open)

- An optional bounded worker takes exact graphics pipeline keys as replay discovers them. The
  recorder remains responsible for binds and can take a job the worker has yet to start. It
  waits only if that job is active. If the 32 slots fill, subsequent binds use the
  recorder-only path. Native fixtures covered ordered binding, copied inputs, active waits,
  fallback, failed and mismatched pipelines, queue wrap, and shutdown.
- Four background Galleria replays on the same RTX 4060 Ti executable kept command deferral,
  shader preparation and texture seeds fixed. All had empty application pipeline caches and no
  saved history, and all reached the turn-one dice prompt. The longest gaps in the first 20
  seconds after archive open fell from 790 to 569 ms, and from 659 to 616 ms in reverse order.
  The median later frame interval was 16.67 ms in all runs. The worker completed 187 and 202
  requests in the two entry windows. The recorder waited 368 and 422 ms for active jobs and
  used its full-queue fallback for ten binds in each run. Total recorder time resolving binds
  fell in the first pair and rose slightly in the second. There were no failed binds or
  skipped draws. A separate worker-enabled Khronos run reached Galleria with zero errors and
  ten known warnings about unused fragment outputs.

- The experimental recorder can resolve a whole graphics pipeline from the exact key built at
  the draw. Replay computes the matching layout and can then prepare later commands while the
  recorder resolves the queued bind in order. A native fixture checked copied keys, failed builds,
  mismatched layouts, suppression of all graphics draw forms, and recovery at a valid bind or
  command-buffer end.
- Four exploratory background RTX 4060 Ti replays used the same executable, shader preparation,
  textures and command deferral before the descriptor reuse fix in bug 60. Each started with an
  empty application pipeline cache and no saved history.
  Deferring pipeline creation shortened the longest gap in the first 20 seconds after board open
  from 688 to 567 ms, and from 628 to 587 ms in reverse launch order. The two enabled runs moved
  225 and 210 key binds to the recorder during this window. No pipeline binds failed, and all
  four runs recorded ten distinct shader misses. The later-play median was 16.67 ms in every run.
- On the reviewed build with the race fix, the same comparison measured 648 ms with synchronous
  pipeline creation and 600 ms with deferred creation. The recorder resolved 207 key binds in the
  entry window with no failed binds or skipped draws. Both runs reached the first-turn dice prompt
  and later frame intervals had a 16.67 ms median. A separate Khronos validation replay reached
  Galleria with zero errors, ten known unused-output warnings and no deferred bind failures.
  Keep the experiment opt-in while coverage expands.

- Optional Windows shader object preparation uses stable program keys and cached files already in
  RAM to create shader modules and descriptor set layouts on a worker. The regular lookup checks
  the translation chain before adopting a matching object. Missing files and failed speculative
  builds follow the usual lookup and translation path. A native fixture passed 20 runs covering
  duplicate requests, queue limits, foreground lock contention, failure recovery, chain replacement
  and worker shutdown.
- Four background replays on RTX 4060 Ti used the same final executable, prepared shaders and
  textures, file prefetch, and empty application pipeline caches without a saved history.
  The longest present gap in the first 20 seconds fell from 1,416 to 686 ms in the first pair
  and from 776 to 742 ms in the reverse-order pair. The same ten distinct shader misses were
  recorded in all four runs. Enabled runs used 226 and 209 prepared shader objects in the
  entry window, with no stale objects or queue drops. Later-play median intervals were
  16.67 ms in all four. Pipeline, upload and pool-copy times varied, so the full gap change
  cannot be attributed to shader preparation alone. Keep the option off by default.
- With a compatible local history and Khronos validation, the pipeline workers made 315 of 505
  listed pipelines and the shader worker supplied 16 objects by the end of the board-entry run.
  The replay reached Galleria and exited normally with zero validation errors and ten previously
  seen warnings about unused fragment outputs.
- A separate diagnostics-off Raceway replay with no saved pipeline history reached turn five, drew
  Yoshi and the three item balloons in colour, and continued to Bowser's dice prompt.

- A separate background profile used whole pipelines, shader file prefetch, prepared textures, and
  an empty application pipeline cache with no recorded pipeline list. The slowest entry frame took
  887 ms. Draw timing attributed 344 ms to pipeline lookup and creation, 135 ms to texture binding
  within descriptor setup, and 83 ms to flight recording. The separate shader totals recorded 17 ms
  in cache-file work and 54 ms in Vulkan shader setup. The run reached the turn-one dice prompt.
  An earlier profiling attempt stalled during startup and was excluded from board timing.
- Two diagnostics-off pairs then used the same rebuilt executable on RTX 4060 Ti, with those same
  preparation conditions. Vulkan's disable-optimization flag for whole graphics pipelines reduced
  the longest present gap in the first 20 seconds from 743 ms to 625 ms in the first pair and from
  761 ms to 749 ms in the reverse-order pair. Pipeline work on the corresponding slow frames fell
  from 278 ms to 250 ms and from 293 ms to 282 ms. All four replays reached the dice prompt and
  closed normally. During seconds 10 through 20, median present intervals were 16.67 ms in all
  four, and sampled median GPU time ranged from 3.04 to 3.17 ms per frame. The gain shrank to
  12 ms in the repeat, so the prototype was removed.

- Graphics pipeline libraries gave mixed results on RTX 4060 Ti. Four background replays used the
  same checkpoint, shader prefetch, prepared textures, and empty Vulkan pipeline caches. The first
  pair measured 0.86 s with whole pipelines and 1.06 s with libraries. Reversing the order on the
  cache-fix build measured 0.71 s with libraries and 0.81 s with whole pipelines. All reached the
  first-turn dice prompt. Keep the whole-pipeline path as the default and test pipeline preparation
  that works on a fresh install without replay history.

- The split shader timers attributed 1,521 ms of one cold slow frame to reading cache files and 62 ms to
  Vulkan shader setup. Windows now has an opt-in background file prefetch using the existing shader pairs.
- With the same prepared graphics data and no pipeline history, the longest gap in the first 20 seconds
  of board entry was 1.67 s with prefetch off and 0.87 s with it on. The reverse-order repeat on the same
  final executable measured 0.74 s with prefetch on and 1.88 s with it off. The prefetch runs loaded about
  125 MiB of files. In the first 20 seconds of the opening movie the largest gap ranged from 0.20 to 0.24 s.
  The remaining board-entry hitch and memory cost still need coverage across routes and GPUs.

- A matched diagnostic pair with the same shaders, texture pack and checkpoint started with empty driver
  caches. Loading only the local pipeline history built 315 pipelines ahead and reduced the longest
  archive-relative present gap from 2.08 s to 0.37 s. Both reached the turn-one dice prompt. This still
  requires history from an earlier run.
- In a separate cold diagnostic pair the main slow frame was 2.28 s with pipeline-history recording on
  and 2.22 s with recording off. Most time was inside indexed draws in both runs. This points away from
  history writes as the source of the hitch.
- Finer timing found 1.20 s inside flight recording, which asks for shaders before a draw looks them up.
  With the recorder off on the same build, that time moved into the draw's shader lookup (1.05 s) and
  the large gap remained. The next check is to separate cache file reads from Vulkan shader setup, then
  try preparing the slowest part before the first draw.

- On the RTX 4060 Ti, three diagnostics-off background replays used the same runtime, input route and
  expanded shader seed. The longest present gaps in the 20 seconds after opening the board were
  2,742 ms with empty texture and pipeline caches, 1,780 ms with warmed textures and empty pipelines,
  and 301 ms with both warmed. Each cache condition was tested once.
- The warmed runs started with the same 250-entry texture pack generated by the cold run. The final run
  also reused the cold run's driver cache and recorded pipeline list. It built 315 of 505 pipelines ahead.
  The other 190 required shaders absent from the startup cache. All three still logged the same 10
  distinct shader misses during the board window.
- The warmest replay reached the turn-one prompt with the board visible. Some small black silhouettes
  persisted in both turn-one captures after the live helper had published all ten missing entries.
  Compare the affected draws with the normal materials and check what the renderer actually loaded.
- Setup now generates the texture pack from the Galleria archive alone. It wrote 958 unique levels
  (56.7 MiB). The 218 overlapping entries in the 250-entry gameplay pack matched byte for byte.
  A second setup reused every level. Two replays with archive-built textures and cold pipelines
  measured longest present gaps of 1,878 and 1,759 ms. Texture worker waits on the slowest frame were 16 ms in each,
  down from 848 ms in the empty-pack control. Small black objects still appeared at the first turn.
  Parsing and cache creation also passed on the Raceway and Minigame Bay archives.
- Setup installed a local history of 508 pipelines recorded by the Vulkan branch. Both replays used the
  prepared shaders and textures with empty driver caches. Without the list, the longest Galleria entry gap
  was 1,636 ms. With the installed list, it was 327 ms and 318 of the 508 pipelines were built ahead.
  A separate legacy-list replay measured 356 ms with an empty driver cache. At turn one the black
  objects were still visible. The setup path requires a history from a prior run on a matching GPU profile.

### Bug 55: Raceway's turn-five item balloons can render black on Vulkan (partially addressed)

- A copied turn-five checkpoint reached Boo's item sequence and Bowser's dice prompt.
  The turn-five capture showed black item balloons while the course, karts, and HUD were shaded.
- The first 20 seconds after the Raceway archive opened had 17 distinct shader misses.
  All 17 matched shader records from two local archives. The full replay dumped 18 shader pairs
  and all translated successfully.
- Preparing `bd~bd00.nx.bea` and `chara~pc07.nx.bea` on top of the existing shader seed
  eliminated entry shader misses on the repeat. Yoshi and the balloons had colour at the same
  gameplay landmark. Use the archive preparation recipe when checking later turns. Default
  setup still needs enough archive coverage for the complete first-run route.

- The Raceway setup profile starts from the shared menu, board and character archives.
  The initial profile prepared all 17 misses from the earlier replay seed before launch.
  On a fresh graphics install it recorded 43 distinct misses in the first 20 seconds
  after board entry. Adding seven character archives brought the count to 12 on a repeat
  with the same save and a newly prepared texture pack. Miss sets differed between the
  two runs. Both closed normally and the repeat showed Yoshi's coloured balloons and
  CPU gameplay. The archive report associated five of the remaining misses with the
  star object archive.

### Bug 56: Windows preview updates miss newer Vulkan revisions

- The updater previously looked only for the standard ZIP name and ignored the suffix when comparing versions.
  Two previews on the same base version appeared equal, and a preview could be offered a newer standard build.
- The updater matches each install with its own package type. Preview packages use `x.y.z-preview.N`, and the
  version check includes the preview revision.
- A loopback release fixture confirmed that a preview accepts its newer ZIP even when the standard ZIP appears
  first. Older and cross-channel offers were ignored, a bad checksum left the install intact, and Undo restored
  the previous release files.

### Bug 57: a Vulkan startup failure leaves the player without a renderer choice in the launcher

- The preview launcher exposes the renderer under **Settings > Graphics**. It saves the choice in the game's
  `.ini` before the next launch. The Vulkan startup error points players back to this setting.
- Background tests log the startup error and return an exit code, so the failure can be exercised off-screen.
- On RTX 4060 Ti, an unavailable Vulkan device triggered the recovery message. Keyboard navigation in the launcher
  switched to OpenGL and the same executable started. Switching back to Vulkan after clearing the device override
  worked, with the other settings retained.

### Bug 58: experimental Vulkan pipeline cache can return a mismatched layout (fixed)

- Background preparation and gameplay can build the same entry. The experimental library path used
  separate cache writes for the pipeline and its layout. A competing whole pipeline could leave the
  linked pipeline's layout paired with it, or a reader could reach the entry between the writes.
- The cache now publishes the winning pipeline and its layout together. Any losing pipeline is
  released. Successful library parts notify the local driver cache writer, and the explicit renderer
  teardown releases the cached parts and their layouts after releasing the finished pipelines.
- A native fixture ran both publication orders, two concurrent publishers, failure recovery, an
  allocation failure followed by a retry, and teardown ordering. It passed 25 runs with Windows locks.
- With validation enabled on the RTX 4060 Ti, two workers built 315 pipelines from a previous play
  session before Galleria opened. The game reached the first-turn dice prompt and closed normally.
  The layer reported zero errors and ten warnings about unused fragment outputs. Earlier whole-pipeline
  runs reported the same warning. The empty-cache library run saved a 3.7 MB driver cache.

### Bug 59: Vulkan shader summaries omitted uniform-buffer texture bindings (fixed)

- The per-shader log counted reflected bindings into a table that ended before the uniform-buffer
  texture kind. Galleria uses that kind. The count could write beyond the diagnostic table.
- The summary now includes that kind, checks the kind and available output space, and starts with
  an empty string for shaders without bindings. A native fixture verified the count and output for
  a mixture of uniform-buffer textures, regular textures and unrecognized kinds.

### Bug 60: Vulkan pipeline statistics and descriptor reuse could race during background work (fixed)

- The replay sampled counters that pipeline workers could update concurrently. Pipeline capture keys
  also initialized on first use, which could happen on either thread. The replay lazily wrote a
  shader's descriptor reuse flag while pipeline preparation could be copying that shader.
- Pipeline counters now use atomic updates. The capture filter initializes before workers start,
  and descriptor reuse eligibility is computed once from shader reflection and inherited by variants.

### Bug 61: Cold Vulkan replays staged under the save library could lose live translation (fixed)

- The first board sweep replay opened the Raceway archive but drew only clears. The runtime
  logged that it could not find the live shader translator. The same build draws in place in
  the dedicated Vulkan install.
- The save-library replay directory sits beyond the runtime's checkout tool search. The
  replay preparation script now offers `-AtWorkRoot`, which stages a fresh save and runtime
  directly under the checkout's `_work` directory. The corrected cold replay started live
  translation, populated its own shader cache and rendered Wiggler's first turn.
- The replay tool also accepts `-Renderer opengl` or `-Renderer vulkan` to stage a comparison
  directly. It changes only the replay's INI, including when the source has no renderer key.
  Explicit Vulkan selection uses the placement needed by the live translator.

### Bug 62: Vulkan can stop presenting in the Balloon menu before Raceway resumes (open)

- The first cold background replay of the after-duel checkpoint stopped at 3,324 frames
  before opening the board archive. The watchdog reported no GPU submits in its sample,
  and the main guest thread was waiting on a condition variable. The window closed normally.
- OpenGL and a second cold Vulkan replay using the same executable and checkpoint entered
  Raceway. The repeat completed its last minigame and reached the awards. The trigger for
  the first stall remains unknown.

### Bug 63: first Vulkan Play waits several minutes for shader preparation (open)

- On Windows preview 1.0.7-preview.21 and the RTX 4060 Ti test system, Play took 330.5 seconds to open the
  game window from an empty shader cache. Setup processed 41 local archives for five profiles before
  starting the game. Repeat Play reused the cache and opened the window in about one second.
- The first-Play setup log reported 326.4 seconds across the sequential translation batches.
  The cache-reset run reported 170.5 seconds for the same 4,581 shaders. Time the translation
  and post-processing stages separately, then compare bounded parallel batches against the
  current output before changing the setup defaults.
- The Wiggler board archive opened 87.8 seconds into the separate gameplay replay, after the intro and
  timed menu navigation. Measure board loads separately from shader setup and navigation.
- Before enabling Vulkan by default, reduce the wait on the Play path. Measure time to the game window
  and to the first playable scene from a clean install and after a reset. Verify that faster preparation
  still draws the first-visit scenery and minigame pickers and preserves cancellation and OpenGL recovery.

### Bug 64: Vulkan can stall entering the first menus after shader preparation (open)

- On the RTX 4060 Ti, a replay started with the 4,581 shaders from the preview profiles and empty
  application pipeline and texture caches. The first menu stopped presenting for 13.65 seconds,
  from 32.06 to 45.70 seconds after launch. This happened after the game opened.
- The matching Vulkan slow-frame record reported 13.45 seconds in command replay, including 7.33
  seconds building pipelines. The archive-produced shader cache was already in place. A fixed input
  schedule reached the Balloon map but missed the planned Raceway entry.
- Reproduce with a fresh application pipeline cache and scene-driven inputs. Measure the pipeline
  work and the rest of command replay separately before choosing a fix. Keep this in-game stall
  distinct from the first-Play setup wait in bug 63.
- On a second replay with a freshly staged application cache, the longest initial menu gap in the same
  archive-relative window was 3.84 seconds. The scene-driven inputs reached Raceway afterward.
  Driver cache state was not verified across the two launches.
- A replay of the Raceway checkpoint compared three application cache states on RTX 4060 Ti, with
  the same 4,581 prepared shaders and no texture pack in each. The longest first-menu pause
  was 3.29 seconds with no history, 214 ms with the history alone, and 227 ms with history and
  the cache compiled during setup. Raceway entry measured 4.13, 1.03 and 1.15 seconds, respectively.
  Pipeline work accounted for 2.25 seconds on the first run's longest entry frame and was absent
  on the corresponding long frames when the history was supplied. Those frames still spent
  roughly 0.8 seconds preparing and uploading textures.
- Local setup combined the Plaza, Raceway and Bay histories and compiled 707 of 816 pipelines
  in 10.84 seconds. The cache used about 34 MiB. A later launcher smoke test built the same 707
  entries in 2.08 seconds and saved about 17 MiB. The remaining 109 graphics pipelines referenced
  137 shader keys absent from the archive-prepared profiles. The compiled cache shortened
  background prewarm in this comparison. Keep compilation opt-in pending repeats that establish
  a benefit over a history alone and confirm the remaining texture cost.
- Minigame Bay entry paused for 4.69 seconds with no history, 159 ms with the history alone and
  173 ms with history and the compiled cache. The fresh-cache pause included 3.56 seconds of
  pipeline work. The no-history and compiled-cache runs continued through Lumber Tumble results.
  Each condition was sampled once per route, and the system driver cache state could not be
  independently verified.

## 3. Features added

- The Windows playtest builder and background runner select the current branch's dedicated install.
  Existing test folders can still be selected explicitly for isolated runs.
- A completed isolated replay can be captured as a named, checksum-verified save-library checkpoint.
- A running background replay can receive a key or chord, write a source screenshot, or close through its own window.
- The Windows Vulkan preview launcher saves the **Settings > Graphics > Renderer** choice for the next launch.
- Optional load diagnostics report slow RomFS reads and pool setup, Vulkan work outside command replay,
  and the presenting thread's CPU time, waits and calls during long gaps. The focused trace records
  wakeup sources and samples the main thread around an archive load.
- The Vulkan replay timing tool compares completed replays over the same window after a named archive read.
- Windows Vulkan development setup can merge compatible local replay histories in priority order.
  The optional `--compile-vulkan-pipelines` step compiles their available pipelines before gameplay,
  using the local GPU and prepared shader cache. See the developer guide for the isolated setup command.
- Experimental setup accepts repeated `--prewarm-vulkan` archives and builds the local Vulkan shader cache
  from the player's RomFS. The opt-in step also runs for an already prepared game.
- Experimental setup accepts `--prewarm-vulkan-profile galleria`, `--prewarm-vulkan-profile lumber-tumble`, or `--prewarm-vulkan-profile raceway` for the route's local shader set. A profile can be combined with individual archives.
- Experimental setup accepts repeated `--prewarm-vulkan-textures` archives and builds the local
  texture pack from the player's RomFS with the runtime's conversion code.
- Experimental setup installs a local Vulkan pipeline history for the matching graphics configuration.
- Optional Windows Vulkan shader preparation uses stable registered keys to make shader modules and
  descriptor set layouts from files already in RAM. A completed object is adopted only after the
  regular shader cache confirms the same file pair.
- The shader archive coverage report uses a completed replay to suggest additional archives to prewarm
  and records which shader keys remain unmatched.

- Diagnostics for bug reports (bugs 33-34, issues #32 and #34):
  - Log header (`main.c` `log_header`): `system:` Windows build (and Wine), CPU, threads and RAM; `build:` the
    OpenJamboree release, game version and code from `openjamboree_build.json`; `started by:` RecompLauncher and its
    version or not; `settings changed from the defaults:` every `.ini` value that differs, without paths or names.
  - The previous run's log is kept as `<name>.prev.log` (`plat.c`), so starting again after a crash keeps its log.
  - `prepare.py` writes `<data>/setup.log` (and keeps `setup.prev.log`), with a header, each step and every line,
    and the traceback of an unexpected error.
  - Start screen **Report a problem** opens the issue form with `version`, `gpu` (the game log's `OpenGL:` line, else
    Windows' first display adapter) and `windows` filled in from the link, and shows the log in Explorer
    (`Jamboree.log`, else `setup.log`). The form explains `Jamboree.prev.log`, `setup.log` and crash dumps.
  - The video driver's own error and warning messages (GL debug output, notifications switched off at the driver):
    the first 20 errors and high or medium warnings go in the log, performance notes are only counted (NVIDIA sends
    "shader recompiled based on GL state" all the time), and the crash report gives the count and the last one.
    `SWR_GL_DEBUG=0` turns it off.
  - On graphics that aren't NVIDIA the log says it is untested, and the player gets a one-time note (a message box
    on its own thread that doesn't stop the game, once per graphics card, never in background tests).
  - `crash_dump=1` (`[Debug]`, off by default) writes `crash_<date>.dmp` next to the log on a crash: a minidump with
    the threads' stacks and registers and the program files loaded, no heap and none of the game's memory. It is
    the fallback when the log can't explain a crash; every crash report without it says how to turn it on.
  - Checks (background, RTX 4060 Ti): the header read `Windows 10.0 build 26300, 13th Gen Intel(R) Core(TM)
    i7-13700F, 24 threads, 31.8 GB RAM`, `OpenJamboree dev, game 1.1.0 (code 3d58c3215ca0e8e8)` and the changed
    settings; a second run kept the first as `Jamboree.prev.log`; a normal run logged no driver noise once
    performance notes were only counted; `SWR_CRASH_TEST=driver` with `crash_dump=1` wrote a 168 KB dump and logged
    it; `setup.log` held the whole refused-copy run and, for a simulated exception, its traceback and the plain last
    line. The untested-graphics note couldn't be seen on NVIDIA; the report form's values were checked against the
    registry and log (`NVIDIA GeForce RTX 4060 Ti/PCIe/SSE2, 4.6.0 NVIDIA 610.88`, `Windows 11 26H2 (build 26300)`)
    without opening the browser.

- Hotkeys tab in the F1 menu (`settings_ui.c`): the function key actions (screenshot, FPS limit, trace, record,
  full resolution capture, fast-forward, normal speed, Pro Controller / one Joy-Con, fullscreen), each with its key.
  Enter or A waits for a new key (Esc cancels, Backspace leaves it unbound), Left / Right step through the keys, and a
  key already used by another action swaps with the old one. Bindable: F2 to F12, Insert, Delete, Home, End, Page
  Up, Page Down, Pause, Scroll Lock (none of them game keys). F1 stays the menu's key. Saved as `key_*` under
  `[Hotkeys]` in the ini. Both backends map their key codes to `HK_*` and run `hk_action()`; the X11 backend also
  gained the one Joy-Con key. New action: normal speed (F10), `swr_speed_normal()` in `main.c`.
- The OpenJamboree logo (`docs/art/logo-512.png`) is the start screen's mark and the icon of `OpenJamboree.exe`
  (`launcher/app/icon.ico`) and of the game: `recompiler/switchrecomp.py` compiles `runtime/icon/openjamboree.ico` into the
  Windows runtime as icon resource 1 with `windres`, which the win32 backend already loads for its window, so
  `Jamboree.exe` shows it in Explorer, on its window and on the taskbar.
- `OpenJamboree.exe` start screen (`launcher/app`, laid out like mkw-recomp's launcher): Play, the controller,
  Settings (the main `.ini` options in three tabs), Game files (pick the `.nsp`/`.xci` or folder and `prod.keys`, then
  Set up or Build again with progress and details), Tools (back up saves, open the saves, game folder and log, desktop
  shortcut, update check, report a problem) and Quit. A newer GitHub release is offered at the upper right, the game
  files' state at the lower left. Mouse, keyboard (arrows, Enter, Esc, Q/E, F11) and XInput controller (D-pad, A, B,
  LB/RB). `--play` starts the game without it. A checkout is an install: `launcher/build_launcher.ps1` puts the exe in
  the project folder and the game goes in `recompdata/`.
- `tools/dev/playtest-build.ps1` builds the current Windows OpenGL checkout and updates `recompdata/game/Jamboree.exe` only
  after a successful compile. It stages the executable if the game is in use and keeps one rollback copy.
  Use `-ApplyPending` after closing the game. The developer guide describes the separate bundled launcher update.
- Shader inputs file (`shader_cache/shader_inputs_v1.bin`, bug 29): every new Maxwell shader's translation
  inputs are saved. At startup they are translated with the current runtime, and anything missing from the binary
  cache is precompiled in the background. Shaders seen before therefore don't load cold after a runtime update
  that changes the generated GLSL. The file holds guest shader code, so it stays local like the rest of `shader_cache`.
- `game_dump=` (new `[Game]` section in the game's `.ini`): exefs and romfs are read from the user's own extracted
  dump where it is. Saves, `sdmc` and fonts stay in `<name>_data/`. If neither `game_dump` nor `<name>_data/` has
  `exefs/main`, a folder picker asks for the dump (3 tries, then a clear error). The dump's `main.npdm` program id
  must match the recompiled code's title id.
- `switchrecomp.py --link`: recompile without copying exefs/romfs (5.4 GB), writes `game_dump=` into the `.ini`.
- Motion minigames (bug 19): **F9** switches controller 1 between a Pro Controller and one Joy-Con (R) held on its
  own, saved as `single_joycon=0/1` in the `.ini`. As one Joy-Con, the right stick (IJKL keys, or the mouse in mouse
  mode) tilts the controller up to about 60 degrees and the right stick button (**O** on the keyboard) shakes it.
  L/R press the Joy-Con's SL/SR, and the d-pad (arrow keys) moves its stick. When the game holds it sideways (menus,
  most minigames) the face buttons are mapped to where they sit on a sideways Joy-Con, so A stays A. F1 (the Controls tab) lists F9 and
  the new **U/O** stick-click keys.

- **F1** opens the settings menu over the game while it keeps running, so a change shows right away behind the
  lightly dimmed image. It is the only menu key; F2 is unassigned. The panel is drawn by the renderer inside the game window (`runtime/settings_ui.c`).
  The Hind font is rasterized with stb_truetype (`runtime/stb/`) into a premultiplied image, which is
  redrawn on a change and every 0.5 s for the status line, then blended over the dimmed game before each
  swap. It isn't a separate window, so it works the same in a window, in fullscreen and on Linux (X11). The
  backends only forward keys, the mouse and the controller. F3/F7 screenshots and F6 recordings read the
  game image, so the panel doesn't appear in them. Options are the resolution scale (25%, 50%, 75%, 100%, 125%, 150%, 200%, 250%, 300% and
  400%), shown with the size it renders at, plus dynamic resolution, the lowest dynamic scale, shadows and the FPS
  limit (30, 60, 90, 120 or unlimited, in that order; the ends don't wrap). 90 and 120 cap the images per
  second above the console's 60. The game keeps its normal speed at any limit: in a 3-second stretch of the Raceway
  intro, the camera moved the same distance at about 96 FPS uncapped as at 60. Each change is written to the `.ini` (`resolution`, `dynamic_resolution`,
  `dynamic_resolution_min`, `shadows`, `fps_limit`). Use Up/Down (or W/S) to select a row and Left/Right
  (or A/D) to change it. Enter, Space or X steps forward. F1, Esc, Backspace or Z closes the panel, and Esc
  never quits while it is open. On a controller, the D-pad or left stick moves, A changes and B closes. With the
  mouse, a click on the right half of a row raises its value and a click on the left half lowers it. A click
  beside the panel or on its footer closes it. Other function keys keep working. While the panel is open the game
  gets no input.
  - Tabs: **Controls** and **Graphics**. The menu reopens on the tab used last in the session. Q/E, Tab, L/R on a
    controller and a click on a tab label switch tabs.
  - The Controls tab replaced the separate Windows Controls dialog, which left fullscreen while open, ignored the
    controller and didn't exist on Linux. It has the right stick source (mouse or IJKL), mouse direction and mouse
    sensitivity (Windows only; the backend supplies these rows), smooth audio slowdown, and the keyboard and F-key list.
  - The rest of this entry describes the Graphics tab. With dynamic resolution on, the resolution scale is the
    ceiling, and lowering it now takes effect at once. Before, the scale stayed above a lowered ceiling until frame
    rate dropped. The resolution and texture filtering rows need the OpenGL renderer.
  - A resolution change is applied 0.3 s after the last change, so stepping through several values resizes the
    render targets once instead of at every step. This also applies to `resolution=` edits in the `.ini`.
  - The size shown next to the scale is the game's 3D scene size, which is the largest widescreen color render
    target, times the scale. Square targets are shadow maps. On Raceway the scene is 1920x1080 in both modes.
  - Video memory guard: once a second the runtime adds up the render targets that scale, at their 100% size, and
    asks the driver for the free video memory (`GL_NVX_gpu_memory_info` on NVIDIA, `GL_ATI_meminfo` on AMD). A scale
    is allowed if those targets fit with a reserve of 10% of video memory or 512 MB, whichever is larger. The panel
    won't step above that and notes the limit. A larger `resolution=` from the `.ini` renders at the largest scale
    that fits and logs why. The limit never drops below 100%. If the driver still reports out of memory while
    resizing, the runtime goes back to the previous scale and doesn't offer the larger one again in that session.
    Intel drivers don't report free memory, so there only the out-of-memory fallback applies.
  - Texture filtering (`anisotropic_filtering=0/2/4/8/16`): 0 keeps the game's own level. Other values raise
    mipmapped linear samplers to at least that level, capped by the driver. Existing samplers are updated on change.
  - FPS counter (`show_fps=1`): images on screen per second and average frame time, updated every 0.5 s in the window's
    top-left corner. It is green at 55 FPS and up, yellow from 28 and red below. It is drawn after the game image
    with a small built-in pixel font, so F3/F7 screenshots and F6 recordings don't include it.
- **F8** cycles the OpenGL fast-forward target between 1x, 2x and 4x. The window title shows the target. The runtime starts at 1x
  by default. The setting lasts for the session. F6 returns to 1x and locks the speed until recording ends.
  Faster speeds increase the live audio pitch. Guest rendering still runs on every game frame, while OpenGL
  window updates are paced at about 60 per second during fast-forward. Heavy scenes can run below the target.

## 4. Diagnostic switches added

- `NXRT_VK_DEFER=1` records Vulkan commands on a worker. With `NXRT_VK_DEFER_PIPELINES=1`, the worker
  can also create whole graphics pipelines from exact draw keys. With both options on,
  `NXRT_VK_DEFER_PIPELINE_WORKER=1` gives those keys to a bounded compiler thread. It is opt-in.
  Deferred pipeline creation starts disabled and uses the usual pipeline path with libraries,
  executable statistics or per-draw GPU checkpoints.

- `NXRT_VK_SHADER_PREPARE=1` enables the Windows shader object worker and file prefetch. Its log
  reports objects made, used, discarded after a cache change, and requests dropped at the limit.

- `NXRT_VK_PIXELTRACE=present,width,height,x,y[,mark]` reads a selected pixel after each eligible Vulkan draw
  in the following frame, with a limit of 1,024 samples. Combine it with a pass dump to resolve raw
  pixel values to the draw and shader key.

- The Vulkan control pipe's `texdump trace` command collects image dumps and a pass log from the same frame.
- Vulkan's existing `NXRT_VK_PASSDUMP` trace numbers draw attempts and reports skipped draws, shader
  keys, and whether sampled texture views were written or came from a reused descriptor set.

- Native Vulkan (bugs 37–38): `NXRT_TEX_ORDER=tx1` or `switch2` overrides the runtime's texture byte order selection for
  Vulkan texture I/O. `NXRT_VK_SHOT_WINDOW=1` adds a `.window.png` for the same present as each requested source capture.
| Env var | Effect |
| --- | --- |
| `SWR_TRACE_PRESENTS=1` | writes successful host present times to `host-presents.csv` on the log clock for OpenGL and native Vulkan |
| `SWR_LOAD_TIMING=1` | records slow RomFS reads and lock waits (25 ms), NVN pool initialization (5 ms), and Vulkan work outside replay on slow frames |
| `SWR_GUEST_TIMING=1` | records CPU usage and time in NVN and guest syscalls between the same thread's presents (50 ms or longer) |
| `SWR_GUEST_FOCUS=<RomFS path substring>` | traces main-thread waits after the first matching extracted RomFS read and samples the main thread on Windows |
| `SWR_DRAW_SYNC=1` (with `SWR_NO_GLQ=1`) | `glFinish` after every draw, logs each draw and the slow ones |
| `SWR_TEST_UI_DUMP=1` | 1.5 s after the F1 settings menu opens, saves the whole window as drawn to `captures/settings_window.ppm` |
| `SWR_TEST_FPS_DUMP=1` | with the FPS counter on, saves the window's top-left corner as drawn to `captures/fps_overlay.ppm`, rewritten each time the counter updates (a desktop capture of the background GL window is black) |
| `SWR_TEST_VRAM_FREE_MB=N` | tests the settings menu's video memory guard by pretending N MB of video memory is free |
| `SWR_SHP_MIN_SOURCE=N` | NVIDIA auto mode: send skippable compiles to helper processes only from N bytes of GLSL. The default is 0, so every skippable compile goes to a helper. The old behavior was 49152 |
| `SWR_CMP_LOG=1` | logs shader worker jobs. `try binary` is a cache attempt. Completion labels distinguish binary loads from source compiles |
| `SWR_IPC_LOG=1` | logs every IPC call and result except hid/audio/nvdrv |
| `SWR_GL_DEBUG=0` | turns off logging the video driver's own error and warning messages (on by default) |
| `SWR_CS_READBACK=persistent` / `=call` | how compute (and shader-written) results are read back (bug 34): from staging buffers mapped once at creation (`persistent`, the default outside NVIDIA) or by a driver call per read (`call`, the default on NVIDIA, then `SWR_GL_READBACK` applies) |
| `SWR_GL_READBACK=map` / `=get` | how buffers are read back from the GPU (compute results, texture reads; bug 34): mapping them (`glMapBufferRange`, the default outside NVIDIA) or `glGetBufferSubData` (the default on NVIDIA) |
| `SWR_VA_CHECK=1` / `=0` | the vertex input check (bug 34): asks the driver which vertex and index buffer is bound as each draw is set up, and binds the right one if not. On by default for the first 20000 checks on non-NVIDIA cards; `1` checks every draw on any card, `0` never |
| `SWR_CRASH_TEST=driver` | right after OpenGL starts, passes the driver a bad pointer, to check the crash report names the driver DLL and the OpenGL call (bug 34) |
| `SWR_TRACE_DYN=lo-hi,clo-chi` (hex) | logs each function in `[lo,hi)` the first time it's called through the dispatch table from a return address in `[clo,chi)` (calls between modules, e.g. `boot.nro` → main, main → sdk) |
| `SWR_OPEN_CONTEXT_USER=1` | acc:u0 131 answers with the user again (pre-bug-4 behaviour) |
| `SWR_BRX_DUMP=1` | with `no LDC found`, lists the 64 instructions before the BRX |
| (always) `shader: BRX at ...` | why a jump table couldn't be resolved |
| (always) `pause: N s without a new image` | every gap over 1.5 s between frames (loads, stalls), with its length |
| `SWR_SLOW_FRAME_MS=50` | report frame gaps over 50 ms in `performance.txt`, with time since launch, frame number, GPU-thread work and shader queue depth. Default is 120 ms, up to 300 reports per run |
| `SWR_TRACE_TIME=1` | logs every time service call (clock, time zone, shared memory) |
| `SWR_TRACE_FN=addr,...` | (existing) now also shows the 16 bytes at the first argument after the call, for out pointers |
| `SWR_INPUT_UNFOCUSED=1` | keys posted to the window count while it isn't in front (`run.ps1` sets it) |
| `SWR_NO_DEPTH_CLAMP=1` | ignore the viewport clip control and clip in z (pre-bug-7 behaviour) |
| `SWR_NO_SIDE_DRAWS=1` | drop draws without targets even when they write storage buffers (pre-bug-9) |
| `SWR_NO_ENTRY_FLUSH=1` | don't flush a held-back draw before reading a GPFIFO entry (pre-bug-9) |
| `SWR_VB_FULLCHECK=1` | hash every cached vertex/index/storage buffer on every use (finds stale buffer bugs) |
| `SWR_ZALWAYS_FS=<hash>` | draws with that fragment shader skip the depth test (tells a draw lost to depth from one with no pixels) |
| `SWR_TRACE_ON_FILE=<romfs path part>[@ms]` | F5 trace that long after a romfs file is first read (screens that are hard to time, e.g. a music file) |
| `SWR_TRACE_TEX=1` | F5 traces also save a thumbnail of every sampled RT at each draw (`dNNNN_texK.ppm`) |
| `SWR_PROBE_FS=<fs>[,<rt addr>]` | after each draw with that fragment shader, log the average colour of its target (and of the given RT) |
| `SWR_WATCH_RT=<w>x<h>` | log what happens to RTs of that size: created, parked, revived, cleared (with the clear's registers), dropped, freed; `SWR_WATCH_RT_TRACE=1` traces the frame after a second clear in one frame |
| `SWR_NO_ICON_SWAP=1` | disable position transforms for the button icon sheets and balloon confirm mask (bugs 11 and 22) |
| `SWR_BACKGROUND=1` | background test mode: the window sits past the right edge of all monitors, is never activated, has no taskbar or Alt+Tab entry; sound is silenced (still sent to the device so audio timing is unchanged); the real pad, mouse and keyboard are ignored, only posted keys count. F7 captures and logs work as usual. `run.ps1` sets it unless `-Foreground` |
| `SWR_SPEED=1`, `SWR_SPEED=2` or `SWR_SPEED=4` | startup fast-forward target on OpenGL, for scripted tests. Invalid values use 1x |
| `SWR_GL_UPLOAD_MS=N` | log queued `glCompressedTexSubImage2D` driver calls taking at least N ms in `Recomp.log`. Off by default. Use with `SWR_SLOW_FRAME_MS` for board-entry stalls |
| `SWR_MUTE=1` | silence only, everything else as normal |
| `SWR_SHOT8_EVERY=N[@s[,max]]` | an F7 capture every N presented frames, optionally from s seconds after the first frame and up to max captures (default 40, also subject to the shared screenshot budget) |
| `SWR_SHOT8_FLAG=N` | while `burst.flag` exists in the game folder, an F7 capture every N presents within the shared screenshot budget |
| `SWR_TEST_SHOT_LIMIT=N` | total automated F7 captures per launch (default 12, 0 to disable, maximum 3,000). Manual F7 and runner milestones still work |
| `SWR_TRACE_EVERY=N[@s[,max]]` | an F5 trace every N presents from s seconds, up to max (default one trace) |
| `SWR_TRACE_IMAGES=0/1` | omit or enable F5 image dumps. Background tests omit them by default. Draw logs, shaders and constant buffers are retained |
| (F5 trace) | line draws also list the line widths, the shader stage registers and the first 16 vertices' float attributes; every draw lists the provoking vertex |
| `SWR_AUDIO_STALL_AT=<s>` | test: pause the Windows audio device once after s seconds, to check that a stalled device doesn't freeze the game (bug 20) |
| `SWR_VIRTUAL_PADS=N` | test: players 2..N+1 get a connected controller that presses nothing, also in background mode, to check local multiplayer without controllers (bug 36) |
| (log) `input:` / `hid: controller N` | which gamepad became which player, disconnects, the players-with-a-controller mask, npads No2-No8 connecting and leaving (bug 36), and which player's layout the button icons show (bug 37) |
| `SWR_SINGLE_JOYCON=1` / `SWR_NO_SINGLE_JOYCON=1` | start controller 1 as one Joy-Con / never switch to it (bug 19) |
| `SWR_TRACE_FN_EVERY=N` | with `SWR_TRACE_FN`, also log every Nth call with the 0x60 bytes its first argument points to (sensor states). `SWR_TRACE_FN` now also logs each new return address after the first 8 calls |
| (log) `hid:` | controller applet calls with their arguments and caller chain, single Joy-Con mode on/off, Joy-Con hold type |
| `SWR_NO_STENCIL_VIEW=1` | read depth-stencil textures as depth even when the TIC asks for the stencil (pre-bug-18) |
| `SWR_KEEP_DRAWN_FS=<fs>` / `0` | which copy shader protects its RT from a clear later in the frame (bug 12); 0 = off |
| `_work/sdis.py <sh_*.bin>` | rough listing of a dumped shader (word index = `case N` in the GLSL, guards, CC tests) |
| (F5 trace) | each draw also lists scissor, clip control, depth bias, stencil function, vertex attribute formats; a skipped target-less draw lists its targets, stream-out state and storage writes and dumps its vertex shader |

Tools in `_work/`: `run.ps1` launches in the background unless `-Foreground` is given. It posts keys to the game
window with `Q+E` chords and `vk@ms` holds, uses the runtime's F7 capture for screenshots, and requests a normal exit
when time is up. It refuses to start while Recomp is running. Use `-GameDir` for a separate test install that links
the dump in place and uses its own save directory. Other tools in `tools/dev/`: `build.py` (rebuild the runtime, ~30 s), `tools_sym.py` (symbolize trace addresses) and
`replay.c` (replay one captured draw). The one-off helpers used for earlier bugs (`fn.sh`, `dynsym.py`, `stackdump.c`,
`resolve.py`, `glcompile.c`, `syms.py`, `thr.py`) are in the git history before the move to `tools/dev`.

## 5. What the finished product is

A Windows build that plays Jamboree from the user's own dump, without shipping anything of Nintendo's.

What the user does:
1. Dumps their own copy of the game (the base game; its code reads 1.1.0, title version 0) and `prod.keys` on their
   own Switch.
2. Unzips the release and runs `OpenJamboree.exe` (Game files on its start screen), or installs it from the Recomp
   Launcher. Either one runs
   `launcher/prepare.py`: it checks the `.nsp`/`.xci` with the keys in seconds, fetches GCC once, unpacks `exefs/` and
   `romfs/` into `recompdata/dump`, checks `exefs/main` against the supported code, and recompiles into
   `recompdata/game` (`--link`: the game reads the unpacked folder). An unpacked folder is used where it is.
3. Presses Play. Settings on the start screen or in `recompdata/game/Jamboree.ini`; saves in
   `recompdata/game/Jamboree_data/save/`.

Game version: the player's base `.nsp` unpacked to the same 1,539 RomFS files and byte-identical `exefs` as the
dump this port was made from (2026-11-29). Updates change `exefs/main`, so `prepare.py` refuses other code with a
message to leave the update out. The Fulixts/OpenJamboree fork targets the 2.3.0 update instead; supporting a newer
update means rechecking this port's version-specific fixes (bug 22's build-ID hooks among them) against its code.

What the distributed package contains (no game data, no game code):

| Ship | Why |
| --- | --- |
| `recompiler/` (`switchrecomp.py`, `a64.py`, `codegen.py`, `nxloader.py`) | the recompiler that turns the user's own exefs into a DLL locally |
| `recompiler/bin/runtime_win64_win32.exe` | the runtime (OS services, GPU → OpenGL, audio, video) with the fixes above |
| `runtime/` source, `LICENSE.txt`, `NOTICE.txt`, `README.md`, `docs/CHANGELOG.txt` | AGPL v3 requires the source; NOTICE requires the MZ Labs credit and startup screen |
| `recompiler/Install.bat`, `tools/get_deps.py` | downloads Python and GCC (+ g++) on the user's PC, hash-checked |
| `OpenJamboree.exe`, `launcher/`, `recomplauncher.json`, `python/` (embedded) | the start screen and the Recomp Launcher's setup step; reads the player's `.nsp`/`.xci` with their keys (LibHac) |
| `deps/tcc/` | small compiler fallback (LGPL) |
| `docs/JAMBOREE_PORT.md` | this file |

Never shipped (each one is Nintendo's work or derived from it):

| Do not ship | What it is |
| --- | --- |
| `Recomp/exefs/`, `Recomp/romfs/`, `Recomp/control*` | the dump itself (code, 5.4 GB of assets, icon) |
| `recompdata/` (`dump/`, `game/`), `games/` | the unpacked dump, the built game, the user's saves |
| `*_code.dll`, `*_build/` | the game's code translated to C and compiled: a derivative of the game's code |
| `games/shader_cache/`, `games/captures/`, `games/*.log`, `threads.txt`, dumped `shader_*.glsl` | the game's shaders, frame dumps, logs |
| `*.hints` | addresses inside the game's code (generated per user) |
| Nintendo fonts, keys, firmware | never needed: the runtime has its own font fallback |

Rule: everything the game needs is read from the user's own dump at build or run time. A release must pass a check
that no file in it came out of the dump (`.gitignore` here already excludes `recompdata/`, `games/`, `deps/`).

## 6. Files needed at run time (per user install)

```
<Game>.exe                 runtime (copy of recompiler/bin/runtime_win64_win32.exe)
<Game>_code.dll            built locally from the user's exefs
<Game>.ini                 options; [Game] game_dump= points at the user's dump
<dump>/exefs/main, main.npdm, rtld, sdk, subsdk0           user's dump (read in place)
<dump>/romfs/...           user's dump: Archive/, movie/, nro/ (boards + minigames), stream/, boot.nbinit, ac.nx.archiveconfig
<Game>_data/control.nacp, icon_AmericanEnglish.dat         title and icon for the tool (copied, user-local)
<Game>_data/save/          created by the game
```

Note: the minigames and boards are NROs in `romfs/nro/NX_Release/`. The recompiler compiles them too
(`nxloader.romfs_nros`), so the romfs NROs are part of the code build input as well.

## 7. Playtest log (found, not all fixed yet)

- 2026-12-06, background Vulkan on RTX 4060 Ti: the opening played, Q+E advanced to player count, and the Tegra X1 byte
  order cleared the repeating gaps in the title logo, player-count text, and menu background. After player count, the
  replay showed a black picture with the skip prompt, then reached Mario Party's Offline Data menu around 99 seconds.
  Baseline and both rebuilt test processes closed normally. OpenGL also reached player count and exited with code 0,
  and its title capture confirmed the missing Vulkan backdrop. See bugs 36–39.
- 2026-12-06, background Vulkan bindless follow-up on RTX 4060 Ti: the title sky, balloons and characters rendered.
  The replay reached Mario Party's Offline Data menu with the blurred scenery behind the selection panel. All four
  1280×720 source/window capture pairs matched byte for byte and the process exited normally.
- 2026-12-06, background Vulkan board resume on RTX 4060 Ti: the copied checkpoint entered Roll 'em Raceway.
  The first CPU turn showed the HUD while shaders translated. A later CPU dice roll showed the track and kart.
  See bug 40.
- 2026-12-06, paired warm-cache Vulkan Raceway resumes on RTX 4060 Ti: both rendered the first turn from the same
  checkpoint. Missing-target skips fell from 16 per frame to zero after allowing empty color slots. See bug 41.
- 2026-12-06, paired cold and prewarmed Vulkan Raceway resumes on RTX 4060 Ti: the first-turn course and kart
  were visible at present 4,900 with prewarming. The cold capture at that present showed the HUD and dice over
  black. The two runs exited normally. See bugs 40 and 44 for the shader skips and the remaining entry stall.
- 2026-12-06, four Vulkan Raceway texture-pack replays on RTX 4060 Ti: the course, karts and turn HUD rendered
  on entry with both pack conditions and prewarmed shaders. All four runs exited normally. See bug 44 for
  archive-aligned present gaps and ASTC timings.
- 2026-12-06, four Vulkan Raceway pipeline-cache replays on RTX 4060 Ti: a seeded pipeline list shortened the
  entry hitch. The longest present gap fell from 1,067 ms with both seed files absent to 276 ms
  with both loaded. See bug 46 for the conditions and individual results.
- 2026-12-06, background Vulkan Raceway with an ASTC pack in RAM on RTX 4060 Ti: the copied checkpoint
  opened the board and the runner closed with exit code 0. The first entry texture report served all 240
  pack hits from RAM. The same-build disk control also completed. See bug 47 for the comparison.
- 2026-12-06, background Vulkan Minigame Bay on RTX 4060 Ti: the copied Minigame Bay save reached Free Play, selected
  Lumber Tumble, played a round and returned to the Free Play results menu. Several scenes rendered partially black
  while shaders translated. Later captures showed the bridge and water during the round. The missing-target counter
  stayed at zero through the replay.
- 2026-12-06, Vulkan Minigame Bay prewarm on RTX 4060 Ti: the two 115-second runs opened the same Bay archive
  around 82 seconds. The capture at present 4,900 shows Free Play characters over black with the empty shader
  cache, and Bay scenery during the prewarmed entry transition. Final cumulative missing-shader skips were
  1,707,890 cold and 1,169 prewarmed. The prewarmed count stayed at 1,169 from before the archive open through
  exit. Both runs exited normally. The retry used extra intro-skip inputs and overlapped other game sessions,
  so its timings are unsuitable for a frame-time comparison.
Everything seen in manual and scripted play goes here first, fixed or not, so nothing gets lost.

| Date | Where | What | State |
| --- | --- | --- | --- |
| 2026-12-16 | Local Vulkan pipeline preparation (RTX 4060 Ti, background) | Tested no history, history alone, and history plus a setup-compiled cache on the same Raceway and Bay checkpoints. All Raceway runs reached turn five. The no-history and compiled-cache Bay runs reached Lumber Tumble results. The history captured most of the observed entry gains. Texture preparation remained the largest part of the Raceway hitch. | Opt-in development setup verified on one GPU. Repeats, missing shader coverage, and the setup delay remain open. |
| 2026-12-16 | NVIDIA cross-renderer timing baseline (RTX 4060 Ti, background) | Captured Raceway turn five, Minigame Bay and active Lumber Tumble through results, and Party Plaza by Guide Toad. A prepared Vulkan run caught a 13.65-second first-menu pause, and the recovery reached the board using scene cues. Prepared first visits paused for 4.86 seconds entering Raceway and 5.13 seconds entering the Bay. Vulkan cache repeats cut both entry gaps below 300 ms. On foot in Party Plaza, the longest gap in the paired ten-second first-run samples was 27 ms on OpenGL and 18 ms on Vulkan. | The milestone has an observed NVIDIA baseline. Release-grade repeats, memory measurements, and other GPUs are still open. |
| 2026-12-16 | Roll 'em Raceway turn five, shared timing trace (RTX 4060 Ti, background) | Four runs used the same runtime, checkpoint, and input schedule. Both renderers reached Bowser's turn and drew the course. Each renderer ran once with a fresh replay cache and once with its cache retained. The first Vulkan run skipped scenery draws during entry. The Vulkan repeat drew the board and showed a longer gameplay pause than the OpenGL repeat in the sampled window. | Cross-renderer timing verified on one route. Release comparison and treatment of remaining hitches are open. |
| 2026-12-16 | Windows Vulkan preview 1.0.7-preview.21, Mega Wiggler's Tree Party (RTX 4060 Ti, background) | First Play prepared 4,581 shaders from 41 archives and reached the game window in 5 minutes 31 seconds. Wiggler's terrain, water and first-turn minigame picker backdrop were visible. Repeat Play skipped preparation. A reset of the published cache rebuilt the full shader set. A missing archive stopped Vulkan setup, and OpenGL then started cleanly. | Packaged first Play, repeat Play, cache reset and OpenGL recovery verified on RTX 4060 Ti. |
| 2026-12-11 | Raceway shader object preparation (RTX 4060 Ti, background) | The prepared shader and texture caches started with an empty application pipeline cache and no saved history. The replay drew the turn-five item balloons and continued to Bowser's dice prompt. | Second route verified with shader preparation enabled. |
| 2026-12-14 | Goomba Lagoon turn-two High Tide (RTX 4060 Ti, background) | Vulkan played the first board minigame and returned to the board at High Tide with water, platforms and a playable turn-two prompt visible. OpenGL restored the captured turn-two save and drew the same tide state during CPU movement. | Turn-two High Tide and checkpoint restore verified. The tide-change animation still needs a matched capture. |
| 2026-12-15 | Mega Wiggler's Tree Party picker, minigame and Big Move (RTX 4060 Ti, background) | A fresh Vulkan shader cache drew the first-turn picker. The replay finished Sled to the Edge, returned to the board and showed Wiggler's Big Move. OpenGL reopened the resulting turn-two checkpoint. | Third prepared picker and Wiggler's board event verified. The Big Move captures came from different turns. |
| 2026-12-15 | Goomba Lagoon turn-two picker (RTX 4060 Ti, background) | Both runs restored the same checkpoint. The old shader profile drew players over black. Adding only the resident archive drew the island behind the lineup. Both opened the selected minigame archive. | Verified the prepared picker backdrop on a second board. The minigames differed between replays. |
| 2026-12-15 | Raceway picker on fresh Vulkan setup (RTX 4060 Ti, background) | The old setup drew a black picker backdrop. A repeat with just the two missing shaders prepared drew the 1-vs-3 backdrop. An empty-cache setup using the updated archive profile also drew it in the four-player lineup and opened Stamp Out! | Prepared restart and first-visit picker passed on the tested checkpoint. |
| 2026-12-14 | Full Raceway party (RTX 4060 Ti, background) | Started a new 10-turn party in a copied Offline Data slot. The normal Play prompt restored the same party at turn two, then at turn nine after the test timer elapsed. It returned from Peach's Day Off, finished Sled to the Edge, and showed the winner, Star Graph and detailed results. Finishing awarded 1,000 Party Points, one achievement and Pro Rules, then returned to the Mario Party menu. After a clean close and reopen, the player returned to Party Plaza and saw First-Time Partygoer in Data House. The rewards track showed 1 of 50 rewards and the first rank-up at step 10. | Full-party, save-and-restart and achievement persistence verified. The first rank-up and board unlocks remain open. |
| 2026-12-14 | Raceway prepared finale (RTX 4060 Ti, background) | Archive-prepared Vulkan drew the coin award scenery. The 1-vs-3 final picker still had a black backdrop, with no missing shader keys in its logged selection window. Cookie Cutters played to completion, and the results included the winner, Star Graph, Bonus Stars and Spaces Visited. | A same-checkpoint OpenGL replay drew the track at the equivalent 1-vs-3 lineup. The Vulkan backdrop is still open. |
| 2026-12-14 | Raceway party results (RTX 4060 Ti, background) | One Vulkan replay stopped in the Balloon menu. OpenGL and a cold Vulkan repeat resumed the same checkpoint. The repeat finished Domination, drew the winner and rendered the results Star Graph with final bonus-star steps. | Vulkan results verified from turn 10. The Balloon stall, the picker backdrop and progression after results remain open. |
| 2026-12-13 | Raceway late-turn checkpoints and finale route (RTX 4060 Ti, background) | Both renderers drew Bowser at the last-turn coin award. Cold Vulkan showed black karts and finish-line scenery that drew later. Vulkan played All the Marbles and returned to the board. OpenGL restored a captured late-turn save and advanced through the last minigame to the winner announcement and Star Graph. | Captured private late-turn saves. A save taken during the ceremony restored Peach's earlier board turn. Vulkan party results and normal rank progression remain open in this run. |
| 2026-12-13 | Galleria first played turn and Wiggler crossing (RTX 4060 Ti, background) | Galleria reached CPU play after Waluigi completed his first turn on OpenGL and Vulkan. Cold Vulkan had black surfaces at the dice prompt. A local archive-prepared shader cache drew the floor, paths and fountain at that prompt. A Wiggler retry showed Koopa crossing Wiggler, with the spaces and terrain visible. | Wiggler's Big Move animation, Galleria's other board effects, and the three locked-board routes remain open. |
| 2026-12-13 | Goomba Lagoon board sweep and first-visit shader preparation (RTX 4060 Ti, background) | OpenGL and cold Vulkan reached the player dice prompt. Cold Vulkan showed black water and missing scenery early in turn one. Archive-prepared Vulkan drew the first CPU turn in Wiggler and Goomba, with no prior replay shader cache. The prepared Goomba run logged zero validation errors and ten known warnings. | Sweep the locked boards and match the Wiggler move and Goomba tide effects. |
| 2026-12-12 | Initial Vulkan board sweep (RTX 4060 Ti, background) | Paired Mega Wiggler's Tree Party and Roll 'em Raceway routes reached first-turn CPU actions. Cold Vulkan had black terrain during initial gameplay and recovered by the player dice prompt. A Wiggler repeat using the local shader cache drew the ground during the first CPU turn. | Continue the sweep and verify normal first-visit shader preparation. Fixed isolated replay staging in bug 61. |
| 2026-12-12 | Galleria and Raceway draw pipeline worker (RTX 4060 Ti, background) | Four matched Galleria runs reached the first-turn dice prompt. The worker shortened the longest gaps from 790 to 569 ms and from 659 to 616 ms in reverse launch order. Khronos validation reached Galleria with zero errors and ten known warnings. Raceway reached Bowser's turn on turn five with 580 worker results and no failed deferred binds or skipped draws. | Startup without deferred pipeline creation fell back cleanly. The worker remains opt-in. |
| 2026-12-11 | Galleria and Raceway deferred graphics pipelines (RTX 4060 Ti, background) | Both Galleria runs on the reviewed build reached the first-turn dice prompt. The longest entry gap went from 648 to 600 ms. A separate validation replay reached Galleria with zero errors and ten known warnings. Raceway reached Bowser's turn on turn five with no deferred pipeline failures. A recorder-off startup used synchronous compilation and exited normally. | The pipeline option remains disabled by default. |
| 2026-12-11 | Galleria shader object preparation (RTX 4060 Ti, background) | Four matched runs reached the first-turn dice prompt. With preparation enabled, the longest present gap was 686 ms versus 1,416 ms, then 742 ms versus 776 ms in reverse order. A separate run used both background workers and reported zero validation errors and ten known warnings. | Shader preparation stays opt-in while pipeline cost and broader hardware coverage remain open. |
| 2026-12-11 | Galleria ASTC pack (RTX 4060 Ti, background) | Four preload-comparison replays and two rebuilt-runtime replays reached the first-turn dice prompt. RAM cut pack work and ASTC joins in both measured pairs, while the longest present gap varied. A separate RAM validation replay reached Galleria with zero errors and ten known warnings. | Direct compact expansion verified. The RAM preload remains optional. |
| 2026-12-10 | Galleria whole pipelines (RTX 4060 Ti, background) | A diagnostic run attributed 344 ms of an 887 ms entry frame to pipeline lookup and creation. With diagnostics off, disabling optimization shortened the longest gap from 743 ms to 625 ms, then from 761 ms to 749 ms in the reverse-order pair. All four reached turn one. | Prototype removed after the repeat showed only a small gain. |
| 2026-12-10 | Galleria pipeline libraries (RTX 4060 Ti, background) | Four diagnostics-off replays with shader prefetch reached the turn-one prompt. The library path took 1.06 s versus 0.86 s in the first pair and 0.71 s versus 0.81 s in the repeat. A separate run prebuilt 315 pipelines with validation enabled and reached turn one with zero errors and ten known unused-output warnings. | Cache race fixed. Whole pipelines remain the default. |
| 2026-12-10 | Galleria shader file prefetch (RTX 4060 Ti, background) | With fresh pipeline caches and diagnostics off, the longest board-entry gap fell from 1.67 s to 0.87 s. The reverse-order repeat measured 0.74 s with prefetch and 1.88 s without. The four runs reached the turn-one dice prompt and closed normally. | Opt-in improvement verified for this route and GPU |
| 2026-12-10 | Raceway shader file prefetch (RTX 4060 Ti, background) | The same executable prefetched 1,115 pairs using about 66 MiB of cached files. The checkpoint resumed turn five, drew Bowser's dice sequence, and exited normally. | Gameplay smoke check passed |
| 2026-12-10 | Galleria entry hitch (RTX 4060 Ti, background) | Matched diagnostic replays reached the first-turn dice prompt. With no driver cache, local pipeline history shortened the longest measured gap from 2.08 s to 0.37 s. Turning off the flight recorder moved about a second of work into the draw's shader lookup. | First-use shader work identified |
| 2026-12-10 | Packaged Galleria and Lumber Tumble profiles (RTX 4060 Ti, background) | Four runs compared the previous and updated previews with the same checkpoints, fresh graphics state and matching texture preparation. Galleria reached the turn-one dice prompt in both. The Lumber Tumble runs drew the bridge, characters and water and reached Free Play results. Entry misses fell from 70 to 10 in Galleria and from 46 to nine in Minigame Bay. | Package setup profiles verified. Galleria's first large entry hitch remains |
| 2026-12-10 | Clean Windows Vulkan preview install (RTX 4060 Ti, background) | Setup fetched its dependencies, recompiled from the player's extracted copy in place, and prepared 2,284 shader pairs and 1,204 texture levels. Repeat setup reused the game module. The fresh install drew the opening movie on Vulkan and closed normally. | First setup and launch passed without developer tools on `PATH` |
| 2026-12-10 | Windows Vulkan preview upgrade, Undo and recovery (RTX 4060 Ti, background) | A loopback release feed supplied preview.5 to a built preview.4 install. Setup refreshed the runtime without recompiling the game. An unavailable GPU forced the startup error, and the launcher setting restored OpenGL play. Switching back to Vulkan and undoing the update preserved the copied saves and other settings. | Packaged update and renderer recovery verified |
| 2026-12-10 | Windows Vulkan preview, Roll 'em Raceway (RTX 4060 Ti, background) | The unpacked launcher reused the local recompiled game module and prepared 2,284 shader pairs and 1,204 texture levels. The packaged game resumed turn five, drew Bowser and the course in colour, and translated runtime misses without developer tools on `PATH`. | Packaged graphics setup and gameplay passed |
| 2026-12-07 | Minigame Bay, Lumber Tumble (RTX 4060 Ti, background) | The first run reached the Free Play picker. An extended replay played Lumber Tumble with the course and characters visible and returned to the Free Play results menu. | Gameplay and results verified |
| 2026-12-07 | Roll 'em Raceway, turns 1, 5 and 10 (RTX 4060 Ti, background) | Three separate checkpoints reached gameplay. Turn five showed black item balloons with the original replay cache. Preparing two archives restored Yoshi and the balloons on repeat and reduced the first 20 seconds of entry misses from 17 to zero. | Later turns verified and archive preparation reproduced (bug 55) |
| 2026-12-07 | Roll 'em Raceway, fresh graphics setup profile (RTX 4060 Ti, background) | Development setup prepared 2,284 shader pairs and a texture pack with the expanded profile. The turn-five entry recorded 12 distinct shader misses, down from 43 with the first profile. Yoshi and the balloons rendered in colour, and Bowser's turn continued. | Development first run verified for this route. Broader coverage remains open (bug 55) |
| 2026-12-07 | Lumber Tumble, fresh graphics setup profile (RTX 4060 Ti, background) | Setup populated a fresh shader cache and texture pack. With no saved pipeline history, normal Vulkan play drew the arena and reached Free Play results. The live translator published all 11 shader entries missed during the minigame window. | Development first run verified for this route. Bay entry coverage remains open (bug 51) |
| 2026-12-07 | Minigame Bay, prepared Lumber Tumble shaders (RTX 4060 Ti, background) | Between the same archive and results landmarks, misses fell from 122 to seven after archive preparation. The run reached Free Play results and reported zero Vulkan validation errors. | Archive coverage improved on this route. Clean setup and seven misses remain open (bug 51) |
| 2026-12-07 | Minigame Bay, Lumber Tumble validation (RTX 4060 Ti, background) | Bay loaded, Lumber Tumble played through to the Free Play results screen, and validation logged zero errors. The replay still recorded 122 distinct shader misses after the minigame archive opened. | Validation passed for this route. Archive coverage remains open (bug 51) |
| 2026-12-07 | Roll 'em Raceway, turn-five validation (RTX 4060 Ti, background) | The prepared-cache replay resumed the turn-five checkpoint and ran through Bowser's Double Dice and red-space stop. Vulkan validation logged zero errors. | Validated on this route |
| 2026-12-07 | Rainbow Galleria, missing vertex outputs (RTX 4060 Ti, background) | The original replay reported two shader-stage linking errors. The candidate supplied the default varying in each pair and logged zero linking errors with the same validation layer. A separate run created both pipelines live and reached the turn-one dice prompt with the fountain shading intact. | Stage-link check passed on this route. Broader validation remains open (bug 52) |
| 2026-12-07 | Rainbow Galleria, integer texture reads (RTX 4060 Ti, background) | The runtime selected all six integer-fetch variants from the original shader cache and the validation replay logged no sampled-image format mismatch. A normal replay rebuilt all six from a setup-installed pipeline history and reached the turn-one dice prompt with the fountain characters and planter shaded. | Texture-read check passed. Two stage-interface reports remained in this run (bug 52) |
| 2026-12-07 | Rainbow Galleria, integer output and archive-only cache (RTX 4060 Ti, background) | Validation stopped reporting the integer-attachment writer mismatch. Ordinary and archive-only replays kept the cube-view fix visible at the turn-one dice prompt. The archive-only run logged 10 distinct entry shader misses. | Writer fixed. Integer fetch, stage-interface and first-run gaps open in this run (bugs 52–53) |
| 2026-12-07 | Roll 'em Raceway, cube-view regression (RTX 4060 Ti, background) | The same Vulkan build resumed Raceway. The first-turn capture showed the karts, characters, course and HUD while Bowser took his turn. The replay exited normally. | First-turn smoke check passed |
| 2026-12-07 | Rainbow Galleria, cube lighting views (RTX 4060 Ti, background) | Matched OpenGL and Vulkan draws by shader instructions and compared their lighting inputs. With regular shaders, the candidate restored shading on the fountain Toad, Boo and the planter at the turn-one prompt. | Black materials fixed on this replay. Lighting parity and first-run checks open (bug 52) |
| 2026-12-06 | Rainbow Galleria, intermediate lighting probes (RTX 4060 Ti, background) | Three isolated replays captured the same turn-one pixel and exited normally. The base colour was present at the final calculation. Both lighting terms and both incoming accumulators read zero, and a zero mask skipped the second lighting loop. | Compare the light-list inputs on OpenGL (bug 52) |
| 2026-12-06 | Rainbow Galleria, fragment sample probe (RTX 4060 Ti, background) | Three replays reached the dice prompt and exited normally. The neutral 3D lookup trial left the Toad black. Both probes returned a coloured base texture sample, and the unmarked probe showed the Toad in colour. | The ordinary material shader still needs investigation after the texture sample (bug 52) |
| 2026-12-06 | Rainbow Galleria, Toad pixel trace (RTX 4060 Ti, background) | Three replays reached turn one and exited normally. An opaque draw wrote black at the selected point before post-processing. The draw bound a null view for a 3D texture whose registered source was 2D. | Exact draw identified, texture view behavior open (bug 52) |
| 2026-12-06 | Rainbow Galleria, indexed Vulkan texture arrays (RTX 4060 Ti, background) | Both replays reached turn one and Vulkan filled the previously unwritten texture arrays. The black material regions remained visible. | Indexed binding support verified, visual issue open (bug 52) |
| 2026-12-06 | Rainbow Galleria, warmed Vulkan and OpenGL turn-one comparison (RTX 4060 Ti, background) | Vulkan still showed black material regions with no shader, pipeline, or target skips in the captured frame. OpenGL drew the affected characters and planter in color. | Missing texture-array bindings are the next lead (bug 52) |
| 2026-12-06 | Rainbow Galleria, setup-installed Vulkan pipeline history (RTX 4060 Ti, background) | Both replays reached turn one. With the driver cache empty, the longest entry gap went from 1,636 ms without a list to 327 ms with the setup-installed history. Some small objects still rendered black. | Pipeline history verified on the tested hardware (bug 54) |
| 2026-12-06 | Rainbow Galleria, archive-prepared Vulkan textures (RTX 4060 Ti, background) | Both runs reached the turn-one dice prompt. The setup-made pack brought the longest entry gaps to 1,878 and 1,759 ms with cold pipelines, compared with 2,742 ms with both caches empty. Small black objects remained visible. | setup texture pack verified in play (bug 54) |
| 2026-12-06 | Rainbow Galleria, expanded archive shaders and warm cache comparison (RTX 4060 Ti, background) | Three replays reached the board and exited normally. Same expanded shader seed, with 10 distinct entry misses in each. The longest gaps were 2,742 ms with empty caches, 1,780 ms with textures warmed, and 301 ms with textures and pipelines warmed. The warmest run still showed small black silhouettes. | texture and pipeline preparation both matter on this route (bug 54) |
| 2026-12-06 | Rainbow Galleria, archive-prepared Vulkan shaders (RTX 4060 Ti, background) | The runtime used the shader cache built from four local game archives and started with empty texture and pipeline caches. The turn-one capture showed the floor, paths and fountain, with some smaller objects still black. The largest entry pause was 2,555 ms and the run exited normally. | archive preparation verified; first-run coverage and loading open (bug 53) |
| 2026-12-06 | Rainbow Galleria Vulkan resume (RTX 4060 Ti, background) | Offline Data slot four opened the Galleria archive and reached the turn-one dice menu. The early turn capture showed black scenery, and the later capture showed the floor, paths and fountain. The longest entry gap was 1,133 ms. | board smoke check reached turn one; first-load visuals and timing open (bug 52) |
| 2026-12-06 | Warm Vulkan Raceway, repeat timing (RTX 4060 Ti, background) | Identical warm cache seeds and diagnostics off. The original control/update pair measured 291/268 ms, and the pair repeated in reverse order measured 286/295 ms. The updated build drew turn one. | redundant work removed, longest pause still varies (bug 50) |
| 2026-12-06 | Minigame Bay first-use and warm Vulkan entry (RTX 4060 Ti, background) | With prewarmed shaders and empty texture and pipeline caches, the Bay opening and Free Play scenes drew, and the longest entry gap was 1,544 ms. The warm replay reused Bay's own caches and measured a 174 ms gap. Both exited cleanly. | entry smoke check passed; first-use pause open (bug 51) |
| 2026-12-06 | Warm Vulkan Raceway, focused trace and texture staging (RTX 4060 Ti, background) | Two traced runs identified repeat wakeup sources and later game CPU and texture hotspots. One matched diagnostics-off pair measured 291 ms before and 268 ms after. The updated build drew the first-turn sequence and still showed the known black crowd silhouettes. | texture scan fixed (bug 50); repeat timing and investigate the remaining pauses and crowd |
| 2026-12-06 | Warm Vulkan Raceway, guest timing (RTX 4060 Ti, background) | Both timed replays found about 150 ms of waits just after archive open and a CPU-heavy pause a moment later. The diagnostic-off replay showed the first-turn HUD and player prompt, with a longest entry gap of 286 ms. | two pause sources narrowed down (bug 49) |
| 2026-12-06 | Warm Vulkan Raceway entry (RTX 4060 Ti, background) | Same route and cache seeds in the controls and updated build. Pool changes fell from about 31 ms to 3 ms on the early entry frame. The course drew through the first-turn sequence. Some black crowd silhouettes appeared in both captures. The longest pause remained about 0.3 s. The updated build also opened the board and exited cleanly with diagnostics off. | ordered registration verified (bug 48); larger pause and crowd rendering still open |
| 2026-12-03 | Release 1.0.3 (background) | Built from a fresh clone of `main` at a300468 (38.1 MB, 752 files, no game files, keys, logs or personal paths). Unzipped into an empty folder, `OpenJamboree.exe prepare` built the game from the owner's `.nsp` in 16 minutes, wrote `recompdata/setup.log`, and the marker says release `1.0.3`, game 1.1.0. The game booted into the intro movie in background mode, with the new log header (`build: OpenJamboree 1.0.3, game 1.1.0 (code 3d58c3215ca0e8e8)`) and no driver messages. GitHub's `digest` for the uploaded zip matched its local SHA-256 (4778272225b8...), and `OpenJamboree update` from that install reported "You have the latest version (1.0.3)". | works |
| 2026-12-07 | Balloon map FPS (owner, then background, bug 38) | Owner: 60 FPS up to the Plaza, 40-45 on the Hot-Air Balloon map and after, at any resolution, on the multi-controller branch build. Background replays: every build (branch, `main`, the 2026-11-26 reference) lands on either 60 or ~49 per run; `fps_limit=0` gives ~49 every time. Older than local multiplayer, not fixed |
| 2026-12-07 | Several controllers (owner, physical) | Owner: with two controllers paired, each one now plays as its own player ("Separate controllers are now working properly"). After a restart the Hot-Air Balloon map held 60 FPS (bug 38 is intermittent per launch). | works (M20) |
| 2026-12-06 | Several controllers (background, bug 36) | Owner: with several controllers paired, the game saw them all as one player. After the fix, from the `raceway-turn-02` checkpoint with `SWR_VIRTUAL_PADS=3`, picking 4 on "How many people will play on this system?" showed a controller with player lights 1-4 on each card and went on to the four-player "Change guest settings?" screen; the log listed controllers 2-4 connected. Without the virtual pads only card 1 had a controller and the game stayed on the count screen. The guest cards' name text reads "ues" (pre-existing text drawing issue, not from this change). | works with virtual pads; physical controllers pending (M20) |
| 2026-12-07 | Release 1.0.6 (background) | Built from a fresh clone of `main` at 6b52f63 (38.1 MB, no game files, keys, logs or personal paths). Unzipped into an empty folder, `OpenJamboree.exe prepare` built the game from the owner's `.nsp` in about 15 minutes (554 units); `setup.log` says release 1.0.6. The game booted in background mode at 59-60 FPS with `build: OpenJamboree 1.0.6`. GitHub's `digest` for the uploaded zip matched its local SHA-256 (298cc76cffdb...), and `releases/latest` is v1.0.6. | works |
| 2026-12-06 | Release 1.0.5 (background, owner's Legion Go) | Built from a fresh clone of `main` at 89dece5 (38.1 MB, same file list as 1.0.4, no game files, keys, logs or personal paths). Unzipped into an empty folder, `OpenJamboree.exe prepare` built the game from the owner's `.nsp` in 14 minutes (554 units); the game booted to the Raceway flyover at 60 FPS in background mode, drawn right, with `build: OpenJamboree 1.0.5` and `gpu: compute results are read back by a driver call` (NVIDIA keeps the old readback). The 1.0.5 runtime on the owner's Legion Go (Radeon 780M, Lenovo driver 25.10.20) used `persistently mapped buffers` and ran without a crash at 42-49 FPS (owner: ran correctly). GitHub's `digest` for the uploaded zip matched its local SHA-256 (4fa5879ee127...), and `releases/latest` is v1.0.5. Not yet confirmed on the cards that crashed (RX 9070, RX 7800 XT). | works on NVIDIA and the Legion Go; AMD cards waiting on reports (#32, #47) |
| 2026-12-05 | Release 1.0.4 (background) | Built from a fresh clone of `main` at 5b2f1d5 (38.1 MB, 752 files, no game files, keys, logs or personal paths). Unzipped into an empty folder, `OpenJamboree.exe prepare` built the game from the owner's `.nsp` in 15 minutes (554 units), `setup.log` says release 1.0.4, and the marker says release `1.0.4`, game 1.1.0. The game booted into the intro (Mega Wiggler's Tree Party scene) at 60 FPS in background mode, with `build: OpenJamboree 1.0.4` and `gpu: buffers are read back with glGetBufferSubData` (NVIDIA keeps the old readback). GitHub's `digest` for the uploaded zip matched its local SHA-256 (68c9ba5a3aaf...), and `OpenJamboree update --check` reported "You have the latest version (1.0.4)". | works |
| 2026-12-04 | RecompLauncher keys per game (manifest only) | RecompLauncher 0.95 (its #872) asks for prod.keys and title.keys as a file the player picks for each game; the old `"shared": "switch.prod-keys"` form is still read but will be dropped. `recomplauncher.json` now writes the `keys` input in the per-game form (same id and label) and adds an optional `title-keys` input, both shown only for a `.nsp`/`.xci` pick and passed as `--keys=` and `--title-keys=` (prepare.py already took `--title-keys`; an unpicked title.keys leaves its argument out). The game input now has `check.ids` with the title ID 0100965017338000 (from prepare.py and the label), so the launcher refuses another game's copy and can show Verified Copies; no update ID is listed, since the port takes the base game only. Validated against the launcher's current schema (jsonschema, Draft 7): 0 errors. | done; not yet tried in a real launcher install (M18) |
| 2026-12-01 | First real update, 1.0.1 to 1.0.2 (owner and background) | 1.0.2 (no code changes, 38.1 MB) published from a fresh clone of `main`; GitHub's `digest` matched the local SHA-256. On the built 1.0.1 test install, `OpenJamboree update` read the real `releases/latest`, downloaded the zip from `github.com` in 4 s, passed the SHA-256 check and installed 1.0.2 (`VERSION.txt` 1.0.2, the 1.0.1 files in `update-previous/`). The setup step Play runs first brought the build marker to `1.0.2` in under a second (runtime unchanged), and the game booted into the intro in background mode. The owner updated an unbuilt 1.0.1 folder from the start screen's Update button and confirmed it. | works |
| 2026-12-01 | Release 1.0.1 (background) | Built from a fresh clone of `main` (38.1 MB, 752 files, `release-files.txt` included). Unzipped into an empty folder, `OpenJamboree.exe prepare` built the game from the owner's `.nsp` in 16 minutes; the marker says release `1.0.1` and the game booted into the intro in background mode. GitHub's `digest` for the uploaded zip matched its local SHA-256, and `OpenJamboree update` from that install read the real `releases/latest` and reported "You have the latest version (1.0.1)". | works |
| 2026-12-01 | Start screen Update button (background) | Issue #25, after mkw-recomp's updater. Two test releases were staged from the branch (1.0.1-test, holding a file the newer one drops, and 1.0.2-test, adding one), and the newer zip and a `releases/latest` listing were served from a local server (`OPENJAMBOREE_UPDATE_API`). From the command line: a wrong checksum and a missing checksum were refused with the install unchanged; `RECOMPLAUNCHER=1` refused the update. The update installed 1.0.2-test while its own `OpenJamboree.exe` ran, removed the dropped file, added the new one, kept 754 files in `update-previous/`, removed the download, and left the save, `Jamboree.ini`, `deps/gcc` and `deps/lib` alone. Undo restored the old release file for file (content hashes), and the next start removed `update-old/`. In the start screen, a click on the card's Update downloaded, installed and restarted it as 1.0.2-test; Tools showed "Undo the last update · Go back to OpenJamboree 1.0.1-test". With one file locked by another program, the update failed, every file went back, and the earlier update's Undo stayed. Found and fixed during the test: the program looked for its folder (by `launcher/prepare.py`) on every call, so once Undo had moved that file the lookup climbed to the folder above and the swap failed partway; it is found once at start now. | works; the first real GitHub update is next step 12 |
| 2026-12-01 | Update over a 1.0.0 install (background) | Unzipping a release over a built folder used to leave the old game: Play only checked that the build existed, so a new runtime never went in (the Recomp Launcher reruns setup after updates itself). `prepare.py` now records the release in the build marker and Play/`--play` runs setup first when it differs. Test: the v1.0.0 zip from GitHub set up from the dump folder (recompile, `Ready`), a test save and an ini with `fps_limit=1` added, then a zip built from #22 and #26 merged together (1.0.1-test, 36.3 MB) unzipped over it. `--play` opened the start screen, which updated the runtime and started the game in 4 s; `Jamboree.exe` matched the new runtime, the marker said `1.0.1-test`, the save was kept and the ini came back with `fps_limit=60`. With `RECOMPLAUNCHER=1` on the same trimmed build, `--play` started the game without setup or a window, passed `--show_fps=1`, waited, and exited with the game; the main and Tools pages rendered ("RecompLauncher keeps it up to date"). | works |
| 2026-11-30 | Smaller release zip (background) | The zip went from 65 MB to 36.3 MB (824 entries). `OpenJamboree.exe` is published trimmed (51 MB to 26.8 MB). Trimming broke two things, found in a trimmed test program and fixed: reflection-based JSON for the start screen's state threw, so it uses a source-generated context; the desktop shortcut through `dynamic` WScript.Shell crashed the process, and a typed IShellLink first corrupted the path because trimming dropped members of .NET's `ComTypes.IPersistFile` (Save landed in another slot), so `Shortcut.cs` declares its own. The file and folder pickers open and close normally trimmed. The bundled Python leaves out pip, ensurepip, venv, pydoc_data, sqlite, include and libs (about 12 MB). Tests on the trimmed build: every start screen page rendered with the logo and saved state, `info` read the owner's `.nsp`, `extract` unpacked it in 37 s to the same 1,544 files (names and sizes) as the dump folder, and the zip from a fresh clone set up from the `.nsp` in an empty folder in 23 minutes (GCC and SDL3 fetched over HTTPS), a second run said `Already built`, and the game booted in background mode at 42-46 FPS with the PC at 50% CPU from other programs; the main install ran 43-50 FPS at the same time. | works |
| 2026-11-30 | RecompLauncher standards (background) | Checked against RecompLauncher's ADD-SUPPORT.md and DEVELOPERS.md. `recomplauncher.json` now starts `OpenJamboree.exe --play` (the shipped program) instead of the built `recompdata/game/Jamboree.exe`, adds 14 settings over `Jamboree.ini` (by `Section/key`) and the Windows 10 / OpenGL 4.3 needs, and validates against the launcher's schema with 0 errors; each settings key resolved in the owner's ini. With `RECOMPLAUNCHER=1`, `--play` stayed open while the game ran, passed `--show_fps=1` on, and exited with the game's code; without it, `--play` returned at once as before. The Tools page under the launcher shows "RecompLauncher keeps it up to date" instead of Check for updates (the automatic check was already off). `fps_limit` was written as 1 by F4 and the default but as 60 by the menus, so the launcher couldn't show one value: the runtime now writes 60, and an ini with `fps_limit=1` came back as 60 after a background run at 60 FPS. | works. A real launcher install is still M18 |
| 2026-11-30 | Release 1.0.0 prep (background) | Version 1.0.0 in the changelog and release notes, the README's download link, SmartScreen note and tested-hardware row, a GitHub bug report form that Tools > Report a problem opens, and the release zip built from a fresh clone of the branch (65 MB, 1,705 entries, paths with `/` after switching the zip step to Windows' tar). Unzipped into an empty folder, `OpenJamboree.exe prepare` built the game from the owner's `.nsp` in 17 minutes; the game booted into the intro at 58-60 FPS in background mode, and the start screen showed "OpenJamboree 1.0.0" and "Game files ready (game code 1.1.0)". | works |
| 2026-11-29 | Start screen Settings arrows (owner) | Clicking the left arrow of a value raised it: the click split was the middle of the value box, but the value is right-aligned, so the arrow sat right of the split. The split is now the middle of the drawn value. The Graphics tab rendered as before off-screen. | fixed, owner to confirm |
| 2026-11-29 | Leftovers removed (background) | `tools/nxshader` (the Vulkan renderer's shader translator; that renderer is not in this repo), the old GUI's `SwitchRecomp.ini`, `brt.py` and the two handoff notes (their open points are in section 8) left the repo. `replay.c` and `tools_sym.py` moved to `tools/dev/`. `get_gxx.py` became `tools/get_deps.py gxx`, which `recompiler/Install.bat` runs, so building from source is Install.bat then `build_runtime.bat`. `get_deps.py gxx` found G++ already in `deps/gcc`, and `build_runtime.bat` built the runtime with its icon. | works |
| 2026-11-29 | Developer scripts to tools/dev (background) | `run.ps1`, `playtest-build.ps1`, `build.py`, `get_gxx.py`, `finish-replay.ps1` and the save library's `prepare.ps1` (now `prepare-replay.ps1`) moved to `tools/dev/`, pointing at the project folder and at `_work/` for their output and the save library. Eight one-off debugging scripts left git. `_work/` is ignored as a whole. `tools/dev/build.py` built a runtime and `tools/dev/run.ps1` ran the game in background mode with its screenshot in `_work/shots`. | works |
| 2026-11-29 | One readme (docs only) | `README.txt` merged into `README.md` (setup, controls, hotkeys, options, troubleshooting, recompiling by hand); its third-party licence list moved to `NOTICE.txt`; `CHANGELOG.txt` moved to `docs/`. The runtime's "no game dump" message now points to README.md. | done |
| 2026-11-29 | Hotkeys tab and normal speed key (background) | In Party Plaza, F8 set 2x and F10 1x. In the F1 menu, E opened the Hotkeys tab; Down to Normal speed, Enter, then Insert set it to Insert (`key_normal_speed=Insert` in the ini). After closing the menu, F8 set 2x and Insert set 1x. Window dumps of the Hotkeys and Controls tabs showed every row, the help line and the pointer to the Hotkeys tab. The owner's ini was restored afterwards. The Windows runtime built with the icon again. Linux was not built. | works on Windows |
| 2026-11-29 | Project folder reorganised (background) | Top level down to `OpenJamboree.exe`, the readmes, licence, notice, changelog, the Recomp Launcher manifest and the agent rules, plus `deps/`, `docs/`, `launcher/` (start screen source in `app/`), `recompdata/`, `recompiler/` (with `bin/`), `runtime/`, `tools/` (the old `tool/` folded in) and `_work/`. GCC was fetched again into `deps/gcc` (its install path is built into it), Python, TCC and SDL3 moved there. From the new layout the runtime and the start screen built, `OpenJamboree.exe prepare` rebuilt the game from the owner's dump in 15 minutes, the game held 58 FPS in background mode, and a staged release had the same folders with `deps/python` and `recompiler/bin`. | works |
| 2026-11-29 | Start screen and the project folder as the install (background) | `OpenJamboree.exe` in the project folder built the game from the owner's dump folder into `recompdata/game` in 17 minutes, with the owner's `.ini`, saves and shader cache carried over from the old `games/` install. `OpenJamboree.exe --play` started `Jamboree.exe`, which compiled none of the 241 cached shaders again, held 46 to 48 FPS at the owner's 150% scale in background mode, and wrote to the carried-over save. Each page was drawn off-screen with `OPENJAMBOREE_SHOT` and checked. The old `games/` folder (11.5 GB, with a dump copy) and 15.4 GB of finished test snapshots in `_work` were removed; the original saves are in `recompdata/backups`. | works. The start screen by hand needs the owner (M18) |
| 2026-11-29 | Setup from the owner's base `.nsp` (staged release, background) | `make_release.ps1 -Stage` staged a 105 MB package. `OpenJamboreeSetup.exe prepare` checked the copy (0100965017338000 v0 Application), fetched GCC, unpacked 5.3 GB in about 35 s and recompiled 554 files: `progress 1.000 Ready` after 14 minutes. The unpacked folder matched the existing dump file for file. The built game booted in background mode and held 60 FPS. A second run printed `Already built` in 1 s. Another game's `.nsp`, a bad key file, no game and a folder without `exefs/main` each stopped with a plain reason. The Linux command-line build compiles. | works. The setup window and a Recomp Launcher install still need the owner (M18) |
| 2026-11-29 | Owner playtest, FPS limit | Dropping the limit from 60 to 30 halved the frame rate, but the FPS counter still read 60. Asked for 30, 60, 90, 120 and unlimited as the limit steps. | fixed (bug 30), menu steps added |
| 2026-11-29 | Roll 'em Raceway, FPS limit steps (background test) | Right and Left on FPS limit logged 30, 60, 90, 120 and unlimited, and a second Right stayed on unlimited. The counter read 61, 30, 90, 64 and 96 FPS at those limits. In this background run 120 averaged 64 and uncapped about 96, so this PC didn't reach 120. Paired uncapped and 60 FPS replays advanced the intro at the same speed. | works. 120 didn't reach its cap in background mode |
| 2026-11-28 | Roll 'em Raceway, F1 as the only menu key (background test) | F2 did nothing. F1 opened the menu on Controls, Tab switched to Graphics, F1 closed it, and F1 reopened it on Graphics (window dump checked). Esc closed it with the game running. | works |
| 2026-11-28 | Roll 'em Raceway, F1 Controls tab (background test) | F1 opened the panel on Controls with the mouse rows, audio slowdown and the key list. Smooth audio slowdown toggled. Tab switched to Graphics and Esc closed the panel. F2 opened Graphics, F1 switched to Controls and a second F1 closed the panel. Window dumps of both tabs were correct. Linux GCC compiled the backends and the panel without errors or warnings. | works on Windows. Linux has not been run |
| 2026-11-28 | Owner playtest, in-game F2 panel | Everything works in the game. | confirmed (M16) |
| 2026-11-28 | Roll 'em Raceway, F2 panel drawn in the game window (background test) | The window dump showed the panel centered over the dimmed board with antialiased Hind text, the selected row framed in cyan and the real render size (1920 x 1080). Arrow keys changed texture filtering and the FPS counter. Esc closed the panel, and after reopening, a click beside it closed it, with the game still running. Linux GCC compiled `backend_x11.c`, `settings_ui.c` and `backend_headless.c` without errors or warnings. | works on Windows. Linux has not been run |
| 2026-11-28 | Roll 'em Raceway, F2 panel additions (background test) | Four quick Right presses (90 ms apart) were logged as 125, 150, 200 and 250%, followed by one resize, 100% -> 250%. The panel showed 250% as 4800 x 2700. Texture filtering stepped 2x-16x, and all samplers were updated each time. The FPS counter read "60 FPS 16.6 ms" in green over the game. All settings were reloaded from the `.ini` on the next launch. With `SWR_TEST_VRAM_FREE_MB=3000`, the guard allowed up to 394% and refused 400%. | works. The out-of-memory fallback could not be triggered on this GPU |
| 2026-11-28 | Owner playtest, F2 settings panel | Resolution scaling works. Controller D-pad navigation in the panel is correct. | confirmed (M14) |
| 2026-11-28 | Roll 'em Raceway, F2 settings panel (background test) | F2 opened the panel on the board. Right arrow raised the scale 125% -> 150% -> 200% -> 250%, each applied within one frame (67 render targets resized), and the board rendered correctly at 250%. Shadows toggled off and on. Lowering the scale applied each step at once. F7 captured while the panel was open, and F2 and Esc both closed it with the game still running. The saved `resolution=1.25` was used on the next launch. | works. Controller, mouse and fullscreen use are owner check M14 |
| 2026-11-28 | Party Plaza lighting follow-up | Isolated the mip shift to the Fermi 2D corner-origin conversion. The final Windows OpenGL replay showed continuous paving in the overhead dialogue and on takeoff with the full mip chain enabled. | underlying blit fixed (bug 27) |
| 2026-11-28 | First-visit Party Plaza tour and balloon departure | Regular paving from above and during takeoff, with visibly softer fountain reflections. | verified in background Windows OpenGL (bug 27) |
| 2026-11-28 | Rainbow Galleria, cold board entry | Baseline and updated background replays opened the board; the longest frame gap fell in this pair, with six gaps over 50 ms in both. | exact untile output and faster CPU routine verified; repeat board timing before attributing a change (bug 26) |
| 2026-11-28 | Roll 'em Raceway, new party, cold caches, fixed build | Longest gap 559-573 ms (was 4,242 ms). No slow uploads over 66 ms. The ground is black for about 1 s while its programs compile, and the board is complete about 5 s after entry. Warm caches are unchanged (393 ms). The title screen's cold 3.6 s pause is gone. | fixed on the tested driver (bug 29), owner check M13 |
| 2026-11-28 | Character select, cold caches, fixed build | Boo after 0.97 s, Spike after 0.93 s. Each needs one 0.8 s driver compile and a 0.2 s first-draw stall. With a warm runtime cache, previews appear within about 0.3 s. | improved, driver-limited (bug 28) |
| 2026-11-28 | Roll 'em Raceway, new party, cold runtime and driver caches | Replay reproduced the owner's report: frame gaps of up to 4.2 s, then black track, tires and crowd for about 0.5 s. Slow texture uploads matched in-process shader compiles. With a warm driver cache, the longest gap was 402 ms. Full helper mode cut the longest gap to 872 ms but showed several seconds of black frames. | reproduced, fix open (bug 29) |
| 2026-11-28 | Character select, cold runtime and driver caches | Boo stayed blank for 1.36 s and Spike for 0.93 s after their names appeared. Each character compiled two programs taking 0.3-0.9 s each. The menu presented at 60 FPS, with a 258 ms maximum gap. Revisits appeared immediately. With a warm driver cache only Monty Mole was slow (817 ms compile). | reproduced, fix open (bug 28) |
| 2026-11-28 | Character select, fresh start | Newly hovered characters took about 700 ms to display. Revisited previews appeared immediately. Boo's portrait and name updated while the 3D area stayed empty. | owner screenshot and timing estimate. Preview latency remains open (bug 28) |
| 2026-11-28 | Roll 'em Raceway, first load | Owner saw temporarily black assets and low FPS. The entry log recorded a 3.8 s frame gap. The owner did not see the same visual symptom on the volcano board. | entry hitch confirmed in logs. Visual symptom needs a capture (bug 29) |
| 2026-11-28 | Rainbow Galleria, turn 1 resume, cold shader cache | Selecting Offline Data slot four opened `bd05`. The next 20 s had four frame gaps over 50 ms, with a 554 ms maximum. The slowest logged compressed 2D upload took 5.2 ms. | exited normally. Original 7.2 s new-party stall remains open |
| 2026-11-28 | Roll 'em Raceway, cold shader cache | Three isolated replays opened `bd04`. In the next 20 s the longest frame gaps were 417-500 ms. Individual compressed 2D uploads peaked at 15.4 ms. | upload trace verified. The multi-second stall did not recur |
| 2026-11-28 | Roll 'em Raceway, cold board entry | Baseline and updated background replays opened `bd04`. The longest frame gap fell in this pair, with six gaps over 50 ms in both. | exact untile output and faster CPU routine verified. This pair was previously labeled Rainbow Galleria (bug 26) |
| 2026-11-28 | Kamek's opening flyover | Matched background runs averaged 53.9 and 58.5 FPS over the sampled opening segment before and after the conversion change. | improvement measured (bug 24) |
| 2026-11-28 | Hot-Air Balloon | The open destination prompt moved its confirm dot between bottom and right after a layout change. Mock pads exercised SDL3 layout selection, drift, the Switch override and detach/reattach. | background OpenGL and automated input checks passed. Physical controller handoff pending (bug 22) |
| 2026-11-28 | Mega Wiggler's Tree Party, turn 2 | Repeatedly opened and exited Look Around from Mario's turn menu and moved the cursor between spaces. | no freeze reproduced (bug 25) |
| 2026-11-27 | Hot-Air Balloon | Mario Party and Minigame Bay showed the bottom dot with the Xbox layout. A opened Mario Party. On return from the board, the highlighted confirm dot moved between bottom and right as the layout changed. | Passed in background OpenGL (bug 22). |
| 2026-11-27 | Mega Wiggler's Tree Party, turn 2 | Background input opened Dice Block with A, Look Around with X, and Board with Y. B left the turn menu open and backed out of Look Around. A still confirmed the Items row. Captures showed the bottom, left, and top dots on the turn menu. | Passed with scripted guest input (bug 22). Physical Xbox check pending (M12). |
| 2026-11-27 | Owner fast-forward trial | F8 saved screenshots and smooth recording started on the November 25 executable. | old runtime replaced (bug 21). The owner confirmed fast-forward worked after launching the updated executable |
| 2026-11-27 | Windows/OpenGL hotkeys | The remapped keys saved an F5 trace, an F6 recording and two F7 PNGs. F6 returned the game to 1x. F8 cycled the speed before and after recording. F9 switched controller 1 to one Joy-Con and back. | background smoke check passed |
| 2026-11-27 | Windows/OpenGL opening, isolated Minigame Bay save | Background 1x, 2x and 4x runs completed and full-resolution captures showed some progression gains at the faster settings. Heavy sections stayed around 42-50 guest presents/s across all three targets. A scripted run cycled the speed through all three speeds, captured an F5 trace at 4x, and saved a video recording with 0 dropped frames and 0 lost audio packets. | controls and diagnostics verified. Full target progression and audible transitions remain open |
| 2026-11-27 | Raceway, turn 2 | A 4x-target background replay resumed the board, advanced the Jamboree Buddy tutorial and completed CPU actions without a stall report. Before board entry, a lighter scene reached 107 guest presents/s with 60 window swaps/s. | board CPU turn smoke check passed. Exact turn speed still needs matched runs |
| 2026-11-27 | Cold Front, inside the Raceway party | The 4x-target replay started the minigame from practice, awarded coins and returned to turn 3. The speed cycled back through all three speeds during the next board turn. | minigame and return to board smoke check passed. Mid-minigame speed changes remain to test |
| 2026-11-25 | board prompts | four-dot icons showed Switch positions with an Xbox pad | fixed (bug 11) |
| 2026-11-25 | minigame select | black background instead of the board | worked around (bug 12), cause open |
| 2026-11-25 | anywhere | a stray Esc closed the game | changed: hold 1.5 s |
| 2026-11-26 | character select | rapid switching hit a 1.33 s frame gap alongside three roughly 1.29 s shader compiles. The same input schedule on a warmed cache had no reported gap over 50 ms during switching. Waluigi's preview distorted on entry in both runs. | preview distortion and the reproduced NVIDIA hitch are fixed (bugs 14 and 16) |
| 2026-11-26 | board load and general play | first board load had a 449 ms frame on the installed runtime and a 468 ms frame on the rebuilt runtime. The latter included 141 ms of texture work and 47 ms of shader work on the GPU thread. | load hitch reproduced. The rest of the frame and the reported spikes during ordinary play are still open |
| 2026-11-26 | resume screen | the existing turn-2 party shows 12/31/1969 on the rebuilt runtime | matches the legacy save behavior in bug 6. The stored date belongs to party creation and is retained on resume |
| 2026-11-25 | resuming a party | a few white frames (~2 s) between "Continue?" and the board | to check against the console (probably the load fade) |
| 2026-11-26 | Granite Getaway | on the practice screen, a 1.6 s scripted Plus and Minus chord started the actual minigame. The replay reached the outdoor bridge section. | scripted start verified. Return to the board and physical controller input still need a check |
| 2026-11-26 | board | a waiting player on a far space looked see-through in an earlier playtest. Mario rendered opaque in the sampled turn-2 view across the mushroom platforms. | exact camera and position from the report still need a reproduction |
| 2026-11-26 | results (Raceway, owner-reviewed) | Star Graph empty: no player lines, in the finale and on the results screen | fixed (bug 17) |
| 2026-11-26 | board turn start (owner-reviewed) | big see-through character (Waluigi, Peach) over the board, see-through karts | frame by frame (capture every 2nd frame): a crossfade from the previous player's shot to the next player's, 20 frames (0.33 s), ending clean. Looks like the game's own transition caught mid-way; owner to compare with the console |
| 2026-11-26 | turn banner (owner-reviewed) | "Your turn" bars show without their text; a highlighted Bowser-space row ("Lose 15 coins") lost its text | frame by frame: the bars slide in for ~10 frames, then the text types in over ~6 frames. Caught mid-animation; owner to compare. The Bowser-space row is not checked yet |
| 2026-11-26 | finale (owner-reviewed) | "Congratulations!" drawn with letters missing ("n rat ations!") | open: a burst over the finale is still to be taken (letters may pop in one by one) |
| 2026-11-26 | Boo steal (owner-reviewed) | Boo see-through with Waluigi in a bubble during the steal; should be solid | probably the same crossfade (the frame also shows the board doubled); not captured frame by frame yet |
| 2026-11-26 | transitions (owner-reviewed) | fully white frames before minigames and after a duel | frame by frame: before a minigame an iris closes to white, the screen stays white ~1.1 s while the minigame loads, then fades in; after practice a 0.4 s fade through white. Load time may make the white hold longer than on the console |

### Owner manual checks (open)

The owner is checking these by hand. Results go back into the table above.
Review images are in `_work/save-library/review-2026-11-26` (local only, not committed).

| # | Check | What to compare | Owner result |
| --- | --- | --- | --- |
| M1 | Star Graph (finale and results) | player lines draw on both screens after bug 17 | pending |
| M2 | Turn change | the console blends the old player's shot into the next player's for about 1/3 s (see-through characters and karts), rather than cutting | pending |
| M3 | Boo steal | Boo and the bubbled character stay solid; the see-through look is only a short blend | pending |
| M4 | Turn banner | bars slide in empty first, then the text types in | pending |
| M5 | Bowser Space menu | the highlighted row ("Lose 15 coins") keeps its text | pending |
| M6 | Finale | "Congratulations!" shows all letters once its animation ends | pending |
| M7 | Minigame transitions | the iris closes to white and stays white about 1.1 s while the minigame loads; after practice a 0.4 s fade through white | pending |
| M8 | Jr.'s Jauntlet | the arena floor has horizontal scanlines over its pictures (screen effect?) | pending |
| M9 | Rewards screen | the area below the header is plain black | pending |
| M10 | Motion minigames | with F9 (one Joy-Con) the right stick tilts and O shakes; do the 25 motion games feel playable? | pending |
| M11 | Fast-forward audio | Check pitch and continuity at 1x, 2x and 4x during play and when switching back to 1x. | Owner confirmed fast-forward worked after launching the updated executable (bug 21) |
| M14 | F2 settings panel | In fullscreen, press F2 on a board. Change the resolution scale with the keyboard, then the controller (D-pad, A, B) and the mouse. Is the panel readable and does the board look sharper above 100%? Does the cursor show only while the panel is open? | Owner confirmed resolution scaling and controller D-pad navigation. Mouse not reported |
| M16 | F2 panel drawn in the game | In fullscreen and in a window, press F2. Is the text sharp at your resolution? Do the keyboard, controller and mouse still work? Does the cursor appear over the panel in fullscreen and hide again after closing? | Owner confirmed: everything works |
| M17 | F1 settings menu | In fullscreen, press F1. Does it stay in fullscreen? Change mouse sensitivity and the right stick source and check them in the game. Switch tabs with Q/E, Tab, L/R and a click. Close and reopen: does it come back on the same tab? | pending |
| M15 | Texture filtering and FPS counter (F1, Graphics tab) | Set Texture filtering to 16x and compare floors and roads at an angle with Game default. Turn on the FPS counter: is it readable in the top-left corner, and do the values match how smooth the game feels? Step the FPS limit through 30, 60, 90, 120 and unlimited: does the counter follow each one (30 should read 30), and does the game keep its normal speed at 90 and above? | pending |
| M13 | First load after a shader cache reset | After the next playtest update, start a new Roll 'em Raceway party and hover new characters. Is there a freeze, and how long do black areas last? | pending |
| M19 | Hotkeys tab (F1) | Open F1, go to Hotkeys, change a key with Enter and with Left / Right, and with a controller (A, then a key). Does the new key work after closing the menu and after restarting the game? Is the swap clear when you pick a key another action uses? | pending |
| M18 | Start screen and Recomp Launcher | Run `OpenJamboree.exe` in the project folder: does Play start the game with your saves? Try Settings (change a value, check it in game), Tools (back up saves, shortcut) and Game files (Build again shows progress), with the mouse, keys and a controller. F11 toggles fullscreen. Then add the release to the Recomp Launcher from a folder (Developer tools): does Easy Setup ask for the game and keys, build, and play? | pending |
| M20 | Several controllers (bug 36) | Pair two to four controllers and start the game. Is each one its own player (check the log's `input: gamepad ... player N` lines), in the order they connected? Start a party with as many players: does each controller move its own character and play its own minigame side? Unplug and replug player 2's controller: does it come back as player 2? With `multi_controller=0`, do all controllers play as player 1 again? With a Switch and an Xbox controller: on each player's turn, after their first press, do the four-dot prompts show their own controller's positions (bug 37)? | confirmed 2026-12-07: separate controllers work as separate players (owner); the mixed-layout prompts weren't reported on separately |
| M12 | Xbox and Switch board and balloon buttons | Switch between physical Xbox and Switch Pro pads while each menu is open. Check A for Dice Block or the balloon destination, X for Look Around, and Y for Board. | pending |

## 8. Next steps

- Track the first Vulkan Play delay separately from in-game loading. Reduce it before enabling Vulkan
  by default, and retest first-visit graphics and recovery with empty caches (bug 63).
- Repeat local pipeline preparation on more routes and GPUs. Use a history-only comparison before
  enabling setup compilation, and isolate the texture preparation cost that remains at Raceway entry
  (bug 64). Check which missing shaders are needed before the timing landmarks.

The [Vulkan roadmap](PLAN_NATIVE_GPU.md#6-what-finished-looks-like) defines the finish criteria and
tracks the rough percentage after each major iteration.

- Vulkan: sweep all seven boards for playable turns and matching OpenGL visuals. Fix blockers
  and conspicuous graphics issues, and extend Minigame Bay and offline mode coverage.
  The 10-turn Raceway save-and-resume route reached results. Continue ordinary rank
  progression to unlock more boards. The shared five-slot checkpoint covers four
  unique boards. Capture isolated checkpoints for Western Land, Mario's Rainbow Castle, and
  King Bowser's Keep to extend the sweep. Check the restored scene before using a save captured
  at the Raceway ceremony. The game can restore an earlier board turn from that autosave.
  Use the preview's automatic first-Play preparation on the remaining board routes and preview hardware.
  The prepared picker backdrop draws on the tested Raceway, Goomba Lagoon and Wiggler routes.
- Start packaged AMD and Intel checks as hardware becomes available. Expand NVIDIA validation
  on the board and minigame routes and verify renderer recovery where applicable.
- Record non-blocking load and frame-pacing findings during coverage runs. Revisit earlier
  pipeline compilation, the warm Raceway waits, and optional ASTC and shader preparation
  tuning during the performance phase. Prioritize first-run correctness and player-visible stalls.

0. AMD: the mapped readback (1.0.4) still crashed on both cards. A log from a build with fix 2 (persistently mapped
   compute staging, bug 34) from game713 (RX 9070) or pretoleane (RX 7800 XT), issues #32/#47. If it still crashes,
   read compute results straight from the dispatch's buffers on AMD (no staging copy). Find out which version game713's `.nsp` is (bug 33, issue #34).
1. Owner check M13 on the cold-cache fix (bug 29). Then recheck the older first-entry gaps on the other boards
   (section 9) and the Galleria `bd05` stall with the fix. Compare Raceway with the volcano board in both launch orders.
2. Remaining cold-load black areas: why skipped materials leave black silhouettes rather than nothing
   (a depth or shadow pass still draws). Trace one frame with a bounded `SWR_TRACE_EVERY`.
   NVIDIA's first in-process binary load (20-700 ms with a cold driver cache) is the remaining first-load stall.
   Shaders never seen on the machine would need precompiling from the dump's own shader archives (option B in bug 29).
3. Recheck the intermittent Mega Wiggler Look Around freeze if a subsequent session produces a matching stall log.
4. Record the results of owner checks M1-M10, M12, M13, M15, M17 and M18 in the playtest log (section 7).
   Local multiplayer (bug 36) is done on Windows; left out: motion (at rest) and single Joy-Con mode for players 2-8,
   and more than one player on Linux (X11).
   Run the F1 settings menu on Linux (X11) once, since it has only been compile-checked there.
5. Full 10-turn parties through the results screen, and board-specific events on all seven boards.
6. Bug 12's real cause (why the console keeps the snapshot copy), then drop the workaround.
7. Board: a waiting player (Mario, on a space further down the path) looked see-through. Check whether that's the
   game's own fade or a rendering bug.
8. Hold-to-start ("-/+ Start!" in minigame practice) and other hold inputs with a real pad.
9. Balloon map frame rate (bug 38): time the game's per-frame wait on that screen (vsync event vs GPU fence), and
   the 1920x1080 pass that reads 10-14 ms of GPU time at any resolution.
   Why the hints rebuild is slower (see above) before using it; audio by ear, performance on long sessions.
10. Packaging: make `--link` the tool's default, and a release check that no file in the package came from the dump. `docs/CHANGELOG.txt` has an OpenJamboree section, kept current per change.
11. Release: 1.0.6 is out (2026-12-07; 1.0.5 on 2026-12-06, 1.0.4 on 2026-12-05, 1.0.3 on 2026-12-03, 1.0.1 and 1.0.2 on 2026-12-01, 1.0.0 on 2026-11-30). Next: submit it to the RecompLauncher catalog (recomplauncher.com/submit?platform=pc,
    after a release carrying the new `recomplauncher.json`) and point the README badge at its game page, and test it on AMD and Intel graphics. Linux package: a runtime and the `OpenJamboree` command line built in an `ubuntu:22.04` container,
    as a `.tar.xz` and an AppImage.
14. Game updates (after 1.0, decided 2026-11-30): multi-version setup aimed at 2.4.0, the only update a Switch can
    still download. Setup takes an optional update file (the unpacking is already in `launcher/app/Dump.cs`), knows
    each version's `exefs/main` fingerprint, and keeps saves apart or backed up when the version changes. The board
    button hook in `runtime/kernel.c` is pinned to 1.1.0's addresses and needs them found again per version. 2.3.0
    (the Fulixts fork's target, setup-only support there, no runtime fixes of its own) can follow with its fingerprint
    `c84556140322...` once someone with a 2.3.0 dump tests it.
12. Launcher updates: the Update button is in since 1.0.1 (issue #25) and the first real update, 1.0.1 to 1.0.2 from
    GitHub, works (section 7). The 1.0.0 start screen only links to the release page, so 1.0.0 players update by hand
    once. Later, if the zip grows: download only the changed files, and set up the new version beside the current one
    while the player keeps playing (mkw-recomp's `prepare.py --next`).
13. Identify the work limiting fast-forward in heavy scenes and measure same-landmark progression on a CPU board
    turn and in an active minigame (F8 cycles 1x, 2x, 4x; `SWR_SPEED` in section 4 starts at a speed).

## 9. Board coverage

Experimental Vulkan coverage includes a Roll 'em Raceway resume from a copied save. The first-turn HUD and later CPU
dice roll were reached. Prewarming captured shaders cleared the first-turn black course on the paired replay
(bug 40). The warm replay also verified the attachment-less drawing fix (bug 41).
Separate checkpoints exercised turns five and ten. Archive preparation restored the turn-five item balloons
on the matched repeat (bug 55).
Rainbow Galleria also reached its first-turn dice menu on Vulkan. The cube-view fix restored
shading on the fountain Toad, Boo and the planter at that prompt (bug 52).

### Vulkan board sweep

For each board, compare the same gameplay landmark on the same build and matched replay saves.
The initial sweep targets playable turns and obvious visual differences. Board-specific effects
and events that were not visible during a replay stay pending.

| Board | Vulkan coverage | OpenGL comparison and remaining checks |
| --- | --- | --- |
| Mega Wiggler's Tree Party | Turn-one CPU action, Lucky Space roulette, Koopa crossing Wiggler, and Mario's dice prompt | The ground was black during early cold Vulkan gameplay and recovered by Mario's turn. The setup-generated shader profile drew the ground on the first CPU turn. Both renderers showed Wiggler's Big Move in runs from the same initial checkpoint. Prepared Vulkan drew the first-turn picker and played into turn two. OpenGL restored the resulting checkpoint. Automatic first Play in the packaged preview drew the first-turn board and picker from an empty shader cache. See bugs 40 and 53. |
| Rainbow Galleria | Waluigi's first turn completed and CPU play followed on both renderers | Cold Vulkan played through a Lucky Space roulette. Much of the board was black at the first dice prompt. The archive-prepared repeat drew the floor, paths and fountain at that prompt. Other board effects remain pending. See bug 52. |
| Goomba Lagoon | Both renderers reached first-turn CPU movement and turn-two High Tide. Vulkan played the first board minigame and returned to a playable turn two | Cold Vulkan showed black water and missing scenery during early movement. The setup-generated cache drew the water during the first CPU turn under validation. The High Tide state is verified on both renderers, and shared shader preparation restored the Vulkan turn-two picker backdrop. Capture the tide-change animation itself. See bug 40. |
| Roll 'em Raceway | Turns 1, 5 and 10 from checkpoints. A new Vulkan party restored turns 2 and 9 and finished all 10 turns through detailed results and the Pro Rules unlock. Late-turn Domination and Cookie Cutters replays also reached results | Archive preparation drew the coin-award scenery. The updated archive-only Vulkan setup drew the four-player picker backdrop. A targeted shader-pair test also restored the 1-vs-3 variant. Crowd and item balloons still need a matched check. See bugs 17, 40 and 62. |
| Western Land | Pending | Check a played turn and the train event |
| Mario's Rainbow Castle | Pending | Check a played turn and the tower transition |
| King Bowser's Keep | Pending | Check a played turn and the board's opening event |

### OpenGL background smoke tests

Background Party Rules smoke tests on Switch 1 v1.1.0 with an isolated save. The first pass checked board entry,
intro dialogue, the turn HUD, spaces and movement. Full parties and later board events remain open.
The game has seven boards. Western Land, Mario's Rainbow Castle and King Bowser's Keep require Silver, Gold and
Diamond Player Rank, respectively. [Nintendo's board guide](https://www.nintendo.com/au/games/nintendo-switch/super-mario-party-jamboree/)
The locked-board run used a local test build that exposed the three boards on the isolated save and ran the
reveal scenes. This covers the board paths after availability checks. Normal achievement progression remains untested.

| Board | Confirmed path | Findings |
| --- | --- | --- |
| Mega Wiggler's Tree Party | Resume, turn 1 and exit to the balloon | Existing coverage includes autosave and a minigame return |
| Rainbow Galleria | New party, turn 1 dice and walking, exit, new save slot dated correctly | Up to 7.2 s without a new frame during first entry. A later run with warmed shader caches had no gap over 1.5 s on entry |
| Goomba Lagoon | New party, turn 1 CPU dice and walking, exit, new save slot dated correctly | Up to 4.6 s without a new frame during board entry |
| Roll 'em Raceway | New party, opening, turn 1 CPU kart movement and coin result | Up to 4.8 s without a new frame during board entry. Owner later reported temporarily black assets on first load, with a 3.8 s frame gap in that run (bug 29) |
| Western Land | Reveal, new party, first CPU movement and Lucky Space roulette | Up to 2.7 s without a new frame during board entry. The slowest source shader job in that window took 1.83 s |
| Mario's Rainbow Castle | Reveal, new party, autosave, turn 1 player dice and walking, exit | Up to 4.6 s without a new frame during board entry |
| King Bowser's Keep | Reveal, new party, Impostor Bowser introduction, turn 1 CPU dice and walking, Creepy Dice Block result | Up to 4.2 s without a new frame during board entry |

On Rainbow Galleria, the stall sample caught the host GL thread in `glCompressedTexSubImage2D` with about
32 MB of queued calls and 14 guest fence writes held behind a compute readback. The timeout released the
held writes. Roll 'em Raceway also logged the compute readback timeout. Both boards resumed rendering.
This identifies where the load stalled in those samples. The cause of the slow driver call is still open.

A follow-up Rainbow Galleria resume used identical save copies and empty runtime shader caches. During the first
20 seconds after opening the board archive, the longest frame gaps were 522 ms with the default configuration
and 498 ms with `SWR_DRV_EXCL=1`. Each run recorded six gaps over 50 ms and none over 1.5 s. This resume test
did not reproduce the multi-second pause from new-party entry. The default driver configuration stays in use.

Later runs started a new Rainbow Galleria party with an empty runtime shader cache, both directly and after
resuming and exiting Mega Wiggler's Tree Party in the same process. The largest recorded frame gaps during
entry were 545 ms and 573 ms, respectively. Texture work on the GPU thread accounted for 267 ms and 298 ms of
those frames. The transition replay ran for about 41 seconds after opening the Galleria archive and logged no
pause over 1.5 s. The original 7.2 s stall remains open.

## 10. Minigame coverage

Experimental Vulkan smoke coverage includes Lumber Tumble in Minigame Bay Free Play from practice through a full
round and the results menu. The background replay used an isolated copy of the local Minigame Bay checkpoint.
The follow-up Bay entry reached Free Play on the updated renderer and recorded a shorter entry gap with Bay's
own warmed caches (bug 51).

Minigame Bay, Free Play, "All" list, 2026-11-26/27, background mode with CPU opponents on Easy and the test
player pressing A only when the screen waits. The sweep captured a frame about every 1.3 s. The local evidence
at `_work/save-library/evidence/mg/NNN` now keeps representative frames for each tested game and the full
sequences for Hot Cross Blocks (6), Luigi Rescue Operation (64) and Jr.'s Jauntlet (72).
Index = position in the 14 x 8 list.

- **Played to the results: 107 of 112.** The other 5 (indices 73-77) are still locked ("?") on the test save.
- **Pro Controller, 82 games:** every one reached its results menu (or, for 1-player challenges, its score screen)
  with nothing missing or broken in the captures. Luigi Rescue Operation (64) hit the script's 5.5 minute limit:
  it's a room-by-room puzzle the idle test player never solves, and it rendered normally throughout.
- **Motion minigames, 25 games, played as one Joy-Con (bug 19):** Tilt-a-Golf, Night Lights, Hammer It Home,
  Twist and Sort, Shuttle Scuttle, Tiny Triathlon, Pickax Dash, Arch Rivals, Income Stream, Dorrie Pedal-Paddle,
  Robo Arm Wrestle, Coin Corral, Fast Fishing, Roll with It, Rosalina's Radical Race, and the ten cooking games
  (Soup Troupe, Parfait the Course, Whisk Cream, Spread 'n Butter, Short-Stack Chef, Burger Builders, Footlong
  Frenzy, Copycat Curry, En Barb!, On the Beet). All started, ran and finished. Their motion input (the right
  stick) was checked by hand only in Tilt-a-Golf.
- Bugs found and fixed on the way: the sea at Minigame Bay (bug 18), motion minigames (bug 19), and a game-wide
  freeze when the audio device stalled, hit about 86 minutes into the session (bug 20).

For the owner to compare with the console (not known to be wrong):
- Jr.'s Jauntlet (72): the arena floor shows horizontal scanlines over its pictures. It reads like a screen effect.
- Hot Cross Blocks (6): with four CPUs one round lasted 5+ minutes.
- The Rewards / achievement screen: plain black below its header.
