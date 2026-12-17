# mua-nx progress log

Newest first. Times are Eastern (US).

## 2026-12-16 (Gold track, branch `gold-base757`)

- Loading-screen freeze, Mephisto's Realm (Mark's save, camera test 3 build, switchlogs-cam/logs/renut_003.log): the
  same freeze as Murderworld on 12-14. The stall watchdog's dumps (rex/banjo_profiler.log) put the main thread and the
  loading thread XT@82548990 both inside the game heap's free-list code (n_82564408) at 100 % CPU, the loading thread
  at a different pc in each dump: a cyclic free list from two writers. Cause: every heap method brackets its work with
  the heap's Lock and Unlock (vtable slots 272, 280), and in every heap class of this executable those are empty stubs
  (`li r3,1; blr`, `blr`). The free lists are reached only through sub_82565FD0 (slot 760), which calls Lock. The
  current-heap stack (sub_825775A8 push, sub_82577688 pop, global unless the thread has a context, found by the
  KTHREAD thread id) has no lock either. The 12-13 Murderworld crash ("call to function 0" in sub_82561018 after a
  reference count reached zero) fits the same corruption. Fix for the whole class: app/src/mua_heap_lock.cpp, the nine
  Lock-calling heap methods and the four current-heap push/pop functions under one host recursive mutex (cvar
  mua_heap_lock, on; contended entries logged as `[mua_heap_lock]`). Every allocation of every level goes through
  them. Exact (same guest code and order). Needs post_codegen in full (the hook drops sub_82565FD0's bulk copy) and a
  full build.
- 18:46 0.9.0 built (Mark: "make this a 0.9.0 build with the experimental 3rd person camera ... EITHER use the
  installer if it's completely a fresh install, OR, include a zip with a toml and nro"). First pass: the hooks were
  written through a macro, which tools/hook_bypass_check.py and localize_native.py cannot see (they read the literal
  `REX_HOOK_RAW(sub_X)`), so sub_82565FD0 kept its bulk copy (a duplicate symbol at link). Rewritten one by one (374
  hooked addresses, 0 bypassed; localize_native: "1 bulk entries a source defines as a hook left out: sub_82565FD0");
  codegen and post_codegen again, copy_writeback_check clean. Build 29 steps plus the LTO link, exit 0. NRO SHA-256
  8a38bcce89e4d33ef790bafac6bf12bb1c80fc23c54645b3bccf86a97f14e92e (79,283,964 bytes, release form: release shaders
  ON); version 0.9.0, the heap lock and "Third-person camera (experimental)" checked in it; personal-details scan: the
  expected hits only. ELF and map out/nx/elf/renut_gold_release_0.9.0.*. Test folder out/sd/switch/mua-nx-090 (the
  camera test's mua.toml: stall watch and logs on). Release files out/release/0.9.0: mua-nx.nro and
  mua-nx-0.9.0-update.zip (switch/mua-nx/mua-nx.nro and mua.toml from app/mua_switch.toml; 32,417,110 bytes, SHA-256
  b1018536...d632015). Installer: release/mua-nx.nro, manifest version 0.9.0 and the NRO's hash (shaders and game data
  unchanged), committed locally. Nothing pushed or published until Mark's Mephisto test passes.

## 2026-12-15 (Gold track, branch `gold-base757`)

- 2026-12-16 12:42 Camera test 3 NRO staged in out/sd/switch/mua-nx-cam/mua-nx.nro, SHA-256
  8f887d64c58f41f36f3622a764a7731c803aefde7380b71c29d26e240723077d (79.3 MB, release form). App-only build (5
  steps, 512/512 LTO partitions, exit 0). ELF and map: out/nx/elf/renut_gold_cam_09c.*. Same personal-details scan
  result as test 2. Same mua.toml.

- 2026-12-16 12:10 Camera test 2 (Mark, Helicarrier, logs in switchlogs-cam/logs/renut_002.log): "it worked that
  time ... everything worked the way you intended from a camera control perspective". Feedback: the camera sits too
  high, above the heroes, most of all at Near; and skyboxes (the PC mod adds its own).
  Log: startCutScene at 12:04:24, the right stick took the camera back at 12:04:25; a script camera command at 12:04:33
  never ended (kept ours, mua_cam_tp_over_scripts). The look-at's height follows the floor (-83, -203): it is the
  heroes' feet. Manager byte +0x4DE9 went 58 to 18 at the cutscene and stayed 18; camera +0x530 16 to 14 and stayed:
  neither marks a cutscene's end. 30.7 to 31.0 fps, 1 % lows 24 to 28, GPU 14 ms, as without the camera.
  Change (app only, no codegen): mua_cam_tp_height is an int, default 25 (was 45); mua_cam_tp_pitch 8 (was 15); eye
  about 40 above the feet at Near (was 73). Menu row "Camera height": Low 25 (default), Medium 35, High 45.
  Skyboxes: the 360 Gold data has none (no "sky" entry in z/assetsfb.zip); each map is one .fb bundle
  (packages/generated/maps/...), where the PC mod edits loose .engb entity files and adds 23 skybox .igb files
  (little-endian, about 40 MB each). The mod has no licence: its files are never shipped.

- 2026-12-16 10:05 Camera test 2 NRO staged in out/sd/switch/mua-nx-cam/mua-nx.nro, SHA-256
  e67dce9fdc516db4d254539771841d223a44a73e67ee8b289e369c18749b36de (79.3 MB, release form as test 1).
  Codegen 113 written; mua_cam_enter sits in sub_821EA6E8 (renut_recomp.13.cpp). post_codegen 1826 of
  1827 unchanged; hook_bypass_check 361 hooked, 0 bypassed; copy_writeback_check 0 over 10,775 bodies.
  Switch build exit 0, 512/512 LTO partitions. ELF and map: out/nx/elf/renut_gold_cam_09b.*. Personal
  details scan: only the game's "LearnMarkMiss", the font licence address and devkitPro's own /home/davem
  library paths (in every NRO). Same mua.toml as test 1.
- 2026-12-16 07:00 Camera test 1 (Mark, Helicarrier, switchlogs-cam): "didn't take effect at all ... normal camera".
  The log: the apply hook ran (one line a second from 06:49:47, ours at yaw 110, distance 150), but over the level's
  opening fly-in only; startCutScene's hook put the camera on hold at 06:49:57 and no endCutScene (nor cinematicEnd)
  came for the rest of the session, so all of the play after the opening was on hold. And over the 10 s it did write,
  the picture stayed the game's: the update builds its matrices (+0x198, +0x218, +0x258) from our eye, but the eye
  and look-at were given back right after the matrix, and the camera's vtable has getters (+0x88 / +0x90 return
  +0xB4 / +0xD4) that later readers use. The right stick never turned our yaw in those 10 s (no push, or none seen).
  Changes for test 2 (not built: Mark's go first): mua_cam_tp_hold (on): ours stay in the camera until the next
  update's entry (new hook mua_cam_enter at 0x821EA6E8, r3), as on the PC mod, which blocks the game's writes;
  mua_cam_tp_stick_turn 0 by default (the PC mod leaves the left stick to the game); mua_cam_tp_stick_resume (on): a
  push of the right stick past half takes the camera back from a hold; the log line every second, on hold or not, with
  the stick and candidate cutscene bytes (game manager 0x8297716C +0x31AD, endCutScene's bit 0x80; manager 0x82B68A40
  +0x4DE9, startCutScene / cinematic bits 0x40 / 0x80; camera +0x530 / +0x531).
- 23:26 Camera test NRO staged in out/sd/switch/mua-nx-cam (Mark's go): mua-nx.nro SHA-256 af176aac...50ce0ec9
  (79.3 MB) and a mua.toml (the 12-15 test toml with mua_cam_third_person and mua_cam_log on); ELF and map
  out/nx/elf/renut_gold_cam_09a.*. codegen (113 written; all 19 camera hooks in app/generated), post_codegen in full
  (1,792 of 1,827 unchanged), hook_bypass_check 361 hooked / 0 bypassed, copy_writeback_check 0 return reports.
  Switch build in app/out/switch-pgouse757 (same PGO profile, LTO, 512 partitions, 0 failed); the folder still has
  the release build's BANJO_RENUT_RELEASE_SHADERS=ON (the configure runs only once), so this NRO is the release
  form: no game shader inside, the installer's shader files next to it, a drop-in for an installed 0.8.0 folder.
  First try stopped at step 6: X_INPUT_STATE needs rex::input::. NRO strings: no personal details.
- Evening: 0.9 third-person camera, first code (not built yet: Mark's go first, another project was building).
  - Reference read for facts only (no licence, nothing copied): Darkcloud's PC "Third Person Mod" v1.4 (MarvelMods
    topic 11548). Its camera is an ASI plugin ported from a Cheat Engine table: it blocks the game's camera writes and
    sets rotation, zoom, a Z offset and FOV 70 each tick; its level-script edits sit on Outsider's Expanded Game mod.
  - The 360 camera (default.xex): one object at 0x82980F28 (vtable 0x8200F164; sub_821EC668 builds it). Update
    sub_821EA6E8: look-at desired +0xA8 / current +0xB4, eye +0xC8 / +0xD4, distance +0x17C / +0x180, pitch +0x308 /
    +0x30C, yaw +0x2FC / +0x300 (Z up). sub_821E72E0 (called at 0x821EAAF0, r4 = eye) builds the camera matrix at +0x198
    from eye and look-at. Settings by name in the reset sub_821EB3C0: camera_dist 350, min/max 205/350, pitch 45,
    north 30; camera_freeview is a developer console mode (bit 0x20 of +0x530), not used.
  - app/src/mua_camera.cpp (mua_cam_third_person, off by default; menu rows "Third-person camera", "Camera distance",
    "Camera up/down"): before the matrix, the eye goes on an orbit (right stick: yaw and pitch) around the game's
    look-at raised 45; after it the game gets its own eye and look-at back. The controller filter takes player one's
    right stick and turns every left stick by our yaw minus the game's. Script command hooks (the table at 0x82014244):
    startCutScene / cinematicStart to endCutScene / cinematicEnd give the picture back to the game's camera; camera
    commands (cameraMove, cameraPan, ...) until cameraReset do too only with mua_cam_tp_over_scripts off. mua_cam_log:
    a line a second. 19 [[midasm_hook]] entries in app/renut_config.toml.
  - Open until the first test: the left-stick turn's direction (mua_cam_tp_stick_turn 1 / -1), whether the game uses
    the right stick itself, whether anything culls by the game's own eye.

- 09:55 Release 0.8.0 (Mark: the game is 0.8.0, not 1.0, until it is played through; the installer is 1.0).
  - Full installer test by Mark: the page in his own browser at 127.0.0.1 made mua-nx.zip (6,086,382,148 bytes, the
    Node build's size); test/check_zip.py on it: 343 entries' CRCs right, deko3d_glsl.bin and deko3d_shaders.bin the
    Node reference build's, 337 game files right (it differs from the Node zip only in the zip's file times). Unzipped
    to a fresh SD folder: "it looked and played great! same as our last tests". The SD files after play: deko3d_glsl.bin
    the installer's (same SHA-256), 2 new pipelines (1,728 to 1,730 records; out/pipeline_list_merged_0.8.0.bin) and
    41 KB of console-compiled variants in deko3d_shaders.bin. So the 757 translator's shaders now have run on the
    console, made by the browser.
  - NRO icon (Mark's: the cover, tools/switch/icon/mua_icon.jpg, 256 px) and version 0.8.0; release notes renamed to
    RELEASE_NOTES_0.8.0.md. The build stamp's commit made it a full LTO relink (512 partitions, about 25 minutes):
    out/release/mua-nx.nro SHA-256 aacc0fbf...4a8d750, 79,230,716 bytes; NACP name, author FurryLilManChild,
    version 0.8.0 and the icon checked in the NRO; stamp a3942db0d9; ELF and map out/nx/elf/renut_gold_release_0.8.0.*.
  - Build stamp code-only (Mark: "unnecessary red tape"): app/cmake/build_stamp.cmake takes the last commit and the
    uncommitted edits outside docs/, *.md, tools/switch/icon and app/nro_version.cmake (the NRO version, moved there),
    so a version, icon or docs change only repacks the NRO.
  - Installer: make_release.py --version 0.8.0 with the 1,730-record list (2,300 variants), the badge shows
    "mua-nx 0.8.0, installer 1.0", a player README for the repo (the base's kept as INSTALLER_BASE.md), the page icon.
    LICENSES.txt still out of the package until the source URL is known.

- 07:40 Release 1.0.0 (Mark: defaults all shadows on; "if you hit a busy area, it's suggested to turn some shadows
  off. play with the shadow toggles to find what you like in that level"; the no-shader release NRO and a MUA web
  installer, Emscripten download OK'd).
  - Release NRO: tools/renut_release_shaders.py (1,192 shaders, no game shader built in), app/out/switch-pgouse757
    turned to -DBANJO_RENUT_RELEASE_SHADERS=ON (same profile, LTO relink, 512 partitions, 0 failed), 07:38.
    out/release/mua-nx.nro SHA-256 e601ab17...cb8b4e34, 79.2 MB (4.2 MB less); ELF and map
    out/nx/elf/renut_gold_release_1.0.0.*. Strings: no personal details (a code name and the Karla licence line).
    Logging off and frame capture off (cvars, not compiled out: this base has no compile-out switch).
  - Installer: C:\MUA-nx\mua-nx-installer, from C:\renut-ultimate\installer 50ee2bc (git archive; local git, no
    remote). game.json for MUA (no packing or re-encodes for 1.0: the port's reads of .lz4b are untested);
    tools/mua_shader_records.py (31 records: 18 entries of z/assetsfb.zip, 13 of muadlc_titleupdate.zip, 1,190
    containers; the 2 in default.xex found by make_release.py); the translator front end reads version 0x10 containers
    as main.cpp does (container_10.h, keyed by their own hash); py/ and shader_common.h synced from this tree;
    wasm/renut_hlsl and wasm/uam rebuilt from this tree with Emscripten 6.0.11 (out/tools/emsdk); CACHE_TAG bnx4 ->
    bnx7 (the NRO's kCacheTag, uam patch 14). make_release.py: 337 game files, 1,192 shaders, 2,296 variants from
    the 12-15 console pipeline list.
  - Node run of the page (test/full_node.mjs, 3 threads): 1,192 shaders, 3,423 variants compiled, the package zip
    6.09 GB in 254 s; test/check_zip.py: 343 entries' CRCs right, NRO and release files as the manifest, both shader
    files the reference build's, 337 game files byte for byte. Against out/deko3d_shaders/glsl_opt: 27 the same,
    1,165 differ, and not only by DXC: that native GLSL is from 12-08, before the 757 sync's translator (12-13), so
    every test NRO since carried the 12-08 package; the page's shaders are the current translator's (new code such as
    the texture format's exponent field from g_UboShared.v[24].z), never run on the console before this test.
  - Staged for the console test: out/sd/switch/mua-nx-release (the package's files outside game_root, and a mua.toml
    with logging on). Still to do: LICENSES.txt as a release file (make_release.py --file), the source URL in it,
    the installer's icon and publishing (Mark's go).

- 06:45 Console test of the 01:19 NRO (renut_017, Helicarrier, 6 min; no crash). Mark: "great results with lights 2
  and 4 on, the others off". The log's light lines show the four slots are not fixed lights: the game refills and
  reorders them as the player moves (the big blue light, radius 1777, went from slot 1 to 2 to 3; new lights came in
  near the end). So "2 and 4 on" means "every other one of the four nearest-ranked lights", about half the shadows,
  wherever you are. Frame limiter slack a frame: all four on, 1,000-1,285 draws, 10-13 ms; 2 and 4 on, 500-1,470
  draws, 3.5-18 ms; 30 fps held throughout (one 10 s window at 28.9). Not an A/B at one spot, so no per-light cost.

- 01:19 Switch NRO staged in out/sd/switch/mua-nx-pgo: SHA-256 ba6eed25...c7cb2542 (83.4 MB), ELF and map
  out/nx/elf/renut_gold_base757_lights.*. The 00:40 per-light switches (below) on the 23:56 build: codegen (113
  written), post_codegen (1,748 of 1,828 files unchanged), copy_writeback_check (0 return reports, the 37 known call
  reports), PGO use with the same profile in app/out/switch-pgouse757 (136 steps, 504 LTO partitions, 0 failed).
  NRO strings checked for personal details: none (a code name and the Karla font's licence line only).

- 00:40 Each shadow light on or off by itself (Mark, after the 23:56 NRO: "going from Game > 3 lights removes one of the
  environment lighting effects I'd like to keep ... can we apply labels to these options, and have EACH of them be
  toggle-able?"). The Murder save's transition passed on that NRO (Mark: "works").
  - The shadow renderer (r14 in sub_823AF1D0) keeps up to four lights at +0x940C, 144 bytes each, the count at +0x964C
    right after them (so the cap kept the first lights in the game's own order: the 4th was the one Mark wanted).
    A light: +0x00 four floats the shader takes first (colour, by the look), +0x10 position, +0x44 radius; two shadow
    maps each (the second with the plane turned round), eight in all.
  - sub_823AF1D0's light loop marks both maps of a light unused (bytes at r31+208), tests its sphere against the
    view, and a light out of view (r9 = 1 at loc_823AF318) goes straight to the next (loc_823AF6C0). The map mask
    (+56+1520, which sub_823AD498 reads as +1576 for the shadow shader's light slots) is built anew from those bytes
    after the loop, every frame. So that branch is the game's own "this light casts nothing this frame".
  - New midasm hook mua_shadow_light_skip at 0x823AF318 (r9, r19, r14): a light switched off takes that branch. No
    guest memory written. It also keeps each light's colour, position, radius and in-view state for the menu label
    and a "[mua] shadow lights 10 s" log line (raw numbers, for the labels' next round).
  - Port menu: "Shadow light 1" to "Shadow light 4" (mua_shadow_light1-4, On by default, live) in place of the
    count row; each row's label is drawn live: "Shadow light 2 (warm, in view)", "(none here)" when the scene has
    fewer lights. mua_shadow_lights (the count cap) stays a toml key.
  - Not known yet: whether a slot keeps the same light while playing an area (the log line will say), and whether the
    colour guess is right.


- 23:56 Switch NRO staged in out/sd/switch/mua-nx-pgo: SHA-256 2c23e8a9...aa95efc46 (83.5 MB), ELF and map
  out/nx/elf/renut_gold_base757_shadows.*. PGO use with the 12-14 profile (pgo-inplace, no new training round), in
  app/out/switch-pgouse757 (134 steps, 504 LTO partitions, 0 failed). In it: the sweep's sub_823BEE18 fix (15:00), the
  memory predictor's rules, and the port menu's Shadows row (Mark: "I demand this to be a setting in the port menu").
  - Port menu: "Shadows" (mua_shadow_lights: Game / 3 lights / 2 lights / 1 light / Off; live; Game the default).
  - Memory predictor (base docs/memory-predictor.md): PC recording build app/out/pc-census, Mark's session at 22:05
    (three recordings in one run), app/src/cpu/hot/silent_stores.txt (16 stores) and prefetch_ahead.txt (18 rules,
    tools/prefetch_tune.py --all-threads --model "--memory 82", stock clocks). The model: game thread -1.4 % on the
    trace the search never saw, its memory waits 7 -> 6 % of its time. Small: at stock clocks the game thread waits
    on memory only about 7 % of its time (Katamari's 43 % was at about 2 GHz). No further predictor rounds.
  - post_codegen run once by hand (the Switch build has no codegen step): 1,664 of 1,828 files unchanged;
    copy_writeback_check.py on the new tree: 0 return reports, the call reports only the known renderer hooks.
- 22:44 Shadow A/B on the console (Mark; NRO 75ee945b, mua_shadow_lights 0, 30 s phases, renut_015): the game's own
  shadows 2,100-2,460 draws a frame, game thread about 28-34 ms; none 560-700 draws, 21-23 ms. About 8-12 ms a frame
  of game-thread time. Mark: "doesn't look nearly as good with them all off": hence the menu row with 1-3 lights.
- 23:10 LSFG cache made on the PC from Mark's own Lossless.dll (tools/lsfg_prepare.mjs with blacklight_reswitch's
  wasm/lsfgprep-bundle.js, portable Node 26.15.0 in out/tools; Mark's OK for both downloads): out/lsfg_cache/Deko3D
  (Performance and Quality, 26 files each), for sdmc:/config/lsfg/Cache/Deko3D. Never committed or shipped.

- 15:00 Sweep of every localized copy for registers they lose (Mark: "do a larger sweep of everything for the same
  problem and fix them all"): new tools/copy_writeback_check.py. It trusts none of the copy tool's narrowing rules. In
  every function body of every copy (1,580 copies, 10,795 bodies) it follows the statements, jumps and labels and keeps
  which locals differ from their context register, then checks:
  - each return: a changed register a caller may read (results, kept registers) must be stored. "May read" is
    tools/reg_liveness.py's LiveOut for a root, and for a member the "live after" of its own copy's calls of it,
    self-calls included;
  - each call: a changed register the callee reads on entry must be handed over first. The entry reads come from the
    site rows (hand-over minus live after); for an indirect call, the caller's indirect masks. A changed register
    reloaded after the call without being stored first is also flagged.
  - Self-test: the 12-13 startup bug put back into a copy of n_8217CF60.h (r3 left out of sub_8245BAF8's returns) is
    found at all three returns.
  - Found and fixed, one more defect: sub_823BEE18 (n_823BEE18.h) lost f1 on one path. Idea 118 (shared_returns in
    tools/localize_native.py) moves a return block's write-backs onto the paths into it, but skipped the path falling
    in from a label right above. Here the loop's empty exit label falls into the shared return with f1 changed by the
    member sub_823BECF8; f1 was stored only on the other path. Idea 120 (call_joins, the same moving for a call's
    hand-over) had the same gap. Fix: neither moves anything at a label with a label right above it.
  - Checked and correct (false reports traced): the members' returns narrowed to their in-copy calls (ideas 104, 119;
    f1 and r3 dead after every such call); 20 calls into renderer hooks (SetPredication, Clear, DrawVertices,
    DrawIndexedVertices, SetIndices, SetPixelShader, SetVertexShader, Resource_Release: every argument each hook
    declares is handed over); reloads of ctr, r11 and one f1 after calls that only ever write them before reading.
  - The two crash functions (sub_82561018, sub_8256EF70) and the freeze thread's copies: nothing left after the fix.
  - Next: codegen and post_codegen again, the checker on the new tree (expect no return or call reports), then the
    memory predictor's PC recording build.

- 14:06 PGO-use NRO run read (Mark; switchlogs/logs/renut_014, crash report 01797275118): 3 min of play.
  - Speed: 30 fps in 11 of 12 play windows at 1,000-1,980 draws a frame; 21.9 fps at 3,036 (14:03:30). Main thread
    92-100 % of a core in the heavy windows; render thread 6-9 ms a frame, GPU 18-22 ms; worst play frames 40-62 ms
    with no waits. Game-thread bound: its time follows the draw count (the 12-07 fit, about 9 ms + 11 ms per 1,000
    draws, gives 42-45 ms at 3,036; measured 45.7). Render thread about 35 % below the pre-sync NRO at the same
    draws (10-12.5 ms at 2,100-2,800 then; 9.4 at 3,036 now): the sync's renderer work is in.
  - Crash at the transition after the Murder save, on XT@82548990 (it presents the loading screen while the main thread
    loads; the same pair spun in the training run's freeze): "[FATAL] Call to invalid or unregistered function at
    guest address 0x00000000" from sub_82561018 (rex_crash.log's abort entry, addr2line on
    out/nx/elf/renut_gold_base757_pgouse.elf), which makes about ten virtual calls on r31 after an interlocked
    decrement of its count at +44: a vtable slot read 0 (a freed or overwritten object, or a wrong r31). Not yet
    traced: next, the guard NRO (tools/build_switch_guard.bat) at that transition.

- 13:57 PGO-use NRO of the synced code staged in out/sd/switch/mua-nx-pgo: SHA-256 75ee945b...76faf32a (80.5 MB), ELF
  and map out/nx/elf/renut_gold_base757_pgouse.*. A fresh folder, app/out/switch-pgouse757 (650 objects with
  -fprofile-use=pgo-inplace, 1,170 steps 13:13-13:57): the old switch-pgouse folder only relinked (ninja does not see
  a changed profile), stopped after 3 steps. Profile: the 12:47-12:56 training session merged into a fresh pgo-inplace
  (549 .gcda, runs 1; the pre-sync one kept as pgo-inplace_pre757; run copy out/console_runs/2026-12-14_gold757_train).
  Test toml: banjo_stall_watch_seconds = 5 and banjo_stall_watch_quiet_seconds = 20 for the freeze below.
- 12:56 Training run's freeze (Mark: "froze on a loading screen"): muasave1 loaded from the menu at 12:55:56, its
  files read until 12:56:04, then no reads; the loading screen drew at 31 fps for 30 s, then frames stopped with the
  main thread and XT@82548990 at 100 % each, no yields (rex_profile.log's last two windows). No stack: the stall
  watchdog is off by default and the profiler took no samples. Cause not yet found.

- 12:35 PGO training NRO of the synced code staged in out/sd/switch/mua-nx-train (Mark: "How about just doing a PGO
  round?"): app/out/switch-pgogen (gold_switch_pgogen.bat: BANJO_PGO=generate, LTO, in place, guard forms off), a fresh
  folder, 1,170 steps 11:08-12:35, exit 0. SHA-256 dad589c0...83254166 (119.2 MB), ELF and map
  out/nx/elf/renut_gold_base757_pgogen.*. The generator rebuild stays deferred (its 13 files: accuracy, no speed).
- 10:57 Fix build console run read (Mark; switchlogs/logs/renut_012): no crash, no new crash report. About 3 min of
  play after 4.2 h at HOME: 25-31 fps at 900-2,150 draws a frame (25.2-26.4 at 2,080-2,150), GPU 18-21 ms, render
  thread 7-12 ms: level with the pre-sync PGO NRO. No mua.toml on the SD (built-in defaults; same speed settings).
  Its PGO profile is the pre-sync code's (functions changed since keep none): hence the new training round.

## 2026-12-13 (Gold track, branch `gold-base757`)

- 23:35 Fix build staged: SHA-256 075be06a...f8a951c9 (out/nx/elf/renut_gold_base757_fix.*), every base step on.
  - The startup crash's cause (from the console's crash log, its memory dump at r10 and out/renut_image.bin):
    localize_native.py's site_after_union (game-code idea 119) skipped a member's calls of itself. sub_8245BAF8 (the
    tree insert of the singleton at 82964768) is recursive: its outside caller sub_8217BD78 ignores r3, its two
    recursive calls read it, so every return of the copy lost `ctx.r3 = l_r3`. The recursion took the wrong branch and
    passed the member's vtable word 820070DC as a handle to its vtable[0] sub_8235FC20 (this + handle*16 + 12 =
    A29D5538). Fix 6ea90633: self-calls count. The steps-off build of 21:22 was the wrong move (it could not touch
    localize_native.py) and is superseded.
  - Still open: sdk/out/win-amd64/rexglue.exe is the 12-10 generator; the sync's generator changes (function scanner,
    gap fill, port 690's table placement) are not in use until it is rebuilt (tools/build_host_local.bat).

- 21:22 Steps-off build staged (SHA-256 09d11bac...2ca900da4; ELF and map out/nx/elf/renut_gold_base757_stepsoff.*):
  post_codegen run with this sync's 14 new switchable steps off (RENUT_BYTE_LOOPS, _MATRIX_ROWS, _DOUBLE_STORES,
  _GEN_CARD_RUNS, _HAND_LIVE_OUT, _INTERLOCKED, _PGO_COLD_COPIES, _PREFETCH_AHEAD, _R1_FULL_WRITES, _R1_SAME_RETURNS,
  _SILENT_STORES, _SINGLE_STORES, _STACK_STORES, _VEC_SPLAT_LOAD all =0). Not yet run.
  - Why: the 17:12 build crashes 8 s into startup, twice, at the same place: the game's allocator returns slot
    A29D5538 (a free physical page) from a garbage handle, in the copy n_8217CF60 (members 8245BAF8 / 8245B2B0).
    A run with the four new guest-memory rules off (ports 554, 580, 724) crashed identically, so not those.
    cc_entry_census and cc_exit_census both clean.

- 17:12 Base sync build staged: out/sd/switch/mua-nx-pgo/mua-nx.nro, SHA-256 4fd0332d...2dd02d32 (ELF and map
  out/nx/elf/renut_gold_base757.*). It carries the shadow-light cap of 12-10 too, so mua_shadow_test.toml measures both
  in one run. Not yet run on the console.
  - The ultimate base's ports 546-757 (f78a0420..c6a1beaa, docs/ultimate-sync.md): ChanseyIsTheBest's 12-11 update
    (render thread about 40 % less, host code on the game threads and core 3 about 30 % less, guest code 5 %+ less on
    Katamari; FXAA, FSR 1 and LSFG, all off by default here).
  - Gold's own work kept: the device offsets (port 601's declaration words through draw.h's kDeviceOwnDeclarationBegin,
    0x2F18; port 612's texture slot chunks at Gold's TextureFetch 0x400, not Katamari's 0x480), shader_common.h's PSIZE
    rows, mua_keys.cpp in place of katamari_keys.cpp (ports 698 and 742 copied into it).
  - Game-code batch 1 from Gold's own console PGO profile (pgo-inplace): hot_edges.txt (1469 edges to 32 leaves),
    hot_functions.txt (3013 functions), 16 more localized copies. localize_native.py now reads port 709's flushed exits.
  - Not yet done: the memory predictor's rules (batch 3) need a PC recording build (RENUT_MISS_CENSUS); the counted run
    and indirect-call census need PC runs. Both are PC builds of about 5 h here.
  - Build fixes on the way: REX_SWITCH_OPUS off (no switch-libopus here; the game has no Opus media) and the base's
    include branch in opus_decoder.cpp / xmo_opus.cpp; the host uam tool rebuilt from Gold's app/thirdparty/uam (the old
    one was configured from the main repo's source, without port 742's dk_h2op).
  - Process slip: MUA2 started a Switch build at 15:40, the same minute as Gold's first attempt; Gold's first two
    attempts overlapped it (both failed early). Later attempts waited for the machine to be idle.

## 2026-12-10 (Gold track, branch `gold`)

- 12:48 Shadow-light cap build staged: out/sd/switch/mua-nx-pgo/mua-nx.nro, SHA-256 12a2aa3a...a0a8dc56 (ELF and map
  out/nx/elf/renut_gold_shadow1.*), with mua_shadow_test.toml (mua_shadow_lights = 0, mua_shadow_ab_s = 30, L3+R3
  frame capture). Not yet run on the console.
  - Why: the 2026-12-10 profile's 22-24 fps frames hold about 34 ms of game-thread work (30 fps frames about 24 ms),
    spread over the game's culling and scene code (82478B78: 64 bounding boxes at a time against planes), already
    copies and memory-bound. Pixel-identical cuts there are worth 1-1.5 ms at most. No draw-distance or detail setting
    exists (alchemy.ini, build.ini, the code's setting names).
  - PC frame capture in the Helicarrier (out/pc_runs/shadow1, Renut, input script, capture at 200 s): 1,484 draws:
    445 to the shadow atlas (1040x1024 depth, eight 512 maps, two resolves into a 1024x2048 texture), 688 to a 512x512
    float pass plus 1 combining it with the atlas into a mask that 136 main-view draws sample, 347 the main view.
    39 % of the 10 s window's draws depth-only. About three draws in four are for the shadows.
  - The shadow renderer's light count (+0x964C) is read by sub_823AF1D0 (map layout) and sub_823AD498 (shader values;
    its result gates sub_823AE970, which draws every shadow pass). app/src/mua_shadows.cpp caps it before each compare
    (midasm hooks 0x823AF1F8 r11, 0x823AD4BC r29). mua_shadow_lights -1 (default) is the game's own picture.
  - PC verification skipped: a full PC rebuild is about 5 h here; Ryujinx cannot run this port (2026-12-04 emu2). The
    console run decides, and its A/B shows both pictures.
- 12:00 Mark: no more test runs that only check; the target stays 30 fps at stock clocks.

- 11:39 Switch PGO use build staged: out/sd/switch/mua-nx-pgo/mua-nx.nro, SHA-256 fa3ff958...4057053 (ELF and map
  in out/nx/elf/renut_gold_pgouse4.*). 1,128 steps, 35 min, no errors. In it:
  - Frame limiter sleeps instead of spinning (app/src/mua_limiter_wait.cpp; three [[midasm_hook]] entries in
    renut_config.toml at the loop compares 0x82121C7C, 0x82121DF4, 0x82121E64 of sub_82121BD8). Sleeps for the time
    left less 1 ms, skips waits over 100 ms; on by default on the Switch only (cvar mua_limiter_wait). Logs
    "[mua] frame limiter 10 s" lines. Pixel-identical: the same frames, the idle time no longer burns a core.
    sub_82121BD8 is no longer a localized copy (it calls a host function now).
  - 7 more localized copies from the 10:30 profile (localized_bulk.txt: 82554C20, 82357858, 825FB900, 8256A080,
    822D05F0, 82261D68, 823E2CA0); bulk is 1,566 copies.
  - Shader screen text: "Loading shaders: N of M"; "later starts skip this" removed (the listed shaders load every
    start; only ones compiled on the console are saved). A second line shows only when the console compiled any.
  - Cache compression (version 2, base port 510) dropped for now (Mark: not a priority).
  - PC guard test skipped (Mark's call).
- Two failed attempts first: stopping the PC build at Mark's say-so cut its automatic post-codegen rerun short (the
  pch lost REX_BSWAP128 and REX_CARD); then a watcher script thought stopped started a build at 10:49 that left a
  stale pch in app/out/switch-pgouse. Fix: codegen and post_codegen in full again, a fresh build folder. Lesson:
  after stopping any build, re-run post_codegen in full before the next one; start builds directly, not by watcher.
- Cleanup: C:\MUA-nx\_to_Delete holds items for Mark to delete (old build folders, old caches, base game files;
  Mark emptied it once already). Base game folder retired; tools/run_pc*.ps1 now default to C:/MUA-nx/game_gold.

- 10:30 Helicarrier profiler run (Mark; NRO 633482e6, build accd1bcc0a, 1020 MHz, 4 cores; out/console_runs/
  2026-12-10_gold_pgo3, renut_006 and rex_profile.prev.log). With the profiler on: most windows 29-31 fps at 900-2,100
  draws a frame; 22-24 fps at 2,480-2,770 draws (game thread 42-46 ms); 28-29 at about 2,000-2,200.
  The console's shader cache equals cache 4 (7f9c04e8): nothing compiled, nothing to merge.
- Rumble (Mark: not felt, no menu row, "turn it off for now, it's not a priority"). The 10-s lines show delivery
  working: every value the game set was sent (no value replaced, longest wait 54 us), and the game asks for 35-40 % on
  the heavy motor in 2 to 8 short pulses per 10 s. app/mua_switch_defaults.toml: input_rumble = false (the game's calls
  are still answered; the motors get zero). In the next build.
- Profile reading. The top of the game thread (all windows: UpdateGuestClock 6.5 %, sub_82547C90 4.4 %, sub_82554C20
  4.3 %, sub_82357858 2.6 %, part of sub_82121BD8's 5.5 %) is the game's own frame limiter, not work.
  sub_82121BD8 is the main loop; at loc_82121DCC it spins, reading the time, while (now - [app+28]) < [app+24] (the
  1/31 s cap: Gold's 31 fps limit). The time read is a virtual call chain: sub_82357858 (seconds = elapsed ns x 1e-9,
  or a cached value when its flag is set) -> igTimer slot 0x60 sub_82554C20 (elapsed) -> slot 0x8C sub_82547C90 (QPC
  minus start, times a float scale) -> sub_82672818 (mftb) -> UpdateGuestClock. Vtables: igTimer at 0x82064158, the
  clock object's at 0x82030020. Each read is already lean (the counter read and a float conversion chain); the count
  is what is high, and only in frames faster than 32.3 ms. Even in the 24 fps windows the chain is about 15 % of the
  thread's samples (frame times swing between fast and slow frames), so the real per-frame work in heavy frames is
  the rest: the hot copies 8251BA50, 82478B78, 8252D818, 82397230, 82234F50, 82458A28 and Renut's per-draw capture
  (MarkedDelta, QueueDraw, CaptureDelta, about 6 %).
  Threads: the game thread and two game workers (XT@82628D60, 40-44 % each) share cores 0-2 at priority 0x3B; the
  spin holds one of those cores while it runs.
  Proposed next (needs Mark's go: a codegen run and a full rebuild): a [[midasm_hook]] at the spin that sleeps until
  shortly before the target and leaves the exact check loop in place (only the number of time reads changes; the
  getter chain writes nothing but its own stack), plus a Gold hot-copy refresh from this profile with the spin
  excluded.

## 2026-12-09 (Gold track, branch `gold`)

- 22:05 Staged in out/sd/switch/mua-nx-pgo: the PGO build (same profile) with the menu cleanup, MUA's player toml
  and the rumble line; LTO relink only. mua-nx.nro SHA-256
  633482e6b00a4ea7ee7f2b78052c5dba378079085448dca4818867a54ee075cb, ELF out/nx/elf/renut_gold_pgouse3.stripped.elf.
  Next run (Mark): the Helicarrier with mua_profile.toml, for the profile and the rumble line.

- 22:10 Port menu cleanup (Mark: untested rows left over from other ports go; rumble is not felt on the console; Joy-Con
  sideways stays allowed). game_menu.cpp hides frame_cap, the right-stick throttle, MSAA, SMAA, 4-core mode, the fixed
  and dynamic resolutions, brightness, language and rumble (keys keep their tested defaults). Shown: FPS counter, Xbox
  button layout, Joy-Con sideways and its stick, menu buttons, menu colour, font and opacity; the P1-P4 Controls and
  Achievements tabs. app/mua_switch.toml (the player's mua.toml when missing) rewritten for MUA from Katamari's text,
  same values; katamari_dlc_unlock_packs dropped (its default is the same false). Not built yet: goes with the next
  optimization build. Open: rumble (input_rumble is on, nothing felt). Correction: 4-core mode is in use (the logs: process cores 0xF,
  the forwarder's NPDM in place); its row is hidden and it stays on.
- 22:40 Rumble: the logs show the game's rumble reaching the driver ("rumble ready on npad 32 (handheld, 2 motors)",
  "first rumble sent ... heavy motor 0.35", no send failures), but that line is written when the value is handed to
  the rumble thread (blur-nx's RumbleSender, priority 0x3B, the process's default core), not when it is sent; the
  thread sends only the latest value per pad. switch_input_driver.cpp now logs a 10-s line while the game sets
  vibration: calls, calls with a motor on, changes, the largest value asked, and the thread's sends, sends with a
  motor on, values replaced before sending, longest wait and largest value sent. Compiled; in the next build.

- 21:40 Second PGO NRO run on the opening level (Mark; out/console_runs/2026-12-09_gold_pgo2, renut_005, 1020 MHz):
  "definitely better, not quite a steady 30" (Mark, from many plays of the level: the short log is representative).
  Helicarrier windows 25-30 fps where the first PGO NRO gave 20-26; game thread 39.5 ms at 2,537 draws (first PGO NRO
  42.9 at 2,593), 35.6 at 2,242 (36.2 at 2,149), 32.4 at 1,936. Render thread 9-11.5 ms, GPU 19-22 ms: the game
  thread is the limit, at about 11.5 ms per 1,000 draws. Profile toml staged: out/sd/switch/mua-nx-pgo/mua_profile.toml
  (switch_profile_stacks = true; rename to mua.toml for one run).
- 21:40 Port menu review (Mark asked for a cleanup for release): rows a key of this build defines show; two belong to
  other games (Framerate cap with 60 fps / Off and "busy tracks" text, from pgr3-nx; Right stick throttle, a racing
  row); 4-core mode shows (default on) but was never tried in this port; MSAA's help quotes another game's cost. The
  player toml carries katamari_dlc_unlock_packs. Controls: P1-P4 tabs remap each Xbox button to a Switch button, live.

- 16:21 Second Gold PGO NRO staged in out/sd/switch/mua-nx-pgo: the profile rebuilt from both training runs
  (`pgo_merge.py <both streams> pgo-inplace --all --gen-build` the training NRO: runs = 2, 542 .gcda; the first
  profile kept aside in the scratchpad), app/out/switch-pgouse cleared and built again (1,127 steps, about 40 min, no
  profile mismatch). mua-nx.nro SHA-256 6e619d7d8a557a6a4976ecead8336214ae5d81c3a9a09d94a8f6fdeefa305e94 (71.6 MB),
  ELF out/nx/elf/renut_gold_pgouse2.stripped.elf; cache 4 (47,024) and prepare list 5,742.
- 15:55 Opening-level training run read (Mark; out/console_runs/2026-12-09_gold_train2, renut_004, the training NRO
  4f94388e, CPU 1020 MHz): about 18 min of play (15 min asleep or at HOME cut out), the Helicarrier (heli1) throughout,
  stream 8.7 MB; its shader cache equals cache 4 (nothing compiled).

- 14:55 Second training run asked for (Mark: the opening level is the one place still slow). No code changed since the
  training NRO (4f94388e; only docs and the profile since), so out/sd/switch/mua-nx-train keeps its NRO (841578654d...)
  with cache 4: 47,024 variants (the PGO run's console cache merged, 153 compiled from its list, 0 failed, index
  checked), prepare list 5,742. Plan: merge banjo_pgo_1 (2026-12-09_gold_train) and the new stream together with
  `--all` into a fresh pgo-inplace, then the use build again.
- 14:50 PGO NRO stock run read (Mark; out/console_runs/2026-12-09_gold_pgo1, renut_003, CPU 1020 MHz in all 262
  windows, about 44 min of play): 227 windows at 29 fps or more, 14 at 25-29, 21 under 25 (mostly loads and
  transitions). Game-thread time a frame against draws a frame, against the base's last LTO stock run (2026-12-07,
  renut_017): 25.5 ms at 1,500 draws (base 30.2), 31.1 at 2,000 (36.2), 35.7 at 2,400 (41.0): 13-15 % less.
  The slow spot is the opening level (Helicarrier, new file, 14:46:52-14:47:42): 2,100-2,800 draws a frame, 20-26
  fps, game thread 36-49 ms, render thread 10-12.5 ms, GPU 19-22 ms; about 15 % above the fit at its draw counts.
  8 uam compiles in the whole session.

- 11:07 Gold PGO NRO staged in out/sd/switch/mua-nx-pgo: app/out/switch-pgouse (`BANJO_PGO=use`, otherwise the
  training build's settings: LTO, in place, guard forms off, 4 jobs), 1,127 steps in about 40 min, exit 0; 643 objects
  built with the profile, no profile mismatch (the 4 "mismatching definition" notes are LTO's Vulkan-header ODR notes).
  mua-nx.nro SHA-256 76b33c72be9cdb7718ad9e972f51a35b613eb7c448b4a8ef085690fa001f2d32 (71.7 MB), ELF
  out/nx/elf/renut_gold_pgouse1.stripped.elf. Cache deko3d_shaders3.bin: 46,863 variants (the console's cache merged,
  43 compiled from the training run's list, 0 failed, index checked); prepare list 5,523.
- 10:25 Training run read (Mark; out/console_runs/2026-12-09_gold_train): about 27 min of play (3 h 14 min asleep or
  at HOME cut out by the guest clock), clean, stream banjo_pgo_1.stream 8.8 MB. Shader prep 5,519 variants in 10.1 s,
  0 compiled, 0 failed. `pgo_merge.py ... pgo-inplace --gen-build` (the training NRO): 542 .gcda files (the other
  objects never ran). Instrumented, so its fps (113 of 163 windows under 20) is not a measure.

## 2026-12-08 (Gold track, branch `gold`; details in docs/gold-track.md)

- 14:31 Gold PGO training NRO staged in out/sd/switch/mua-nx-train (Mark's go): app/out/switch-pgogen
  (`BANJO_PGO=generate`, LTO, in place, guard forms off, 4 jobs), 1,127 steps in about 70 min, free commit over 13 GB
  at the start. mua-nx.nro SHA-256 841578654da88e8c8c0824b347867d264e9043079d36193923a5dafe4b3a8752 (104.2 MB), ELF
  out/nx/elf/renut_gold_pgogen1.stripped.elf. Shader cache with the first console run's 3 compiles merged (46,813
  variants, index checked), prepare list 5,519.
- 13:40 First Gold console run (Mark; out/console_runs/2026-12-08_gold1): boots, the base save loads, the DLC
  characters are there and their voices play, a level plays. 5,519 variants prepared in 11.5 s, 3 compiled in play
  (244 ms mean). The `muadlc:` probes for voice streams fall back to the disc copies (all present); the `update:`
  `.zsm` probes name files on neither disc.
- 13:10 Gold console test folder complete (out/sd/switch/mua-nx): NRO titled "Marvel: Ultimate Alliance Gold"
  (SHA-256 89ae7e40...), deko3d_shaders.bin 46,810 variants 0 failed (20 min) with its index, deko3d_prepare.txt
  5,519, logging toml; game_root from C:\MUA-nx\game_gold. Time on the Gold track today: about 5 h 25 min.
- 12:25 Gold Switch NRO built with LTO (12:06, SHA-256 599dbb67...; about 40 min); shader package 1,192 of 1,192.
  Base pipeline lists and predictions moved to Gold's shaders (619 pairs, commit 82806a4f); the DKSH cache of 46,810
  variants compiling (6 jobs, about 2 h).

- 11:15 Gold PC build draws (the title update's 573 shaders added to the dump); Mark's console save loads into
  the Stark Tower hub; 0 differences in every guard run (goldguard2-6).
- 10:09 First Gold PC build (snapshot size, two imports fixed).
- 09:05 post_codegen in full started on Gold's tree (out/post_codegen.log).
- 09:00 Renut's hooks moved to Gold's addresses (306 moved, 12 state hooks added, 0 left without an address; commit
  30768943); mua_stream_trace's four hooks moved. Whole-library sweep on both trees: the same 3 unhooked entries reach
  ring writes in base and Gold; every Gold-only entry read and explained.
- 08:50 Device offsets moved to XDK 2.0.4929's layout (docs/gold-device-layout.md; commit 2e3c21fd).
- 07:45-08:26 Gold codegen, boundaries (one shared tail, 12 thunk leaves), function and data pairing, the audits again
  on Gold's code, the lists moved. Time on the Gold track so far: about 1 h 20 min.

## 2026-12-07

- 16:05 LTO + PGO build staged. Training (out/console_runs/2026-12-07_pgogen1_train): one session, 12:26-15:24 with
  sleeps, 57.6 min of play over the next levels of Mark's save, 330 gameplay windows (156 under 1,000 draws a frame, 25
  over 1,600, none over 2,200: the heaviest fights are thin in it); one stream, 9.1 MB. `tools/pgo_merge.py ...
  pgo-inplace --gen-build app/out/switch-pgogen/renut.nro`: 545 .gcda files (pgo-inplace/, not committed). Build
  app/out/switch-pgo-use (`BANJO_PGO=use`, `BANJO_SWITCH_LTO=ON`, shaders built in as the training build, so the code
  matches the profile; not `BANJO_RENUT_RELEASE_SHADERS`): no profile mismatch in the log (only Vulkan-header ODR
  notes). mua-nx.nro SHA-256 81981cb44d3396a70b3195219af8013fd550428a7a3c2b5e02d09f9f601c236d (69.5 MB), ELF
  out/nx/elf/renut_pgo1.elf. Shader cache deko3d_shaders8.bin 46,206 variants (0 failed; the two runs' 110 console
  compiles merged), index checked, deko3d_prepare.txt 4,907 variants.
- 15:30 A second LTO stock run turned up in the logs (renut_017, 10:56-11:36, before the training build was staged;
  out/console_runs/2026-12-07_lto2_stock): 36.5 min of play, fps mean 27.5, median 28.6. Fit: 30.2 ms at 1,500 draws,
  41.0 at 2,400 (renut_016 28.2 and 38.5; 013 before LTO 31.0 and 40.2). LTO alone: no gain.

- 11:40 PGO training build staged (Mark's go, 2026-12-07). Folder app/out/switch-pgogen (`BANJO_PGO=generate`,
  `BANJO_SWITCH_LTO=ON`, 2 LTRANS jobs, 4 compile jobs; in place, guard forms OFF, so the profile goes to
  pgo-inplace/): 1,130 steps in about 52 min, free commit never under 8.6 GB. mua-nx.nro SHA-256
  dbd7335dc732f83357354154b113f08fba4a0b9f04e1b53c504677005f50c202 (101.8 MB), ELF out/nx/elf/renut_pgogen1.elf. Shader
  cache deko3d_shaders7.bin (45,370 variants, 0 failed; the LTO run's list and its console cache merged in), index
  checked, deko3d_prepare.txt 3,793 variants. Same code as the LTO build (1,573 copies, n_8259EAC8).

- 11:00 Stock play run of the LTO build (out/console_runs/2026-12-07_lto1_stock, renut_016, 1020 MHz throughout;
  13.5 min of play around a 56 min sleep). Much heavier fights than any run before: mean 2,443 draws a frame (013:
  1,451), up to 3,949; fps mean 25.8, median 27.4, 4 min at 18-22 fps (10:38-10:42, 2,600+ draws). Game-thread time a
  frame against draws a frame, fitted over every gameplay window: LTO 28.2 ms at 1,500 draws, 38.5 at 2,400; the
  1,046-copy stock run (013) 31.0 and 40.2; the 1,046-copy profiler run (015) 28.6 and 38.9. By bins: 2,200-2,600 draws
  34.9 ms (013 42.0, n=14; 015 37.1), 1,900-2,200 36.9 (013 36.7), 1,600-1,900 37.0 (013 32.8, n=5). So LTO plus 527
  more copies shows no clear gain: 0 to 5 % at most, inside the spread between scenes. Draws a frame is a weak load
  measure (011 and 013, one build, differ by 9 ms at 2,000 draws). uam 2 compiles (296 ms each), no errors.

- 01:20 LTO build staged (Mark's go, 2026-12-07: LTO now, PGO after this build is measured). Switch folder
  app/out/switch-lto (`BANJO_SWITCH_LTO=ON`, 2 LTRANS jobs, 4 compile jobs; the everyday app/out/switch stays without
  LTO): mua-nx.nro SHA-256 3b2b9435a1468a3f2de1be5caf50282311f1384ccd3066b9ae47eee577279ac5 (69.1 MB; 63.8 MB without
  LTO and with 1,046 copies), ELF out/nx/elf/renut_lto1.elf. Free commit stayed above 2.5 GB through the link. Shader
  cache deko3d_shaders6.bin (45,339 variants, 0 failed: the six console lists, the merged console cache with its 6
  run-time compiles, 477 new), its index (--check matches), deko3d_prepare.txt 3,752 variants (was 3,011). No emulator
  check: the stock Ryujinx here stops at the arena (2026-12-04, emu2).
- 00:45 PC guard hotguard6 (300 s, every call): 1,258 copies reached, 137.3 million calls compared, 0 differences
  (3 differed once and not when repeated: other threads' inputs); sub_8259EAC8 4.84 million compared, 0.
- 00:20 PC guard hotguard5 found sub_8282A150 again (r4 at return, as hotguard1 on 2026-12-05): its "# out:" line
  was ignored by tools/hot_eligible_batch.py, which put it back in the batch. The batch tool now treats "# out: ADDR"
  as listed; the line removed (1,573 copies).
- 00:00 PC build with -j 5 took free commit to 1.6 GB (five clang++ at 1.7 GB each): own tree stopped (cmake PID
  79676) and resumed with -j 3.
- 23:45 Profile read (out/console_runs/2026-12-06_hot3_stock_profile: renut_014 5.8 min sampler off, renut_015 18.8 min
  sampler on, 1020 MHz throughout). Main thread 82.2 % of a core at 28.0 fps; samples: copies 71.4 %, host 16.0 %,
  generated 10.5 %. Top: sub_82501860 6.9 %, sub_82512C00 6.4 % (7.0 % before the native), sub_824606A8 4.4 %,
  sub_82526B90 3.5 %, CaptureDelta 3.2 %, sub_82381EB0 3.1 %. n_8259EAC8 is inlined into its caller's copy; its
  fallback (the noinline f_sub_8259EAC8) took 10 samples, so the native almost always runs. sub_824606A8's top window
  (28 % of it) is a vector dot product then a load stalled after the store: memory, not removable by hand. Machine
  track: the profile merged (+228) and an eligible batch (+300): 1,574, then 1,573. Re-read the base's
  hand-and-machine-optimising-guide.md: its order is PGO + LTO first (SASRT: game thread 29.8 -> 24.6 ms, +9.2 % fps),
  copies second (-4 % game thread), hand natives last. This port had neither LTO nor PGO; Mark chose LTO now.

## 2026-12-06

- 23:20 Stock play run of f91767ca (1,046 copies + n_8259EAC8 ON; out/console_runs/2026-12-06_hot3_stock,
  renut_013, 31.2 min of play, 1020 MHz throughout per the profile report, sampler off). fps mean 28.4, median 29.5,
  111 of 187 gameplay windows at 29+. Scenes differ from the earlier runs, so compared by load: game-thread time a
  frame ((1000 ms - waits for the renderer) / fps) binned by draws a frame against the 151-copy stock play run:
  1300-1600 draws 31.8 -> 29.4 ms, 1600-1900 36.9 -> 32.8 ms (-11 %); against the 687-copy stock profiler run
  (sampler on, so it flatters this build a little): 1600-1900 36.5 -> 32.8, 1900-2200 40.4 -> 36.7 ms. The profile
  report's main-thread CPU a frame at equal fps bands agrees (25-28 fps 38.2 -> 35.2 ms, 28-29.5 fps 34.6 -> 29.9 ms).
  No split of the native from the 359 new copies (no in-run A/B). uam 3 compiles (326 ms each) near the end, a new
  area; the console's pipeline_list.bin is archived for the next cache merge. renut_011 (687 copies, 16.5 min) runs
  about 1.5 times faster a frame at equal load than the 687-copy stock run, matching 1581 MHz: not used as stock.

- 18:00 Profile read (logs/rex/rex_profile.log, build a939883e+changes = dc0976c3, 70 gameplay reports at 1020 MHz):
  main thread 94.2 % of a core (max 124.5 %) at 26.9 fps, render thread 37.9 %; main thread samples: copies 67.0 %,
  host 16.0 %, generated 14.8 %. Top: sub_82512C00 7.0 %, sub_82501860 6.8 %, sub_824606A8 3.9 %, sub_82526B90 3.5 %,
  sub_82381EB0 3.4 %, Renut CaptureDelta 3.0 %. The 151-copy build's stock profile holds one gameplay report only, so
  no profile A/B of the copies exists. Machine track: the profile merged into localized_bulk.txt (--min-samples 1
  --merge): 359 more, 1,046 in all. Hand track (docs/optimising-functions.md's gate): sub_8259EAC8, the scalar 4x4
  product inlined in sub_82512C00's copy (its float blocks 579 of 21,006 main-thread samples, 2.8 %; each row and
  column reloaded byte-swapped for every output behind the previous store) got the first native of this game
  (banjo_hand_natives.h n_8259EAC8, key mua_hand_matrix_product, hand.txt and localized.txt lines). Left: sub_82501860
  (field loads over a dispatcher: cache misses; its search loop at +0x2a0 is 2.0 % but needs the whole 800-line
  function by hand). PC build with 12 jobs ran the machine to 0.4 GB free commit (1 GB a compiler with the bigger
  shards): stopped (own tree only) and rebuilt with -j 6. PC guard (out/pc_runs/hotguard4, 300 s): 488 of 1,045
  copies reached, 36.0 million calls compared, 0 differences; sub_8259EAC8's hook 481,602 calls compared, 0.

- 17:30 Stock profiler run of dc0976c3 + cache5 (out/console_runs/2026-12-06_hot2_stock_profile, renut_010,
  11.8 min of play, sampler and stacks on). uam 0 compiles all session; the returned deko3d_shaders.bin is
  byte-identical to the staged one, so every variant drawn was in the cache (the first session with none
  compiled). fps mean 26.6, median 27.0 (the 151-copy run: 28.0 / 29.3, sampler off), but the scenes differ
  (GPU 23.8 against 20.6 ms a frame) and stack sampling costs time, so this is no A/B. The profile report was
  not in the copied logs (logs/rex is the earlier run's, byte for byte); asked for it.

- 11:20 Shader predictor taught the boolean constants (tools/deko3d_variant_predict.py --bool-swaps, --bool-independent;
  docs/shader-variant-predictor.md). The stock run's 21 missing pixel variants (of 327) all equalled cached records
  but for booleans 1128-1149 (MUA's per-light enables 1132-1140 and two fixed groups). Hold-out (PC and 2026-12-05
  lists predicting the stock run): 306 covered before, 323 with --bool-swaps 8 --bool-independent 1132-1140. Cache
  rebuilt with predicted3.txt (24,461 more pipelines): 44,855 variants (28,894 compiled on the PC, 0 failed), 218 MB,
  staged with its index; the NRO is unchanged (dc0976c3...).

- 10:32 Switch NRO with 687 localized copies staged: mua-nx.nro SHA-256
  dc0976c39bb429bc60cea12f970cdd1e81abf9b9f25bc830e18448455fd6990d (62.6 MB, +3.0 MB for 536 copies), ELF
  out/nx/elf/renut_hot2.elf. Shader cache 15961 variants (155 new: the console's stock-run cache and its 13 blocking
  compiles), deko3d_prepare.txt 3011.
- 10:24 PC guard run hotguard3 (300 s, every call): 577 of 687 copies reached, 130 million calls compared, 0
  differences, 0 errors.
- 10:00 Machine track by the base's docs/optimising-functions.md ("Every opportunity"): the bulk list remade with
  --min-samples 1 --merge (151 -> 387), then tools/hot_eligible_batch.py --count 300 (0 uncopied callees: the list is
  closed under direct calls; 300 callers of copies). Stale mentions checked: of 321 generated-function addresses that
  sources name, all but 2 are this game's own Renut D3D hooks (renut_engine/gpu/d3d/hooks), so none to free.
- 09:30 Console run of hot1 at stock clocks (Mark, renut_007, about 10 min, CPU 1020 MHz in all 61 reports, sampling
  off; kept in out/console_runs/2026-12-06_hot1_stock): 28.0 fps on average, median 29.3, 17.8-36.2 (the stock test of
  2026-12-04: mostly 17-23). Dips to 22-26: game thread 100 % of a core, renut render about 40 %. The three lowest
  windows (about 18 fps) had the game thread at 61-84 %, not CPU-bound; 13 blocking uam compiles in the run. 0 errors;
  shader prep 2797 variants in 5.8 s, 0 compiled.

## 2026-12-05

- 07:52 Switch NRO with 151 localized copies staged (in place): mua-nx.nro SHA-256
  f022448290b0f7536e3c5ff32ab4dda69347f6dba59a7cb2a6c13f836d31bc0e (59.6 MB), ELF out/nx/elf/renut_hot1.elf. Shader
  cache 15806 variants (3 new, the console's cache merged in), deko3d_prepare.txt 2797.
- 07:45 PC guard run hotguard2 (300 s, banjo_cpu_verify, guard on every call): 150 of 151 copies reached, 128 million
  calls compared, 0 differences, 0 errors. hotguard1 (152 copies) had one: sub_8282A150 returned r4 0x7010fd60 where
  the original gives 0x7010fd88; kept out with a "# out:" line (5 samples).
- 07:20 Hot functions (step 6): app/src/cpu/hot/localized_bulk.txt written by tools/switch_hot_bulk.py --min-samples 3
  from the console profile (152 functions; 49 small, 10 tiny leaves, 2 MMIO forms left out). The first PC build
  failed in 5 copies: the generator's "REX_MUSTTAIL return sub_X(ctx, base);" tail calls came out as "REX_MUSTTAIL
  return { call; stop check }". tools/localize_native.py plain_calls now reads them as "{ sub_X(ctx, base); return; }".
- 07:00 Console runs of cf71728e (Mark: a standard run, then a profiler run; logs kept in
  out/console_runs/2026-12-05_diet1). Both at CPU 1581 MHz (the profile log's clock line every 10 s), not stock.
  Gameplay 29.7 fps on average (22.8-31.0, the game's 30 cap mostly held); game thread 81 % of a core (max 98 %),
  84.7 % generated code, flat (top sub_82501860 4.4 %, sub_82526B90 3.6 %, sub_824606A8 3.4 %, sub_82599030 3.2 %;
  Renut's CaptureDelta 2.6 %); renut render 30 %, XMA 7.8 %. Mid-play shader compiles: 0 and 1 (46 the test before).

## 2026-12-04

- 22:43 Switch NRO with the codegen options (cf71728e) staged: mua-nx.nro SHA-256
  76740c96674a4f2a5f5b1b4da831db270d3605c2d12cbf90e8432795c833a49a (59 MB, was 63: the register traffic gone), ELF
  out/nx/elf/renut_diet1.elf. Shader cache rebuilt with the console's second list and cache merged: 15803 variants
  (all 14689 of the console's), 95 MB, 0 failed, with its index; deko3d_prepare.txt 2793 variants (was 2037). The
  predictor on the bigger sample: 1515 records, 90 of 605 pixel shaders drawn.
- 22:30 Codegen options audited and turned on (app/renut_config.toml; scratch trees out/cg_audit): non_volatile_as_local
  (v64-v127 kept), elide_lr_stores, non_argument_as_local with 2218 kept functions (2216 MSVC unwind funclets reading
  r12, sub_8283AC28 and its callee). read_before_write: 22 reports, none a real fragment (setjmp and its jump-buffer
  savers; 18 whole functions with __savegprlr prologues on infeasible paths). Found on the way: longjmp_address was
  0x8282F320, inside the real longjmp sub_8282F310 (17 callers), so no call was ever treated as longjmp; corrected.
  Console profile (Mark, switch_profile_stacks, 16 gameplay reports, 26.9 fps mean, 20-31): game thread 87 % of a core
  (78 % generated code, flat: top sub_82501860 3.9 %, sub_82599030 3.5 %, sub_824606A8 3.5 %; 20 % host, Renut's draw
  capture on the game thread about 6 %), renut render 26 %, XMA 7 %. Flat as expected without the options; the
  hot-function work (steps 6-7) uses a profile of the new build.
- 22:05 Console test of c4d3d42c (Mark, handheld, stock clocks, play toml): music right (0 XMA errors in renut_002.log,
  2239 the test before; kevent_guest_reset fired 8 times as on the PC). Shader prep: 2037 variants of 574 shaders in
  3.9 s, 0 compiled. Still 46 uam compiles in play (227 ms mean) in places no list had reached: the console's new
  pipeline_list.bin and deko3d_shaders.bin (switchlogs) go into the next cache. Gameplay 15-30 fps, mostly 17-23. The
  profile log's per-thread CPU (no stack samples in this run) at 15.4 fps: game thread "Main XThread" 100.2 % of a core,
  renut render 28.7 %, XMA decoder 10.1 %: CPU-bound on the game thread alone. Codegen still lacks the three audited
  options (non_volatile_as_local, elide_lr_stores, non_argument_as_local; renut_config.toml header).
- 18:09 kevent_long (PC, 480 s, kevent_guest_reset on): 0 decode errors, gameplay a steady 31 fps to the end, no
  hang or stall; the XMA frame cache and verify lines clean.
- 18:00 Switch NRO built (63 steps, about 1 minute) and staged in out/sd/switch/mua-nx: mua-nx.nro SHA-256
  c4d3d42cfd0e2810960e5e4a9690d3cf9e5836af87e8ee2ba4b22697d1479c95 (music fix, FPS target, prepare list on; ELF
  out/nx/elf/renut_kevent1.elf), deko3d_shaders.bin (2fba11dc...) with its index (tools/deko3d_cache_index.py, so the
  first start does not walk 90 MB), deko3d_prepare.txt, mua.toml (logging, MSAA off) and mua_profile.toml (the same
  plus switch_profile_stacks, for one profile run toward steps 6-7: no separate build needed). The old
  deko3d_variants.txt is not staged: the console's variant log appends to that name.
- 17:56 Shader cache built (out/deko3d_shaders/deko3d_shaders.bin: 14643 variants, 90 MB, 0 failed; a superset of
  the console's 1061) and deko3d_prepare.txt (the recorded runs' 2037 variants, all in the cache), read before the
  game draws (s4ep2_prepare_shaders_list in app/mua_switch_defaults.toml). Switch build started.
- 17:51 Shader predictor (base docs/shader-variant-predictor.md): tools/deko3d_variant_predict.py on the PC's
  pipeline list and the console's (991 records, 41 of 605 pixel shaders drawn): 7821 pipelines predicted. The score
  cut cannot be calibrated yet: the PC list predicts at most 42.7 % of the console's (15 % shared outright; the
  console's was recorded at 4x MSAA), so every prediction is compiled. With --code-copy 4:6 --res-copies
  --res-odd-heights and the console's cache merged: 22452 pipelines, 14619 stage variants (1037 of the console's 1061
  among them, the rest kept by the merge). Version 1 cache (no Python 3.14 here for the zstd dictionary).
- 17:47 Music fixed on PC (8189f1ce, base handoff 10). Root cause: the stream thread (sub_823A8E58) resets its
  manual-reset KEVENT with an inlined store of 0 to the header (sub_8248C688), then waits with no timeout. The SDK's
  host event stayed signaled, the wait returned at once, and the thread re-ran stale request slots, re-reading old
  128 KB chunks of heli1_v.zss into the music's XMA buffers while they were decoded. Found with a write trap on the
  buffers (the writer's stack: the stream thread's memcpy from its staging area) and pass-through hooks on the four
  ring producers (mua_stream_trace: they queued normally; the consumer re-ran). Fix kevent_guest_reset (default on):
  XEvent writes the header's signal state on Set/Pulse/Reset and resets the host event before a wait when the header
  says 0. Same build and input, 160 s into gameplay: off 6356 decode errors, 400+ stream reads; on 0 errors, 44
  reads, gameplay at 31 fps. The console's 255 slow heli1_v.zss reads (11 ms mean) were this spin: to confirm on the
  console. FPS overlay target (4d257a4d): the cap shown is the game's own (/30 in gameplay), from the shortest frame
  each second.
- 16:50 xma_watch1: the game copies the music into its XMA buffers itself (no file read lands there), marks the
  refilled buffer valid 70 ms after release, but writes its data only when the decoder enters it, 2.25 s later, and
  keeps writing while it is read. The decoder races through stale data. Next: find the copy and what paces it; the
  likely fix is stopping at the buffer change so the guest's copy runs first (docs/mua-notes.md).
- 16:44 Port menu opens with + and - held together (Mark's request): input_menu_combo's default is PLUS+MINUS
  (switch_input_driver.cpp; the base's asura_input_menu_combo_whole_hidden keeps both from the game while held), and
  "(+)+(-)" is the menu row's first choice. A player toml already holding input_menu_combo keeps its own. Music
  diagnostics added, off by default, not yet run: mua_xma_watch (valid-bit changes and changes of the buffer being
  read, music contexts only) and mua_trace_read_phys (NtReadFile reads landing in the music buffers, by physical
  address). Switch NRO built and staged 16:44 (SHA-256 db1dd493...), ELF out/nx/elf/renut_combo1.elf.
- 16:04 In-game music (the console's "sped-up background tracks"), cause found, not fixed. The music is 4 mono XMA
  streams interleaved packet by packet (packet skip 2-5) in two 64-packet buffers (1F527800, 1F548000) shared by 4
  contexts. Captured buffers (mua_xma_capture, now keyed by content too) chain with no error through buffers 1 and 2
  (tools/mua_xma_check.py; 410-411 frames a stream). At the change into buffer 3 (buffer 1's address refilled) the
  copies different contexts took within 0.15 s differ: one has new packets, three still the old buffer 1, and later
  copies of the same address change piece by piece. The decoder reads the refill while the game is writing it, loses
  sync (FFmpeg errors begin at frame 410 of the codec), and buffer 3 is used up in about 1 s instead of 2.4 s (frames
  dropped: the music runs fast). Errors vary 2,000-16,000 between identical 160 s runs (timing). Two changes by the
  packet rules (the stream's packet kept across a buffer change; no swap while both buffers are empty) are in
  behind mua_xma_keep_skip_across_buffers, OFF: with them on the errors did not change. Switch NRO not rebuilt (the
  staged one, 48f78f73, has the FPS counter and the old audio).
- 15:40 FPS counter in the port menu (055cc1f1): "FPS counter" Off/On, live; shown fps against the target with
  colour, frame time, slowest frame of the last second. Switch NRO rebuilt and staged (sha 48f78f73...).
- 15:20 Console test folder out/sd/switch/mua-nx (NRO, a logging toml, deko3d_shaders.bin: 908 variants from the PC's
  pipeline list, 0 failed, and deko3d_variants.txt); ELF in out/nx/elf. Handoffs 6-9 in C:\MUA-nx\out.
- 15:15 Ryujinx emu2: the NRO starts (build stamp, deko3d swapchain, shader block) and stops at the guest memory arena:
  every AllocFixed commit 0xE401, Ryujinx "MapProcessCodeMemory() = InvalidHandle". The stock Ryujinx rejects the
  current-process pseudo-handle the code passes when there is no loader; the base's private patched Ryubing accepts
  it. Not fixable here: the console is the next test.
- 15:17 (clock read 15:14 at the end: written a few minutes ahead) Ryujinx emu1: the EmuDeck Ryujinx ended at start (no Config.json in C:\ryu-data\mua, so its default turned on
  file logging into a Logs folder its install folder lacks). Config.json made for this port's data folder from the
  EmuDeck one with file logging off (the original untouched). game_root on the emulator SD is a junction to
  C:\MUA-nx\game. emu2 started.
- 15:13 renut.nro linked (63 MB). Two stops on the way: no switch-libopus in devkitPro here (now optional:
  REX_NO_OPUS), and 10 compile jobs took commit memory to 5 GB (stopped by PID, resumed with 6 jobs).
- 14:55 First Switch build started (tools/build_switch_local.bat). The Switch shader package: 619 of 619 translated
  and compiled by uam (14 vertex, 605 pixel, 0 failed), app/out/renut_switch/deko3d_glsl.bin 1.5 MB.
- 14:52 (the 15:00 and 15:07 times first written here were ahead of the system clock; corrected) Step 4 begun. uam 1.1.0 built with MSYS2's MinGW GCC (devkitPro's MSYS2 clang64 folder is empty here) and the
  Vulkan SDK's spirv-cross.exe placed where tools/deko3d_shaders.py looks (tools/deko3d_build_tools_local.sh; no
  SPIRV-Cross source on this PC, nothing downloaded). tools/build_switch_local.bat: this PC's toolchain and a Mesa
  stand-in of headers only (out/nvk_standin; the Switch build links no Vulkan driver). switch_shaders.ps1 takes PY.
- 14:51 renut_play2 (the PSIZE build, same input script): 200 s, controllable play at 180 s, 0 shaders missing, no
  crash; the 180 s frame matches the emulated GPU's play2 frame by eye (the floor's lighter look in renut_play1 was a
  different moment). Commit 48b517d2.
- 14:50 The shader that failed translation is the particle vertex shader vs_a20bfb80aaf6c745 (shaders/particle.igb),
  used in play: it reads PSIZE0-2 as vertex inputs, which had no vk::location rows. Rows at 29-31 (shader_common.h,
  RENUT_VERTEX_INPUT_PSIZE, on in this port; the host enum gains PointSize).
- 14:46 renut_play1 (Renut, play2's input script, 200 s): reaches controllable play (the first level's HUD and the
  hero-switch tutorial) at 180 s, no crash. Renut's frame capture at 180 s: 1,272 draws (a 1024x1024 shadow atlas in
  four 512 cascades, a 560x512 pass, the 1280x736 main target).
- 14:15 Run renut3 (120 s, Renut renderer, visible): Marvel intro, Raven logo with no column, and at 110 s the opening
  cinematic (the helicarrier hangar, characters, lighting and effects) drawn by Renut. No crash.
- 14:10 32-pixel black column at x 640-672 (Renut's frame capture: the game's two predicated tiles overlap, (0,0)-(672,720)
  and (640,0)-(1280,720); EndTiling resolved and cleared the first tile whole, so the second tile's clear erased the
  shared strip after the first resolve wrote it). EndTilingImpl now trims each tile's resolve-and-clear to the start of a
  later tile spanning its rows or columns.
- 14:06 Picture: the untagged private constants in d3d_native_state.cpp were still the base's (viewport scale words,
  GPR allocation, screen-extent query, copy control and destination, depth clear, export address, two raw words), so the
  scissor was empty and the depth range 0-0. Moved by -0x80 / -0x84 like their neighbours.
- 13:57 First Renut boot on the PC: runs, about 3000 draws per 10 s, black screen. RenderDoc's trigger did not connect
  (banjo_renderdoc_game_s: capture FAILED; run_pc_rdc.ps1's game-process detection fixed); Renut's own frame capture
  used instead.
- 13:47-13:55 RENUT=ON build: static asserts pinned to the base's layout updated (queued.cpp, command_buffers.cpp,
  draw.cpp); two imports at this game's addresses (GetCurrentThreadId 826576D0, XMemFree 82468A78); DXC binaries copied
  from the base's thirdparty folder (gitignored, no download). One shader fails translation ("partial explicit stage
  input location"), not fatal; to check.
- 13:45 post_codegen done; tools hook_bypass_check: 345 hooked, 0 bypassed.
- 13:34 (clock times from here on are read from the system clock; the entries from 12:58 to 14:10 below were
  estimated and ran ahead of it by about 40 minutes.) Hook map applied (8de34a86): 303 hooked, 20 unhooked, 3 at this
  game's own addresses. post_codegen in full started.
- 13:33 Device layout applied (ab298196): tools/mua_layout_inventory.py lists 268 device offset literals,
  tools/mua_layout_apply.py writes them. Struct without the second predicated mask, m_Constants at 0x400, allocation
  0x6000 with Renut's own fields past the game's 0x5000; critical sections, PerfFrequency, BehaviorFlags and the Swap's
  present block read from this game's code; the viewport is six words here (Renut's seventh-word write removed: it
  would hit the scissor rect). docs/mua-device-layout.md "Applied"; the RingLimit statement corrected (0x2C; 0x30 is
  the guarantee).
- 14:10 Shaders dumped (tools/mua_shader_dump.py): 619 unique 0x102A10xx containers (14 vertex, 605 pixel) from the
  wad's packages and default.xex; the base's container_10.h (culdcept-nx, same compiler) already converts them.
- 14:00 Guest constants swept (out/stale_consts.txt): the renderer's 9 Direct3D data addresses found through the pairs
  (tools/mua_data_refs.py) and applied; kRenderStateTable is 0x82891FA0, 10 records before the first, not 0x82892018.
  The base's Banjo feature files are unbuilt or hooked at addresses that are no function here.
- 13:45 Reachability sweep (tools/mua_d3d_sweep.py): 96 unhooked D3D functions called from game code; 3 reach the ring
  (a fence-and-KickOff helper, and a BeginZPass / EndZPass-like pair), all explained; Suspend / Resume harmless.
- 13:40 The sweep showed render-state setters 0-9 called with no hook: the base numbers render states from 10, so the
  map's 182 render-state lines were ten records off. Rebuilt (record = state - 10); 208 of 208 agree with TFU's;
  map now 303 of 334.
- 13:30 EndVertices found as a called function (8265A168) and bound to the base's EndIndexedVertices body; it confirms
  the ring pointer at +0x28 and VerticesRingEnd at +0x3314.
- 13:25 tools/renut_hook_remap_mua.py (dry run: 283 hooks placed, 40 unhooked, none twice; not applied).
  BeginIndexedVertices bound at 82659C28 (the base's unbound raw hook) and a DrawTessellatedVertices hook at 8265AA08.
- 13:15 Second offset pass (tools/mua_align_votes.py and hand reads): 10 of the 11 unsure device offsets settled
  (Textures 0x2FF0 from SetTexture's index, TilePredication / RunPredication 0x2A30 / 0x2A34, FenceRingBits 0x34BC,
  TilingExtent 0x3264, CommandBuffer 0x3354); SideBuffer left. The Lock hooks now honour OffsetToLock (a38f8049).
- 13:10 The three unhooked draws read: BeginVertices 82659778 (the base hook's form), DrawTessellatedVertices
  8265AA08 and BeginIndexedVertices 82659C28 (both need new hooks).
- 13:00 Device layout proposed (docs/mua-device-layout.md, tools/mua_device_offsets.py): 47 of 58 constants by
  votes over the TFU pairs, the tiling block and the ring pointers by hand, 11 UNSURE.
- 12:58 Hook map 282 of 334 (commit a650a10b): IndexBuffer_Lock, SetVertexDeclaration, CreateVertexDeclaration,
  SetShaderGPRAllocation, Uninitialize, BeginTiling / EndTiling (raw hooks). Three draws found with no base hook
  (82659778, 82659C28, 8265AA08): they need hooks of their own.
- 12:55 Argument registers of all 274 pairs against TFU's: 270 the same, 4 explained (commit 47922402). The Lock
  functions honour OffsetToLock (a hook change needed); 8246ECE8 is the struct form of SetViewport.
- 12:45 The user moved the stop time to 17:00 and chose hand mapping (Viva Pinata's port is not public).
- 09:54 Session start. Deadline 12:00 today, so about two hours of work in total: the plan puts the early steps first
  (extract, repo, code generation, PC build) and records everything later as next steps.
- 09:56 Disc extracted with the base's `tools/extract_iso.py` into C:\MUA-nx\game: 319 files, title ID 415607DA.
- 09:56 Repo C:\MUA-nx\mua-nx made from `git archive` of the base's HEAD (f78a0420), git initialised, author set to
  the GitHub noreply address.
- 10:00 The base's host build script points at the base author's paths; wrote port-local `tools/pc_env_local.bat` and
  `tools/build_host_local.bat` for this PC and started the code generator's build.
- 10:05 Ryujinx data folder C:\ryu-data\mua made (keys and firmware only).
- 10:07 Code generator built (791 steps, about 6 minutes). `tools/xex_info.py` (Python 3.13: the base's tools need
  3.12+; this PC's default 3.11 has xxhash but not that syntax): **XDK 2.0.3424** for every library.
- 10:08 First code generation: 14 unresolved tail jumps, all functions reached only from a thunk before them; declared
  in app/config/renut_funcs.toml. Second generation clean (no errors, no warnings, 237 files).
- 10:10 Katamari's game layer taken out (commit 4ce385c). `tools/hook_collisions.py`: 22 base hooks on function starts
  of this game, all in files the RENUT=OFF build does not compile.
- 10:12 setjmp 0x8282F430 / longjmp 0x8282F320 found by Katamari's shapes; generated again with them.
- 10:15 Game files measured: Sofdec movies 2.0 GB, one zip of Alchemy packages 1.8 GB, ZSND sound banks 1.76 GB. No
  0x102A11xx shader containers anywhere; the compiled shaders (2.0.3424 compiler) are inside the packages in an
  older container form.
- 10:18 Port-local copies of the Ryujinx and RenderDoc scripts; run_pc*.ps1 default to C:/MUA-nx/game.
- 10:22 xdk_sigmatch with Katamari's 2.0.5632 table: 0 of 323 exact, 31 leads. D3D anchors by the kernel video
  imports (Swap body sub_8248A2B8, GPU init sub_82474260).
- 10:26 post_codegen done; first PC build started. `tools/built_ptr_scan.py`: 16 real callbacks with no function.
  Build stopped in its configure step, the 16 registered (app/overrides.toml), fourth generation and passes started,
  the build to follow in the same job.
- 10:32 The shader container at 2.0.3424 found: magic 0x102A10xx, unaligned, inside the .fb / .igb packages.
- 12:35 Step 3 begun: xdk_sigmatch with the 6534 table, 0 exact; `d3d_align.py` against TFU-nx-ult (XDK 2.0.6534),
  19 of 316 hooks paired. The map needs a nearer reference (vivapinata-nx, XDK 2.0.3529, not on this PC) or building
  by hand from the anchors and the state tables.
- 12:20 The census run (420 s, first level): CG-13 keeps on; near-exact #1/#2/#17/#5/#41 at 0, #42 and the float
  copies' flush keep off; striped handle lookups pass (docs/mua-near-exact.md).
- 12:10 play3, the same 200 s: controllable play again, no crash, guard not fired. So the crash is intermittent and
  the guard is not yet shown to be what stops it.
- 12:06 play2 (200 s): **controllable play** (the first level's HUD and the hero-switch tutorial prompt at 180 s), no
  crash; 0 guard lines.
- 12:02 Rebuilt with sdk/src/audio/xma_context.cpp's xma_frame_guard (a frame that does not fit the copy buffers is
  skipped, not copied; valid frames unchanged).
- 12:00 The user chose to fix the crash first. The base's PC crash report (app/out/pc/logs/crash.txt) named it:
  BitStream::Copy under XmaContext::Decode, a wild source pointer in the SDK's XMA frame copy. lldb cannot start here.
- 11:42 Scripted run play1 (START, then A every 5 s): the first level in-engine by 75 s (letterboxed: likely the
  opening cutscene). The process ended by itself about 90 s in with no FATAL line, after ffmpeg XMA "broken frame"
  errors and two long pauses with no guest clock read. Cause not yet found.
- 11:39 Third boot with `--gpu_plugin=xenos`: **the title screen** ("Press START to Begin") over the intro movie,
  XMA audio decoding, no crash in 90 s (out/pc_runs/boot3). 9,198 "invalid fetch constant" warnings from the emulated
  GPU; the picture looks right (no capture taken, so no claim).
- 11:36 Second boot (120 s): no crash. The game opens alchemy.ini, build.ini and assetsfb.wad, but no GPU is loaded
  (the base's RENUT=OFF default leaves gpu_plugin unset), so nothing draws.
- 11:13 post_codegen, then the PC rebuild (138 steps, 22 minutes).
- 11:12 pointer_fixpoint: 42 candidates, 38 accepted (app/overrides.toml), fixpoint on pass 2; codegen run again.
- 11:10 `tools/pointer_fixpoint.py` started: the functions reached only through code pointers stored in data.
- 11:08 First PC boot (120 s run, emulated GPU): the game's code starts and stops at once with "Call to invalid or
  unregistered function at guest address 0x82528FA0", a virtual-call thunk (`lwz r11,0(r3); ... lwz r11,512(r11);
  bctr`) reached only through a vtable, right after the thunk sub_82528F90. The fix is a sweep, not one entry.
- 11:07 renut.exe linked after `app/src/mua_renut_off_stubs.cpp` (the base's RENUT=OFF build called 12 Renut-only
  functions).
- 11:05 PC build compiled every unit, then failed to link (the 12 symbols).
- 10:53 `tools/switch_check.py`: no truncated, wrong or missed jump table (4 unbounded halfword tables and 2 odd
  shapes to read by hand, all generated at least as large as needed).
- 10:52 Step 2's exit census: all 7 reads value-independent (6 `twi 31` traps; the r6 read in sub_8269D7D0 is behind
  a stack reload on every path from a call, traced by hand).
- 10:50 glslangValidator built from the SDK's glslang (`tools/build_glslang_local.bat`, 57 steps); the PC build
  resumed at step 100 of 269 (the base's build_glslang.bat names the other PC's toolchain).
- 10:45 First PC build stopped at the native renderer's EDRAM shaders: no glslangValidator in out\glslang.
- 10:35 The user asked about the failed steps: each was an expected first-run stop or one stopped on purpose (the
  first codegen's 14 targets, cmd resolving to an MSYS2 file, Python's zip reader refusing the archive, a post_codegen
  superseded by the setjmp regeneration, a build stopped to register 16 callbacks).
