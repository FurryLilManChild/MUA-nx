# mua-nx Gold track

Mark's decision (2026-12-08): the port moves to the Gold Edition, which carries the 8 DLC characters (Cyclops, Doctor
Doom, Hulk, Hawkeye, Magneto, Nightcrawler, Sabretooth, Venom). This branch (`gold`, worktree `C:\MUA-nx\mua-nx-gold`)
does the move; `main` (the base disc's port) stays as it is until Gold reaches it. Method: banjo-nx's move to title
update 3 (renut-nx `docs/title-update-3.md`) and its tools (`func_signatures.py`, `map_functions.py`,
`remap_addresses.py`, `remap_lists.py`).

## Why Gold (2026-12-08 review)

- The Gold disc is the base disc's files plus the DLC: the 8 characters' sounds, `muadlc_content.zip` (the DLC pack's
  file to 64 bytes), `muadlc_titleupdate.zip` (not in the DLC pack), one more movie (`i10s.sfd`), `z/assetsfb.zip` in
  place of `z/assetsfb.wad` (4 bytes larger).
- Gold's `default.xex` is another build: version 0.0.0.3 (base 0.0.0.1), media 5A20A6D4, entry 0x824806D8 (base
  0x82468178), image 13,631,488 bytes (base 13,303,808), **XDK 2.0.4929** for every library (base 2.0.3424).
- The base executable has no DLC code: no `muadlc` string in its image. On the 360 the DLC needed a title update that
  replaced the executable; the DLC pack alone cannot be used by the base port.

## Files

| What | Where |
|---|---|
| Gold disc's files | `C:\MUA-nx\game_gold` (5.6 GB, extracted with `tools/extract_iso.py`) |
| First Gold codegen config | `app/gold/g1_config.toml`, `app/gold/g1_manifest.toml` (run in `out/g1` with `assets/default.xex`) |
| Base generated with the same options | `out/g0` (base boundaries, setjmp/longjmp, no `non_argument_as_local`) |
| Maps | `out/gmap` (func_map.json, data_map.json, base_sigs.json, tu_sigs.json) |

## Progress

- 2026-12-08 07:45 First Gold codegen: 12 "target not in any function". Eleven are the base's bit-set leaf (each after
  an `addi r3,r3,12; b <sibling>` thunk), one (0x8263BB78) starts after a `bctr`; added to g1's `[functions]` with the
  evidence. Second run: 231 files, 119 MB, 25.6 s. One warning the base never had: "Unresolved conditional branch to
  0x82543CAC from 0x82543D00": the function at 0x82543CB4 branches back into the tail of the one before it
  (`li r3,1; blr` at 0x82543CAC). To resolve before the first Gold build (a shared tail: boundary or overrides).
- 2026-12-08 08:00 Pairing (`map_functions.py` on g0 and g1): 33,246 base functions, 33,305 Gold; 12,070 anchors;
  32,294 paired (same 13,728, shape 12,233, changed 4,456, skeleton 871, doubtful 1,006), 952 unpaired; 9,248 data
  addresses. Key pairs: the matrix native's sub_8259EAC8 -> sub_825B9288 'same' (165 of 165 instructions: the native
  moves as it is); setjmp 0x8282F430 -> 0x8285E7F0 and longjmp 0x8282F310 -> 0x8285E6D0, checked by their instructions.
- `remap_lists.py --dry-run`: localized_bulk 1,573 -> 1,561 (12 without a pair), hand.txt 1 -> 1.
- Overrides: of the 152 addresses in `overrides.toml` and `renut_funcs.toml` (entries and their evidence) 74 map; the
  rest are evidence addresses in comments of unpaired small functions. Plan: run the base's discovery tools again on the
  Gold code (`pointer_fixpoint.py`, `built_ptr_scan.py`, `runtime_gap_resolver.py`, `switch_check.py`) and use the
  mapped entries as a cross-check.

- 2026-12-08 08:07 (commit time) Cross-check with saulob's Gold PC recompilation (github.com/saulob/marvel-ultimate-alliance-bundle-
  recompiled, read only; no license, so only facts are used, no code): its setjmp/longjmp are ours; its 12 thunk-leaf
  boundaries are ours; it has the 0x82543C70 / 0x82543C80 split, which explained our shared-tail warning (the function
  at 0x82543C80 was cut at its early `blr`; checked in our own listing). Both now in `app/config/renut_funcs.toml`.
- 2026-12-08 08:07 (commit time) The worktree's `app/` is now the Gold app: `app/assets` a junction to `C:\MUA-nx\game_gold`,
  `renut_config.toml` with Gold's setjmp 0x8285E7F0 / longjmp 0x8285E6D0 and the base's options except
  `non_argument_as_local` (off until its audit), `overrides.toml` started empty.
- `tools/pointer_fixpoint.py`: pass 1 17,015 gaps, 64 candidates, 61 accepted (3 no code); pass 2 fixpoint. The 61 are
  exactly saulob's 61 Gold `discovered-functions` (none more, none fewer). `tools/built_ptr_scan.py`: 0 candidates
  (33,556 functions). `tools/switch_check.py`: 0 missed; one odd shape the base did not have: the bctr at 0x82839378
  (a jump through a table of function addresses, the base's identical 0x82809F88) was generated as a one-case switch
  whose only case traps; `indirect_calls = [0x82839378]` makes it an indirect call as in the base. Null-jump traps in
  the generated code: 0 (base 0).

- 2026-12-08 08:24 (commit time) Audits on Gold's code (the base's procedure; details in `app/renut_config.toml`):
  - `read_before_write.py --noreturn=8285E6D0`: 26 reports. 15 pair with base reports the base judged; the 11 new ones
    each start `mflr r12; bl __savegprlr_N` (0x82855D30 = r14, 4 bytes a register) and read only registers that
    prologue saves: infeasible paths. No share_registers marks.
  - `non_argument_audit.py`: ENTRY 2,334 (222 named helpers; 2,112 unwind funclets `r31 = r12 - N`, 3 with `r12 + 2720`;
    the stack probe sub_82859064, the base's 0x82829C64), RET 1 (sub_8286A028 <= sub_8286A0F0, the base's pair). Keep
    list 2,118 (a first list of the `- N` funclets only missed the probe: `--with-option` found 5 r12 hand-overs to it;
    with the full list 0). `--with-option` RET: the same 4 setjmp-environment lines the base has (sub_82745478,
    sub_82745738, sub_827EC7E8, sub_827ECDB8 = base 827267D0, 82726A98, 827C2180, 827C2750). `non_argument_as_local` on.
  - `cc_entry_census.py`: none (17,750 pointer-reached functions). `cc_exit_census.py`: 7 sites as the base: 6 r0 reads,
    all `twi 31,r0,22` (traps whatever r0 holds; sub_826A0EE8 = base 82686098, and sub_826C2268); 1 r6 in sub_826B9230
    (= base 8269D7D0, 0x1BA60 later): the loop head reloads r6 (`lwz r6,84(r1)` at 0x826B9328) and only the first entry
    (`b` at 0x826B9320) skips it, as in the base. Value-independent.

- 2026-12-08 08:25 (commit time) Lists moved (`remap_lists.py`, maps in `out/gmap2` against the final Gold tree: 32,384 of 33,246
  paired, same 13,775, shape 12,282): localized_bulk 1,573 -> 1,561 (12 base functions without a pair dropped:
  `out/gmap2/remap_lists_dropped.tsv`), localized.txt and hand.txt 1 -> 1, the native's namespace `n_8259EAC8` ->
  `n_825B9288` (the function is 'same': 165 of 165 instructions, so its `exact=` registers hold). The guard's exclusion
  line names the Gold twin (`# out: 82859500`, the base's 8282A150, paired 'same'), which is not in the list. A copy is
  the Gold function's own code whatever the pairing, so a doubtful pair only changes which function is copied; the PC
  guard checks every copy reached.

- 2026-12-08 08:26 (commit time) Renut's Direct3D hooks, first measurement (`BANJO_RENUT_HOOK*` lines in `app/src`, paired with
  `out/gmap2`): 317 hooks: same 115, shape 97, changed 66, skeleton 8, doubtful 12, unpaired 19 (8 of them the
  widescreen file's game hooks, 11 Direct3D). Most 'changed' are state setters 2 instructions shorter in Gold: e.g.
  0x8246CA58 -> 0x82484E88 writes the same field (10428) with the same mask, only the dirty bit is set as a constant
  (`oris r11,r11,0x4`) instead of a computed mask; no change needed there. But the device moved in places: base
  0x8246F150 (`addi r3,r31,13584`, 0x3510) -> Gold 0x82487458 (`addi r30,r31,14852`, 0x3A04), +0x4F4. So `d3d.h`'s device
  offsets need moving by region (banjo-nx's method: `device_offset_votes.py` / `d3d_field_votes.py` over the paired
  functions' displacements), the static_asserts and the allocation size checked by hand, then the whole-library sweep.

- 2026-12-08 08:50 Device offsets moved to Gold (`docs/gold-device-layout.md`, `tools/gold_device_remap.py`: 168 tagged
  lines in 10 files, plus 6 by hand). Votes over the 1,337 Direct3D pairs, then every field the votes left open read in
  the paired functions. Gold's device is 0x5680 bytes (base 0x5000) and its head is Renut's reference layout again: the
  second predicated mask at 0x28, the ring at 0x30, 100 render states (call tables at 0x40 / 0x1D0 / 0x220 / 0x3B0),
  the fetch tags in m_Pending word 3, a seven-word float viewport. The private fields move in zones (+4, +144/+148,
  +136, +140, +144, +224, +1268, +1416 to +1424, +1720), Renut's tail to 0x5680. A third "+56" vote family is another
  object (SetStreamSource's own code disagrees with it). Not built yet; the hook addresses are the next step.
  Hook findings so far: Gold's SetViewport is sub_824876F8 (the base's 8246ECE8 was unpaired), Swap sub_82498340 (the
  map's 824A4E88 is wrong), the four tiling functions 824A15E8 / 824A1B70 / 824A2028 / 824A2370 (the base's 8248AA00 /
  8248AEF8 / 8248B3A0 / 8248B690, unpaired), Resolve 824A2CB8.

- 2026-12-08 09:00 Hook addresses moved to Gold (`tools/renut_hook_remap_gold.py` from `tools/renut_hook_map_gold.txt`,
  report in `out/remap_report_gold.txt`): 306 hooks moved, 12 state hooks added that XDK 2.0.3424 had no function for
  (the getters of render states 70-75; states 97-99 HiZWriteEnable, LastPixel, LineWidth, from Gold's state tables
  828C2D68 / 828C3218), 0 left without a Gold address, no address hooked twice. Each pair is the function map's where
  `tools/gold_hook_check.py` (device fields read through the zones) and `tools/gold_call_check.py` (callers and callees
  through the map) agree; the rest by hand (each line's `// gold:` note says how). Outside the hook files the only live
  game addresses were `mua_stream_trace.cpp`'s four queue hooks (823A89E8 / 823A8C08 / 823A8728 / 823A8C98 ->
  823BE0E8 / 823BE308 / 823BDE28 / 823BE398, the ring at +2092 in both); the rest of the 208 address literals are in
  files not built for this game (banjo_pool_lock, banjo_d3d_hooks, the nfsmw natives, cvar_menu, the audio natives,
  widescreen's `KATAMARI_BANJO_ADDRESS_HOOKS` block) or in descriptions.
  Whole-library sweep (`tools/gold_d3d_sweep.py`, the same method on both trees, `out/gmap2/d3d_sweep.txt`): base 102
  unhooked Direct3D functions called from outside, 3 reaching ring writes; Gold 96, 3. The same three in both: the
  two predicated-tiling helpers (base 8248B3A0 / 8248B690, Gold 824A2028 / 824A2370, called from the hooked tiling
  pair's callers) and base 82472F80 -> Gold 8248B660 (it calls KickOff). Gold's entries the base lacks, each read: 82487970 an
  integer-viewport wrapper that converts to float and calls the hooked SetViewport 824876F8; 82498338 `li r4,0; b`
  into the hooked SynchronizeToPresentationInterval 82497E98 (Gold's Present path calls it before Swap 82498340);
  824903B8 and 82490418 read-only getters of a 9,872-byte record array (the base's 824775F0-824776B0 family has five
  such); 82489BC0, 824A2628, 82484434 the base's own unhooked 82471420 / 82488B70 / 8246C004 (the last an entry in
  Gold only because its caller sits just below Gold's range). None writes the ring. Not built yet;
  `tools/hook_bypass_check.py` after post_codegen in full.
- 2026-12-08 09:25 post_codegen in full on Gold's tree (out/post_codegen.log, no errors); `hook_bypass_check.py`: 361
  hooked addresses, 0 bypassed. First PC build stopped in configure: the shader dump folder was missing, so the build
  wanted to run its own dump, which needs xxhash (Python 3.13 has none here; the base's dump was made with 3.11).
- 2026-12-08 09:35 Shaders: `tools/mua_shader_dump.py` (Python 3.11) on Gold's `z/assetsfb.zip` and Gold's image:
  the packages hold exactly the base's 617 shaders (13 vertex, 604 pixel; none new, none missing: the DLC adds no
  shader). The base's two library shaders in default.xex (version 0x10 containers, XDK 2.0.3424) are version 0x11 in
  Gold's (0x7A6D8 vs_8ba01b349a7bfe90, 0x7A818 ps_ebe239f3d1ef95a9; same header layout); the tool now takes 0x11 too.
  619 in `out/renut_shader_dump` (game data, not committed), the PC build pointed at it (`RENUT_SHADER_DUMP_DIR`).
  The Switch package needs the same two new shaders translated (step 6).
- 2026-12-08 10:09 First Gold PC build (Renut on, -j 2, about 40 min of compiling; `app/out/pc/renut.exe`). Three
  stops on the way: no glslangValidator in this worktree (the main tree's `out/glslang` copy taken); a static_assert:
  the zone-moved snapshot size 0x3124 left a 36-byte last delta chunk, so `kDeviceSnapshotSize` is 0x3128 (40 bytes;
  the word it adds is PredicationSet, now skipped by the tile runs' compare as the base's snapshot never held it);
  the link: two `REX_IMPORT`s named base functions (GetCurrentThreadId 826576D0 -> 82671FB0, same; the game's
  XMemFree 82468A78 -> 82671F90, unpaired, found where Gold's D3DResource_Destroy 824942F8 calls it, at the same
  instructions 54, 57 and 119 as the base's).
- 2026-12-08 10:15 First Gold PC run (out/pc_runs/goldguard1): black, every draw dropped ("no host shader"): the game
  handed 573 shaders none of which was in the dump. Gold's `muadlc_titleupdate.zip` holds its own `shaders/` folder,
  13 vertex and 560 pixel shaders, all version 0x11 and recompiled (container_10.h's conversion of the base's gives
  none of them; their microcode differs), which the game reads in place of assetsfb's. `mua_shader_dump.py` takes
  `--wad` more than once; Gold's set is 1,192 (the base's 617 and the title update's 573; muadlc_content.zip has no
  shader). The Switch package needs the 573 translated as well.
- 2026-12-08 10:24 goldguard2 (fresh profile, 300 s): the intro and the opening level drawn, 0 draws dropped, 0 shaders
  missing; 0 differences in every self-check, 660 copies reached, sub_825B9288 562,309 calls compared, 0 differences.
- 2026-12-08 11:15 Mark's console save of the base port (`renut/B13EBABEBABEBABE/415607DA/00000001/muasave1`), copied
  to a profile of its own (out/pc_user_switchsave; Gold's title ID is the base's, 415607DA): the main menu offers
  Load Game, the save lists as "Stark (Normal)" and loads into the Stark Tower hub with Mark's team
  (out/pc_runs/goldguard6_load). The save files were not written. 1,160 copies reached, 0 differences.
- Gold's executable looks for a file missing from the disc on `update:` and then `muadlc:` (the 360's title update
  and DLC packages; "device not found" here). The base never did. The files asked for so far (`heli1_v.zsm`,
  `x_voice.zsm`) are on neither disc; only their `.zss` streams exist, which load from the disc. To check with the DLC
  characters.
- 2026-12-08 11:25 Switch shader package from Gold's 1,192 shaders: 1,192 compiled, 0 failed (deko3d_glsl.bin
  2.9 MB).
- 2026-12-08 12:06 Gold Switch NRO with LTO (app/out/switch-lto: LTO, copies in place, guard forms off, the main
  tree's switch-lto settings; no PGO: the base's profile is of other code). renut.nro 71,289,029 bytes, SHA-256
  599dbb67095b3ed39aba244c34183e54fd0d99c328daa7fc61e3230fcda8a513; ELF out/nx/elf/renut_gold_lto1.stripped.elf.
- 2026-12-08 12:20 Shader variant mapping. The DKSH cache is keyed by the GLSL text, so none of the base's compiled
  variants serve Gold's replaced shaders; the pipeline lists can be moved instead. `tools/gold_shader_pairs.py` pairs
  the base's 619 shaders with Gold's (the title update's 25 files by kind and position, all with equal counts, plus
  the executable's two library shaders, default.xex 0x7B610/0x7B778 in the base, 0x7A6D8/0x7A818 in Gold): 619
  pairs, 575 Gold shaders (several base shaders became one); 616 pairs declare the same constant names, the other 3
  differ only in a binary run the name search picked up. `tools/remap_pipeline_list.py` moved the base's recorded
  lists (10,076 records, 2,869 different after the move) and, with `--text`, its three predicted-pipeline files
  (48,050 lines, 43,762 different). With Gold's PC list, `deko3d_variant_cache.py --generic --code-copy 4:6
  --res-copies --res-odd-heights` (the base's cache 8 options): 93,631 pipelines, 46,810 variants to compile, 0
  stages without GLSL (the base: 46,206).

- 2026-12-08 12:43 Gold DKSH cache: 46,810 variants, 229 MB, 0 failed (6 jobs, 20 min), index checked; prepare list
  5,519 variants (the recorded lists' own, all in the cache). Staged in out/sd/switch/mua-nx with the NRO and the
  logging toml. Handoff 11 (C:\MUA-nx\outase-handoffs.md): the method for the base.
- 2026-12-08 13:08 The NRO's title is "Marvel: Ultimate Alliance Gold" (RENUT_GAME_NAME; Mark: told apart from the
  base in Sphaira). Rebuilt with LTO: SHA-256 89ae7e401e78ff01193aa01fcd507c4219326361884d78c48bd223417d46ae4c, ELF
  out/nx/elf/renut_gold_lto2.stripped.elf. The SD folder's name does not matter on a console (hbloader passes the
  NRO's path); only an emulator start without argv falls back to /switch/mua-nx/mua-nx.nro.

## Still to do

1. ~~Gold boundaries and the shared tail~~ (done 2026-12-08).
2. This game's audits again on Gold's code: `read_before_write.py`, `non_argument_audit.py` (its keep list),
   `cc_entry_census.py` / `cc_exit_census.py`.
3. ~~Renut's Direct3D hooks for XDK 2.0.4929~~: device offsets, hook addresses and the whole-library sweep done
   (2026-12-08); `hook_bypass_check.py` after post_codegen.
4. The lists moved (`remap_lists.py`), the copies' headers (`post_codegen.py`), PC build, PC guard run.
5. Game files: `muadlc_*.zip`, `assetsfb.zip`; DLC characters checked in the PC build.
6. Shaders (expected the same: check), Switch build, a new PGO training.

## saulob's bundle recompilation, second look (2026-12-08)

Read only, no license: facts only, no code. Its state: v0.2.0, last push 2026-10-29; PC only (Windows D3D12, Linux
Vulkan) on ReXGlue's emulated Xenos GPU; MUA, Gold and MUA2.

- Codegen: its manifests set no speed options (project keys, setjmp/longjmp only); ThinLTO and PGO only for the GPU
  plugin. Our codegen options, post-codegen steps, copies and console PGO go further.
- Its natives, against ours: CRT memcpy/memset/memmove (Gold 828564E0, 82857020, 82859500): ours already
  (`banjo_hand_memcpy`, `banjo_cpu_native_memcpy`). Lock-free Alchemy refcounts (Gold 82540AE0, 82563BB8, 8256B0D0,
  8256B170): its gain is leaving ReXGlue's global lock, which `guest_cas.py` already does for every stwcx. GPU fence
  and ring waits (Gold 824844C0, 82484670) and its renderer patches: for the emulated GPU, not Renut.
- Frame rate, the useful facts: the game paces itself. OPTIONS_INIT (Gold sub_821212A8) sets a float frame interval
  at options+24, 1/max_fps, max_fps 31 by default. World::Update (Gold sub_821BAE40) steps by a variable delta from the
  wall clock (float at world+1000). The present callback (Gold sub_82497D00) carries the swap interval in bits 8-11
  of r3 (its high-rate mode clears them). Its default is 60 on the PC; no high-rate bugs written down.
- So the game's logic is not locked to 30: a 60 cap is the game's own setting plus the swap interval. On the console
  the limit is the game thread (28-38 ms a frame at stock), so it is a test for overclocked play first, measured.
- Other: an exit hang guard for the XAudio mix worker (Gold 0x824A6C84) and the indirect tail-call table at
  0x820C8878 (ours: `indirect_calls = [0x82839378]`).
- Decision (Mark, 2026-12-08): no 60 fps work, test option or interpolation. The goal is a steady 30 fps at stock clocks.
