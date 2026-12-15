# mua-nx notes: Marvel: Ultimate Alliance (Xbox 360) on the ultimate base

Port of the Xbox 360 disc game to the PC (intermediate) and the Nintendo Switch (the goal) with ReXGlue and Renut's
renderer, started from renut_nx_ultimate_base f78a0420 ("Port 545"), files only, no history.

## The game

| Item | Value | Source |
| --- | --- | --- |
| Disc | Marvel - Ultimate Alliance (USA, Europe) (En,It).iso, 7,834,892,288 bytes | C:\MUA-nx\assets |
| Title ID | 415607DA | `tools/extract_iso.py` header of default.xex |
| Media ID | 26848425 | same |
| Version | 0.0.0.1, disc 1 of 1 | same |
| default.xex | 3,850,240 bytes, AES-128 encrypted, LZX compressed | same |
| Image | base 0x82000000, 13,303,808 bytes, entry 0x82468178 | same |
| Default stack | 262,144 bytes | same |
| Title update, DLC | none | the user |
| Game files | 319 files: `movies/`, `sounds/`, `z/`, `alchemy.ini`, `build.ini`, `$SystemUpdate/` | extracted to C:\MUA-nx\game |

| Original PE name | Marvel_Xenon_fnl.pe, filetime 2006-08-31 | `tools/xex_info.py`, the code generator |
| XDK | **2.0.3424** for every static library (XAPILIB, D3D9, D3DX9, XGRAPHC, XAUD, X3DAUD, XNET, XONLINE, XHV, LIBCPMT, XMP, XBOXKRNL); imports xam / xboxkrnl 2.0.3424 (min 2.0.2858) | `tools/xex_info.py` (needs Python 3.12+) |
| Functions | 32,956 registered by the first code generation | `tools/hook_collisions.py` |

Engine: the Alchemy engine (`alchemy.ini` at the disc root).

**The XDK is the oldest of any port so far**: 2.0.3424, before Viva Pinata's 2.0.3529 (docs/xdk-notes.md), the oldest
the base has met. Renut's D3D hooks and the device layout in d3d.h are Katamari's (2.0.5632); none carries over
untested, and no signature table (tools/xdk_*_sigs.json) exists for this XDK. Expect the device's private fields,
`m_Constants` (Viva Pinata's 2.0.3529 has it at 0x400, not Katamari's 0x480) and the hook signatures to differ.
Game data stays in C:\MUA-nx\game (outside the repo); `app/assets` is a junction to it (gitignored).

## Decisions

- **This PC's toolchain** (`tools/pc_env_local.bat`, `tools/build_host_local.bat`): the base's `tools/pc_env.bat`
  names VS 18 Build Tools, MSYS2 clang and C:\Python314, none of which this PC has. The local files use VS 2022 Build
  Tools, LLVM in C:\Program Files\LLVM, CMake in C:\Program Files\CMake, Ninja from WinGet and Python 3.11: the
  paths C:\TFU-nx-ult's working caches on this PC used (2026-12-03). The base's files are left as they are.
- **Codegen config, first generation**: only the keys that need no per-game audit (app/renut_config.toml's header).
  The register-diet keys (non_volatile_as_local, elide_lr_stores, non_argument_as_local) and setjmp / longjmp wait for
  this game's own audits on code generated without them.
- **Ryujinx**: data folder C:\ryu-data\mua made from the EmuDeck portable Ryujinx's `system\` (keys) and
  `bis\system` (firmware), no sdcard contents.

## The Switch build on this PC: what is missing

- devkitA64 and libnx are installed (C:\devkitPro).
- `tools/build_switch.bat` names VS 18 Build Tools and C:\Python314 (as pc_env.bat), and the Mesa stand-in SDK at
  C:/devkitPro/mesa-switch-main-nfsmw-source/.../portlibs/switch, which **does not exist on this PC** (the NRO links no
  NVK, but the configure needs that folder: headers, an empty `libvulkan.a`, a Switch `libzstd.a`). No port on this PC
  has built a Switch NRO yet (C:\TFU-nx-ult has no app\out\switch). A port-local build_switch with the stand-in folder
  made from the installed portlibs is the first task of the Switch step.
- An NRO before Renut's hooks are at this game's addresses would fall back to the emulated GPU, which the Switch build
  does not carry ("app initialization failed"): the Switch build waits for step 3's hook map.

## Code generation

- The generator is this tree's own (`sdk/out/win-amd64/rexglue.exe`, built here with `tools/build_host_local.bat`,
  791 steps). `tools/codegen.ps1` writes `out/renut_image.bin` (game data, gitignored).
- First run: 14 "UnresolvedCall ... target not in any function", each a function reached only by a tail jump from a
  thunk right before it: declared in `app/config/renut_funcs.toml` with the listing evidence. Second run: no errors,
  no warnings, 237 files (121 MB of C++) in 40 s.
- `tools/post_codegen.py` in full with Python 3.13 (log: `out/post_codegen.log`).
- setjmp 0x8282F430 / longjmp 0x8282F320 by Katamari's shapes (app/renut_config.toml); third generation.
- `tools/built_ptr_scan.py` (port 191) on that tree: **16 callbacks** built in code that no function started at, all
  real (each builder passes the address as a function pointer or returns it: app/overrides.toml has each with its
  evidence): a vtable store, a this-adjust thunk, a callback registered by id, ten vtable-call thunks, two vector
  entries chosen by a flag, one returned by a getter. Without them the game would have stopped with "unregistered
  function" the first time each ran. Fourth generation with them.
- The 2.0.3424 C runtime's r1 analysis (post_codegen's r1_preserve): 32,234 of 33,193 functions keep r1.

## The game's files (step 8's measurement, and where the shaders are)

5,590.5 MiB in 319 files, by first 4 bytes (out/ listing by a one-off scan, 2026-12-04):

| Kind | Files | Size | What |
| --- | --- | --- | --- |
| `000001BA` (.sfd) | 50 | 1,995.7 MiB | CRI Sofdec movies (MPEG program stream): rr6-nx's container (media-compression.md section 5) |
| `PK\3\4` (z/assetsfb.wad) | 1 | 1,832.9 MiB | a zip: 1,186 entries (1,129 deflate, 57 stored), 4,449.6 MiB unpacked: 550 `.fb` (Alchemy packages, 4,171.8 MiB), 324 `.igb` (276.0 MiB), 67 `.py`, 64 `.engb`, 64 `.itab`, 63 `.xmlb` |
| `ZSND` (.zss, .zsm) | 263 | 1,755.3 MiB | the game's sound banks (132 .zss 1,638.0 MiB, 131 .zsm 117.3 MiB): format not yet read |
| XEX2, PIRS, RIFF, ini | 5 | 6.7 MiB | default.xex, the system update package, one .wav, alchemy.ini, build.ini |

Python's zipfile refuses assetsfb.wad ("not a zip file"), but its local headers walk cleanly to the central directory
(0x728C195F of 0x728D9A2E): the reader the SDK uses must take it as the game does; not yet checked.

**Shaders.** No Xenos shader container with the 0x102A11xx magic the base's tools look for: none in default.xex, and
the 167 four-byte matches in 72 packages are texture blocks and index lists (their following words are DXT endpoints
and 0xAAAA index patterns). The compiled shaders are in the packages: about 1,812 `ps_3_0` and 12 `vs_3_0` constant
tables in `.fb` entries and 620 / 15 in `.igb` entries, each signed "Microsoft (R) Xbox 360 Shader Compiler
2.0.3424.0" (first in packages/generated/common_ents_assets.fb). The container at 2.0.3424 (packages/generated/common_ents_assets.fb, offset 0x6870D, not 4-byte
aligned): magic **0x102A1001**, then size words (0x150, 0x130, ...), then a D3D constant table with no "CTAB" tag (the
version word FFFE0300 for vs_3_0, the constant names g_matTexture, g_matWVP), then the compiler string. So this
XDK's magic is 0x102A10xx where later ones use 0x102A11xx. A raw scan for 0x102A10xx (out/wad_scan_102a10.txt): 4,913
matches in 143 entries (122 .fb, 21 .igb) and 2 in default.xex, of which 0x102A1000 alone is 2,480: many are chance
matches, so the real count needs the header checked (sizes in range, the constant table's version word). So this
XDK's shader container header is not the later one: `tools/renut_shader_dump.py` and Renut's container reader need this form before step 3's shader census
(the count of distinct shaders, and every one dumped into the build).

## Renut's D3D hooks at XDK 2.0.3424: first measurement

`python -I tools/xdk_sigmatch.py find app/generated out/renut_image.bin tools/xdk_2.0.5632_renut_sigs.json --xdk 2.0.3424`
(out/sigmatch_5632.txt): **0 of Katamari's 323 hook signatures found exactly, 31 leads, 292 not found.** The Direct3D
library at 2.0.3424 differs throughout from 2.0.5632, so the hook map is a new alignment (tools/d3d_align.py,
d3d_field_votes.py, device_offset_votes.py, then every hooked function's argument registers with
tools/arg_regs_compare.py: an older XDK's signatures differ as later ones' do), and d3d.h's Device layout (m_Constants,
the fetch constants, the private state, the snapshot size) is derived for this XDK before any delta path is trusted.
Viva Pinata's port (XDK 2.0.3529, the nearest) is the closest reference the base names.

Anchors for the alignment, by the kernel video imports each generated function calls (2026-12-04):

| Function | Calls | Likely |
| --- | --- | --- |
| sub_8248A2B8 | VdGetSystemCommandBuffer, VdSwap, VdPersistDisplay | the Swap / Present body |
| sub_82474260 | VdInitializeEngines (x2), VdShutdownEngines, VdSetGraphicsInterruptCallback | the GPU initialisation under CreateDevice |
| sub_824731D0 | VdInitializeRingBuffer, VdEnableRingBufferRPtrWriteBack | the ring buffer setup |
| sub_82474180 | VdSetDisplayMode | the display mode |
| sub_82473C38, sub_824745C8 | VdShutdownEngines (824745C8 also the interrupt callback) | GPU shutdown / reset |

Reference for `tools/d3d_align.py` on this PC: Katamari's image and generated tree are not here, but C:\TFU-nx-ult
has both (out/renut_image.bin, app/generated) with its hooks mapped; its XDK is newer, so expect more gaps than
S4ep2's same-family alignment. Read-only use only (another port's folder).

**First alignment (2026-12-04, after the deadline, at the user's go):**
- `xdk_sigmatch.py` with the 6534 table (Poker Smash's 326 hooks): 0 exact, 24 leads, as with Katamari's 5632
  table (0 exact, 31 leads). Neither later XDK's signatures carry to 2.0.3424.
- `tools/d3d_align.py` against C:\TFU-nx-ult (XDK 2.0.6534; its image and generated tree read only), the names
  from TFU's own hook sources (out/tfu_hooks.toml: 332 addresses, 319 named, 316 of them in its Direct3D block
  0x822D4B98-0x822F6918), ranges 822D0000:82300000 against 82460000:82490000 (915 functions against 1,158):
  **19 of the 316 paired** (12 at a shape ratio of 0.9 or more, 3 at 0.7-0.9, 4 under 0.7), out/d3d_align_tfu.txt and
  out/align_pairs_tfu.txt. Among them D3DDevice_Resolve -> sub_824892A0 (0.76) and CreateVertexShader ->
  sub_82477E58 (0.68), both to be checked by hand.
- So the order-and-shape alignment does not carry the map across 6534 -> 3424 either. What is left: (1) a nearer
  reference, Viva Pinata's port (vivapinata-nx, XDK 2.0.3529, the only one older than Katamari), whose image and
  generated tree are not on this PC; (2) building the map by hand from the anchors: the kernel video imports (Swap,
  GPU init, ring setup, display mode, above), their callers and callees (tools/ppc_callers.py), the render and
  sampler state tables (tools/renut_state_tables.py, which pairs them by their defaults: most of the 316 hooks are
  the state setters and getters), then `d3d_field_votes.py` and `device_offset_votes.py` for d3d.h's layout and
  `arg_regs_compare.py` on every pair. The range 82460000:82490000 is also a first guess: its 1,158 functions
  against TFU's 915 say it holds more than Direct3D.

So this game's Direct3D library sits around 0x82473000-0x8248B000 (Katamari's hooks there: 0x824D..., 0x824E...,
neither the same functions nor the same layout).

## Renut's D3D hooks: the hand map (2026-12-04, 12:45-13:00)

No hook signature table or reference port exists at or near XDK 2.0.3424 (Viva Pinata's port, 2.0.3529, is not
public), so the map was built by hand from this game's own code: tools/renut_hook_map_mua.txt, one line per base
hook with this game's address (or -) and the evidence.

- **303 of the base's 334 hooks placed**, no two on one function. The state setters and getters come from this game's
  render and sampler state tables (0x82892018 and 0x82892430, paired with TFU-nx-ult's by their default values). The
  base numbers render states from 10 (its state N is table record N-10, as TFU's hooks show); the first map paired
  state N with record N, ten off for all 182 render-state hooks, which the reachability sweep caught (corrected
  13:40; all 208 state hooks TFU also has agree with TFU's). Left out: states 97-100 (TFU records 87-90, added after
  2.0.3424) and getters 70-75 (one shared function here). The other 31 unmapped: 11 Katamari game hooks, 6 Direct3D
  functions that are inline or absent here. The rest by call chains (the kernel video imports,
  KickOff 82472E98), link order against TFU-nx-ult's Direct3D block (XDK 2.0.6534, read only) and instruction shapes.
- **Argument registers**, every pair against TFU's (`tools/arg_regs_compare.py`): 270 the same, 4 different, all
  explained. ClearF reads the full public form (device, flags, rects, colour, f1 Z, r8 stencil), the hook's own;
  Sync reads one argument (the hook ignores the second). **VertexBuffer_Lock and IndexBuffer_Lock (8247BCA8,
  8247BDC8) honour OffsetToLock** (base + offset when SizeToLock is not 0): Renut's hooks returned the base;
  resource.cpp now does the same (mua-nx change, 2026-12-04). 8246ECE8 is **D3DDevice_SetViewport** (a D3DVIEWPORT9 pointer in r4);
  the float form D3D::SetViewport is inline here, so that hook stays off.
- Placed by hand: XenonGpu_Initialize 82483D58, CreateDevice 8246C660 (device 0x5000 bytes), Swap 8248A2B8,
  SetVertexDeclaration 824766D8 (device +0x2D10), CreateVertexDeclaration 824766F8 (the fill inline),
  SetShaderGPRAllocation 824767D8, CDevice::Uninitialize 824745C8 (the VdShutdownEngines caller under Release), and
  **predicated tiling exists at this XDK**: the base's raw BeginTiling / EndTiling hooks go to 8248AA00 / 8248AEF8,
  which take the same full forms.
- **Draws the base never hooks:** besides the three hooked draws (8265A188, 8265A590, 8265AEA0) this game has
  BeginVertices 82659778 (the base's hook form: device, primitive, count, stride; returns the space to fill),
  DrawTessellatedVertices 8265AA08 and BeginIndexedVertices 82659C28, all called by the game's draw wrappers
  sub_824E6350 / sub_824E6500. The base never hooks the last two: BeginIndexedVertices binds the base's own
  unbound raw hook (asura-nx's form: r3-r10 and the ninth argument at sp+84, exactly this function's), and
  DrawTessellatedVertices gets a new hook made from DrawIndexedTessellatedVertices' (not indexed). Both lines carry
  "mua-nx: this game's address" so the remap leaves them; the host tessellation path is untested with a
  non-indexed draw. Both end with a called EndVertices 8265A168 (m_pRing +0x28 = [+0x3314]), bound to the base's
  EndIndexedVertices body as dmc_devil-nx binds it at XDK 21119.
- Left unhooked, with evidence: Present (inline in the game's present path sub_824F8DD8), DrawVerticesUP,
  SetTexture_Inline (Katamari's own copies), BeginRingManual (Katamari's game code calls it; no
  match here), CleanupGprAllocationSetup (inside SetShaderGPRAllocation's only callee 82484DC0).
- Device layout: docs/mua-device-layout.md. 47 of the 58 `native::off` constants proposed by votes over the pairs,
  more by hand (the tiling block is Katamari's minus 0x110; the ring pointer and its limit moved to +0x28 / +0x30);
  one (SideBuffer) still unsure after a second, aligned vote. The state table constants move to 0x82891FA0 (10 records before the first real one) / 0x82892430 (applied).

**Reachability sweep** (tools/mua_d3d_sweep.py, out/d3d_sweep.txt; 13:45): 96 Direct3D functions are called from
game code without a hook. 93 reach no ring write and write no device field Renut tracks, except Suspend 8246C430 and
Resume 8246C4C8 (system notification, the hooked BlockUntilIdle, a suspended bit). Three reach the ring:
- 82472F80 (3 callers): takes the current fence (+0x2A1C), notes it at +0x2A2C, calls the hooked KickOff and returns
  the fence. The ring work is the hooked KickOff's: nothing to add.
- 8248B3A0 (r3, r4) and 8248B690 (r3), a pair the game calls around a flag (824E6778 sets it, 824E67C8 clears it):
  per-tile clears with predication 1, 2, 0 using BeginTiling's clear colour (+0x3270), so most likely BeginZPass /
  EndZPass. Their clears, viewports and predication go through hooked functions; their own packets go to the ring
  Renut never reads. Without a tiled replay a Z pass draws once, the full pass, which is the same picture. CHECK at
  the first Renut boot: a depth or clear problem in a frame that calls them means they need hooks.

**Guest constants in app/src** (14:00; out/stale_consts.txt lists every `0x82xxxxxx` / `0x83xxxxxx` used in code,
not comments). The renderer's Direct3D data addresses, applied (RENUT=ON files only, tagged `mua-nx:`), found with
tools/mua_data_refs.py (the address each paired function forms at the aligned instruction) and checked by their bytes:

| Constant | Katamari | Here | Evidence |
| --- | --- | --- | --- |
| kRenderStateTable | 0x82AD8E48 | 0x82891FA0 | indexed by state number: 10 placeholder records before the first real one (0x82892018), as TFU's 0x82F43938 / 0x82F439B0 |
| kSamplerStateTable | 0x82AD9308 | 0x82892430 | InitializeApiState |
| kFormatTable | 0x820FA9D0 | 0x82049ED8 | bytes equal TFU's |
| kDeviceCapsVa | 0x820FC1F8 | 0x8204B088 | bytes equal TFU's |
| kGlobalQwordVa | 0x82AD93F8 | 0x82892520 | the qword after the sampler table, as at Katamari and TFU |
| kVdGlobalDeviceImportSlot | 0x82000750 | 0x820005B0 | D3DResource_Destroy; TFU's import-table layout |
| kFullViewport | 0x820FAEB4 | 0x82049E60 | SetSurfaceInfo; the size words are 0x7FFFFFFF here, 0xFFFF in TFU. CHECK |
| kGameNoLargePagesVa | 0x8315DFE0 | 0x82BC13D8 | XPhysicalAlloc 82467308 reads it and clears MEM_LARGE_PAGES |
| kHiZOwnerVa | 0x8315E830 | 0x82BC13E4 | CreateSurface, D3DResource_Destroy (3 votes). CHECK |

The rest are the base's own games' features (Banjo's widescreen, cvar menu, photo capture, thread slots, townsfolk,
mouse controls, hand natives, the native XAudio reverb): their files are either not built here (widescreen,
cvar_menu, StopNSwap, env_map_pool, photo_capture, thread_slots, banjo_reverb_native, banjo_xaudio_native) or
built with their hooks at Banjo addresses that are no function start here (tools/hook_collisions.py, 10:10), so
their bodies and constants never run.

**Shader dump** (14:10, tools/mua_shader_dump.py; Python 3.11, which has xxhash here): the base already reads this
XDK's containers: reblue-XenosRecomp's container_10.h (culdcept-nx, the same 2.0.3424 compiler) converts version 0x10
to 0x11 after hashing. The tool walks z/assetsfb.wad by its zip local headers (1,186 entries), inflates each .fb /
.igb, finds 0x102A10xx at any byte and keeps what passes container_10.h's IsContainer10 checks: **619 unique
containers, 14 vertex and 605 pixel** (2,461 copies; 2,454 magic matches rejected as chance), every one with its
constant table's vs_3_0 / ps_3_0 version word. Most sit in the wad's shaders/ folder and two maps' packages
(act3/asgard, act5/doom); 2 in default.xex. Written to out/renut_shader_dump as {vs,ps}_<xxh3>.bin with
out/renut_shader_dump/where.txt (game data: never committed). CHECK at the first Renut run: 14 vertex shaders is
few for a game with skinned characters, so the renderer's shader_capture folder decides whether the game builds
more at run time or the packages hold them in another form.

Still needed before the Renut build: the last unsure offset, the CHECK
lines in the map, the shader library build from out/renut_shader_dump (tools/build_shader_library.sh), then applying the map (tools/renut_hook_remap_mua.py: its dry run places 303 hooks, leaves 20 unhooked,
no address twice), post_codegen in full and hook_bypass_check.

## Base hooks at Katamari's addresses that land on this game's function starts

`tools/hook_collisions.py --only-starts` after the first code generation: 22 at a function start of this game, 434 not
a function here. 20 are Renut's D3D hooks (`d3d/hooks/device.cpp`: sub_8225D1D0 unhooked form, sub_824DE218,
sub_824D0290; `d3d/hooks/state.cpp`: sub_824DBC40, 824DBCD0, 824DC518, 824DC4E8, 824DC870, 824DCE60, 824DDAC0,
824DB8C8, 824E67C8, 824DE3C0, 824DBCC0, 824DBC30, 824DC3D8, 824DC4A8, 824DC508, unhooked forms sub_82636ED0,
sub_82244B18) and 2 are `src/me/banjo_me_hooks.cpp`'s sub_821DF948 (not built). Renut's hook files are compiled only
with BANJO_RENUT_RENDERER, so the first PC build (RENUT=OFF, the SDK's emulated GPU) runs none of them. Before any
Renut build every one of the 456 must be moved to this game's own D3D function or left unbound.
`src/me/me_ring_wait.cpp`'s REX_HOOK_RAW(sub_82634740) is not a function here (inert).

## Calling-convention censuses (step 2, first read)

- `tools/cc_entry_census.py`: pointer-reached functions reading v0 or v32-v63 on entry: **none** (as required).
- `tools/cc_exit_census.py`: 7 reads of a register after an indirect call, all value-independent:
  - 6 are `twi 31,r0,22` in sub_8247F7A8 (@109, @125, @140) and sub_82686098 (@74): TO=31 traps whatever r0 holds,
    so the read never depends on what the callee left in r0.
  - 1 is `and. r11,r10,r6` at 0x8269D9A8 in sub_8269D7D0 (@214 -> @118). Traced by hand (`tools/ppc_dis.py` over
    out/renut_image.bin): the function's two indirect calls (0x8269D970, 0x8269DB28) both lead back to the loop head
    at 0x8269D8C4, whose `lwz r6,84(r1)` at 0x8269D8C8 reloads r6 from the stack before every path reaches the read
    (the only path that skips the reload, 0x8269D8C0 `b 0x8269D8CC`, is the first entry, before any call). So the
    callee's r6 is never read; the census's forward walk is conservative here.
- So the exit-dead liveness this game's code generation relies on holds for every site the census found. The
  register-diet keys (non_volatile_as_local, elide_lr_stores, non_argument_as_local) still need their own audits
  (`tools/non_argument_audit.py`, `read_before_write.py`) before they are turned on.

## Jump tables

`tools/switch_check.py --image out/renut_image.bin --gen app/generated` (out/switch_check.txt, 2026-12-04): **0
truncated, 0 wrong targets, 0 missed, 0 extra**, so no `[[switch_tables]]` entry is needed. Left to read by hand:
4 halfword tables with no bound the tool could find on the straight-line path (sub_8269D7D0 at 0x8269DCCC, 17 cases
generated, behind a byte table bounded by `cmplwi r9,14` at 0x8269DC40; sub_826F0290 at 0x826F0320 and 0x826F055C, 14
and 23 cases; sub_82835558 at 0x82835790, 8 cases) and 2 odd shapes at 0x82809F88 / 0x8280C3D8, generated as indirect
calls (right if their targets are registered functions: a stop would say "unregistered function").

## The first PC build (RENUT=OFF)

- glslangValidator first (`tools/build_glslang_local.bat`): build_pc compiles the native renderer's EDRAM shaders with
  it and stops about 400 steps in without it.
- The base's RENUT=OFF build does not link: always-built files (mua_keys.cpp's frame cap, the profiler and its overlay)
  call 12 functions of display_sync.cpp, perf/frame_stats.cpp and banjo_renut_tuning.cpp, which only the Renut build
  compiles. `app/src/mua_renut_off_stubs.cpp`, compiled only with RENUT=OFF, gives each one's "off" answer (no
  display pacing, no queue drain, no per-mode MSAA / SMAA keys, empty frame statistics). The Renut build is unchanged.
- renut.exe linked 11:07 (62 MB). The boot log lists 18 `katamari_hand_*` switches ON: inert here. They run only from
  the localized hot copies (cpu/banjo_hot_guest.cpp), whose lists are empty in this port, and no hook binds one at a
  Katamari address. They go when this game's own hot list is made (step 6).

## The first Renut build and boot on the PC (2026-12-04, 13:45-14:15)

- Build env: `tools/pc_env_local.bat` with `-DBANJO_RENUT_RENDERER=ON`. DXC (dxc.exe, dxcompiler.dll, dxil.dll,
  dxcompiler.lib) is copied from the base's own reblue-XenosRecomp thirdparty folder into the same path here
  (gitignored; no download).
- Static asserts that pinned the base's layout (queued.cpp's delta window, command_buffers.cpp's head chunks and
  inherit tail, draw.cpp's field ranges) now pin this game's (m_Constants at 0x400, tail from 0x2700).
- Two imports moved to this game's functions: GetCurrentThreadId 826576D0 (the only `lwz r11,256(r13); lwz
  r3,332(r11); blr`) and XMemFree 82468A78 (called three times by D3DResource_Destroy 8247B570, as in TFU).
- Black screen: d3d_native_state.cpp had private constants the inventory did not tag (written as named constants with
  no device accessor): viewport scale words, GPR allocation, screen-extent query mode, copy control / destination /
  depth clear, depth clear, export address, two raw words. Moved by the same -0x80 / -0x84 as their neighbours.
- Predicated tiling: this game's tiles overlap ((0,0)-(672,720) and (640,0)-(1280,720)). Resolving and clearing each
  whole left a 32-pixel black column; EndTilingImpl (hooks/draw.cpp) trims each tile to the start of a later tile that
  spans it.
- Diagnostics: RenderDoc's trigger (tools/rdc_trigger.py) never attached here; Renut's own capture
  (`--s4ep2_frame_capture=true --s4ep2_capture_auto_s=N`) writes the draw list and the scanout.
- Open: one shader fails translation ("partial explicit stage input location assignment via vk::location"); the
  private-tail fields Renut owns (swap count, refresh rate, MinusOne) against any game reads; the viewport's int words
  against Renut's floats; the Z-pass pair 8248B3A0 / 8248B690.

## Gameplay on Renut and the PSIZE inputs (2026-12-04, 14:42-14:51)

- renut_play1 / renut_play2 (Renut, `--input_script` as play2, 200 s): controllable play at 180 s, no crash; the 180 s
  frame of renut_play2 matches the emulated GPU's play2 frame by eye (not a pixel comparison of one frame).
- The one shader that failed translation was the particle vertex shader vs_a20bfb80aaf6c745 (shaders/particle.igb):
  it reads PSIZE0-2 as vertex inputs, with no vk::location rows, so DXC refused the SPIR-V and the draws were skipped.
  shader_common.h `RENUT_VERTEX_INPUT_PSIZE` (rows at 29-31, on here; the base would keep it off) and the host enum's
  `PointSize`. After it: 0 shaders missing in 200 s.

## The first Switch build (step 4, 2026-12-04, 14:52-15:13)

- PC tools for the deko3d shaders (`tools/deko3d_build_tools_local.sh`): uam built with MSYS2's MinGW GCC
  (C:\msys64\mingw64; devkitPro's MSYS2 clang64 folder is empty on this PC) and the Vulkan SDK's spirv-cross.exe in
  place of a SPIRV-Cross build (no source on this PC, nothing downloaded; the base builds UnleashedRecomp-NX's copy:
  compare the GLSL if a deko3d shader differs from the base's).
- Shader package (`$env:PY=<Python 3.11>; tools\switch_shaders.ps1`): 619 of 619 translated and compiled by uam,
  app/out/renut_switch/deko3d_glsl.bin 1.5 MB.
- `tools\build_switch_local.bat`: this PC's toolchain (pc_env_local.bat) and a Mesa stand-in of headers only
  (out\nvk_standin\include from plume's Vulkan-Headers). The build links no Vulkan driver (REXGLUE_SWITCH_NVK OFF).
- devkitPro here has no switch-libopus: sdk/src/filesystem/CMakeLists.txt now warns and defines REX_NO_OPUS (both Opus
  decoders return none, as on a PC without the library). This game has no Opus re-encodes yet; step 8 would need the
  portlib if it makes any.
- 10 jobs took commit memory to 5 GB at step 896 of 1129 (10 compilers, 6.8 GB); stopped by PID and resumed with
  `JOBS=6`: 11 GB free at the end. Use JOBS=6 on this PC.
- app/out/switch/renut.nro, 63 MB, linked 15:13.
- The built-in Switch defaults (app/mua_switch_defaults.toml and mua_switch.toml) still carry Katamari's
  `msaa_level = 4` (Katamari's user's decision): it changes the picture, so it is the user's decision here.
- Ryujinx: the SD folder C:\ryu-data\mua\sdcard\switch\mua-nx has game_root as a junction to C:\MUA-nx\game (no 5.6 GB
  copy). Test toml out/emu_test.toml (logging on, an input script), put back after each run by run_ryujinx_local.ps1.

## In-game music: XMA sync loss (2026-12-04, 15:30-17:50, fixed on PC)

Root cause (17:40, fixed by kevent_guest_reset, commit 8189f1ce): not the decoder. The game's stream thread
(sub_823A8E58) takes requests from a 64-entry ring (tail +2092, head +2094 of its object; producers sub_823A89E8,
sub_823A8C08, sub_823A8728, sub_823A8C98), reads each into a staging area at 0x82B10C60 and copies it to the
request's destination (sub_82827120), for the level music the two XMA input buffers. Between requests it resets its
manual-reset KEVENT by storing 0 into the header itself (sub_8248C688, an inlined KeResetEvent) and waits with no
timeout (sub_8248C698). The SDK's host event never saw the store, stayed signaled, and every wait returned at once:
the thread re-ran stale ring slots and re-read old 128 KB chunks of heli1_v.zss into the music buffers hundreds of
times a second while the decoder read them. How it was found: mua_xma_write_trap (the buffers' views made read-only;
the writer's stack, logged in xmemory.cpp's stale-protection recovery, was the stream thread's memcpy), then
mua_stream_trace (pass-through hooks on the four producers: they queued normally, so the consumer re-ran). Fix:
XEvent keeps the native header and writes its signal state on Set (1), Pulse, Reset and Clear (0) while the header
still carries the kXObjSignature stash; before each wait (single and multiple) a 0 there with the host event
signaled resets the host event. A/B, same build and input, 160 s: off 6356 FFmpeg errors and 400+ reads, on 0 and
44. The text below is the investigation as it went (the decoder-side theories were wrong; their cvars stay, off).


Symptom (console, Mark): the intro FMV's sound is right; in play the background music sounds sped up. The PC shows
the same as thousands of FFmpeg wmapro errors ("broken frame", "would have to skip N bits", "Reserved bit") and
xma_frame_guard skips with frame lengths of 16,000-32,000 bits.

What the music is: 4 mono 44.1 kHz streams interleaved packet by packet (packet skip 2-5, metadata 0) in two input
buffers of 64 packets that the game alternates (1F527800 and 1F548000 in these runs), the same two buffers set on 4
contexts that start at packets 0, 1, 2 and 3. Each stream's frames chain across packets and across buffers (no
block restart: a frame of each stream runs on into the next buffer).

Measured:
- The data is valid. Buffers 1+2 joined: all four streams walk 410-422 frames with every run-on matching the next
  packet's first-frame offset, through split length fields and frames ending on a packet boundary.
- The contexts enter buffer 2 at the right packet for their stream (read offsets 970, 16659, 33475, 49897).
- Buffer 3 (buffer 1's address refilled) is read while it changes: copies taken by different contexts within
  0.15 s of each other differ (one new, three still the old contents), and later copies of the same address differ
  in some 8-packet groups and not others (written piece by piece). Streams 0 and 3 break entering buffer 3, 1 and 2
  entering buffer 5. FFmpeg's errors begin at frame 410, the frame count of buffers 1+2.
- Buffers 1 and 2 last about 2.4 s each; buffer 3 is gone in about 1 s: the decoder races through garbage, drops
  frames, and the music plays fast and broken.
- Not the cause: the frame cache and lazy codec open (off: same errors); the packet-skip handling across buffer
  changes (mua_xma_keep_skip_across_buffers: both fixes on, errors unchanged, the kept-packet path never ran for the
  music: the game always had the next buffer marked valid).

Open: why the refill lands while it is read. Either the game marks the buffer valid before its read into it
completes (a real console reaches it only after the other buffer's 2.4 s; check whether this decoder reaches it
earlier than playback needs), or the game starts the refill late because it waits on something this runtime
signals late (the context it watches releasing buffer 1, or the read's completion). Next: log the guest writes of
input_buffer_N_valid and the file read into 1F527800 (address and time) against the contexts' swaps. Both are
built in (16:42), not yet run:

    tools/run_pc.ps1 -Seconds 90 -Name xma_watch1 -Extra "--banjo_renderer=renut --mua_xma_watch=true
      --mua_trace_read_phys=525498368 --input_script=20:START,25:START,30:START,40:A,45:A,50:A,55:A,60:A,65:A,70:A"

Read: "[mua xma watch]" (a context's new buffer, valid bits, "DATA CHANGED while read") against "[mua read watch]"
(reads into the buffers). No read lines but changing data means the game copies into the buffer itself (from a
read elsewhere); then find that copy's code from the buffer address.

xma_watch1 (16:47, 90 s; out/pc_runs/xma_watch1):
- No NtReadFile lands in the music buffers: the game copies the music into them itself.
- Buffer 0 (1F527800) is marked valid again 70 ms after the contexts leave it (21.79 s), but its new data arrives
  only about 2.25 s later, at the moment the contexts enter it (24.04 s), and goes on changing for at least 120 ms
  while they read (568 "DATA CHANGED while read" lines). Within that 0.1 s the contexts skip to packets 5, 9, 13, 17,
  21 (frames from stale data rejected, then garbage chains): the buffer is used up far faster than playback.
- So the writer is not late by accident: it fills the buffer when the decoder arrives. Likely the game paces its
  copy by the decoder's progress (it reads the context's read offset or current buffer, or waits on an event the
  decoder's swap sets) and, on the console, copies the first packets in microseconds, before the hardware reads
  them. Here the decoder starts on the new buffer in the same call that left the old one, before the guest thread
  that copies can run. Next: find the copy (a guest write into 1F527800: a breakpoint-style check in the watch, or
  the XMA library's XMAGetInputBufferReadOffset / buffer-done callers) and what it waits on; the fix is then to
  let the decoder stop at the buffer change (return after the swap, decode the new buffer on the next kick) so the
  guest's copy runs first, as the hardware's latency allows.

Tools: mua_xma_capture=N (sdk/src/audio/xma_context.cpp: the first N input buffers by context, address and first
bytes, to app/out/pc/xma_capture, never committed); tools/mua_xma_check.py.

## Game-specific fixes

(one row per fix: symptom, cause, fix, evidence)

| Symptom | Cause | Fix | Evidence |
| --- | --- | --- | --- |
| First boot: "Call to invalid or unregistered function at guest address 0x82528FA0" right after start | a virtual-call thunk reached only through a vtable, in the gap after the thunk sub_82528F90 | `tools/pointer_fixpoint.py`: 38 data-pointer functions declared in app/overrides.toml (42 candidates; fixpoint on pass 2) | out/pc_runs/boot1, out/pointer_fixpoint.log |
| play1 crashed about 90 s in: access violation in VCRUNTIME140's memcpy | BitStream::Copy under XmaContext::Decode with a wild source (crash.txt) | sdk/src/audio/xma_context.cpp: frames that do not fit the copy buffers are skipped, not copied (xma_frame_guard) | play2, play3: no crash in 200 s each, but the guard never fired (intermittent: not yet proven) |
| Boot runs but draws nothing; "VdInitializeRingBuffer: no GPU emulation loaded" | the RENUT=OFF build's default leaves gpu_plugin unset | run with `-Extra "--gpu_plugin=xenos"` | out/pc_runs/boot2, boot3 (title screen) |

PC runs so far: boot3 (2026-12-04 11:39, 90 s, `--gpu_plugin=xenos`) reaches the title screen over the intro movie
with XMA audio. play1 (11:40, `--input_script=20:START,25:START,30:START,40:A,...` every 5 s) reaches the first
level in-engine by 75 s (letterboxed, likely the opening cutscene), then the process ends by itself about 90 s in with
no FATAL line; ffmpeg's XMA decoder logged "broken frame: channel len > samples_per_frame" just before. Windows'
Application log: access violation 0xC0000005 in VCRUNTIME140.dll at offset 0x1BC79 (a host copy routine).

The caller (the base's PC crash report, app/out/pc/logs/crash.txt, written by banjo_pc_profiler.cpp's CrashReport):
`memcpy <- rex::stream::BitStream::Copy <- rex::audio::XmaContext::Decode <- XmaContext::Work <-
XmaDecoder::WriteRegister <- MMIOHandler::CheckStore <- sub_8248F1B8` (the game's XMA register write), a read of
FFFFFFFFFFFFFFFF: a wild source pointer in the SDK's XMA frame copy, not the game's code. BitStream::Copy's count and
source are unsigned and wrap when a frame starts inside the packet header or is shorter than the bits to the next
byte. lldb (LLVM's) cannot start on this PC (exit 0xC0000135, a missing DLL), so the crash report was the tool.

Fix (sdk/src/audio/xma_context.cpp, "mua-nx xma_frame_guard", 2026-12-04): before the copy, Decode checks that the
frame starts after the packet header, is at least a frame header long, and fits both the two-packet input buffer and
xma_frame_. One that does not is skipped like the decoder's own "no bits to copy" case (the packet advanced past) and
logged (the first 16). A frame that passes is copied as before: valid audio is unchanged.

Result, honestly: **the crash did not come back, but the guard never fired either.** play2 and play3 (12:02-12:10,
200 s each, the same input script) both reach **controllable play** (the first level's HUD, the hero portraits and
the tutorial prompt about switching heroes, at 180 s) with no crash, and 0 `xma_frame_guard` lines. So the bad frame
did not occur in those two runs: the crash is intermittent, and the guard is not yet shown to be what stops it. Keep
it (it can only skip a frame that would have crashed) and watch for its log line. FFmpeg still logs XMA "broken
frame" errors (1,186 in play2): the decoder's input from this game is worth a look on its own (the sound banks'
XMA streams, or how the game feeds the decoder).
