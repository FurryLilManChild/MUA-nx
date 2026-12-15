# Gold Edition: the Direct3D device layout (XDK 2.0.4929)

The base disc's port (`main`) runs XDK 2.0.3424's device layout (`docs/mua-device-layout.md`). The Gold Edition's
`default.xex` is built with XDK 2.0.4929, and its device differs. This page is the map from the base port's offsets to
Gold's, with the evidence for each. `tools/gold_device_remap.py` applies it to `app/src`: every line it changes keeps
its `mua-nx: A->B` tag and gains `gold: B->G (basis)`.

Method (banjo-nx's, renut-nx `docs/title-update-3.md`): votes over the displacements of 1,337 paired Direct3D functions
(`tools/d3d_field_votes.py`, `out/gmap2/field_votes.txt`), then every field Renut uses that the votes leave open read by
hand from the paired functions' instructions (`tools/ppc_dis.py`; the generated code of `out/g0` and `app/generated`
side by side).

## What changed

| Part | Base (2.0.3424) | Gold (2.0.4929) | Evidence |
|---|---|---|---|
| Device size | 0x5000 | **0x5680** | Direct3D_CreateDevice 8246C660 `li r3,20480`; Gold 82484A90 `li r3,22144` |
| Second predicated pending mask | none | **0x28** (the game's own, as the reference XDKs) | Gold Resolve 824A2CB8 `ld r11,40(r31)`; 8248F390 `std r11,40(r31)` |
| m_pRing, limit, guarantee, refcount | 0x28-0x34 | **0x30-0x3C** | BeginVertices 82659778 -> 82674158: 0x28 -> 0x30 in 90 places, 0x2C -> 0x34, 0x30 -> 0x38 |
| Render states | 97 | **100** (the reference's 0-99) | InitializeApiState 82473C60 / 8248C420: loop bound 388 -> 400 |
| SetRenderStateCall | 0x38 | **0x40** | `(n+14)*4` -> `(n+16)*4` |
| SetSamplerStateCall | 0x1BC | **0x1D0** | `(n+111)*4` -> `(n+116)*4` |
| GetRenderStateCall | 0x20C | **0x220** | `(n+131)*4` -> `(n+136)*4` |
| GetSamplerStateCall | 0x390 | **0x3B0** (ends at 0x400) | `(n+228)*4` -> `(n+236)*4` |
| Fetch-constant dirty tags | m_Pending word 2, with the states | **word 3** (Renut's own split: 2 states, 3 fetch, 4 misc) | SetStreamSource, SetTexture: `ld r11,16(r31)` -> `ld r11,24(r31)` |
| Viewport | six words, integers | **seven words, floats** (the seventh = 0) | SetViewport 824876F8: `stfs` x, y, w, h, min z, max z at 0x30E0-0x30F4, `stw r11,12536` (0) |
| m_Constants and the packets | 0x400-0x2A2B | unchanged | votes +0 from 0x23A0 to 0x2A24; SetStreamSource's vertex fetch store `stw r9,1652(r11)` in both |

Render states: 0-68 and 76-96 keep their numbers. 60-75 are Wrap0-15 (nibbles of 0x28AC and 0x28B0): the base had ten
of them (its state 69 reads nibble 4 of 0x28B0, which is Gold's 72), Gold has all sixteen. 97 HiZWriteEnable (blend
flags), 98 LastPixel (a MiscPacket bit), 99 LineWidth (default 1.0): Renut's reference table less Buffer2Frames (100).
The state tables Renut names: render states 0x82891FA0 -> **0x828C2D68**, samplers 0x82892430 -> **0x828C3218**
(InitializeApiState's `addi r29,r11,11624` and `addi r26,r11,12824`).

## Private fields: zones

Base offset ranges and their move. "hand" rows were read in the functions named; the rest are the votes, which agree
with every hand-read field.

| Base range | Delta | Gold | Evidence |
|---|---|---|---|
| 0x0400-0x2A2B | 0 | same | votes (11 for the fence tag 0x2A1C); kGprAllocation 0x2A28 by hand (8248F470) |
| 0x2A2C-0x2A7F | +4 | | InitializeApiState: 10800 -> 10804, 10808 -> 10812; flags 0x2A38-0x2A3B (votes 7, 25, 13, 1) |
| 0x2D10 | +148 | 0x2DA4 | SetVertexDeclaration 824766D8 / 8248F378: `stw r4,11536` -> `stw r4,11684` |
| 0x2D14-0x2D37 | +144 | | 0x2D18 -> 0x2DA8 (`std r30,11544` -> `11688`); stream strides 0x2D20 -> 0x2DB0 (votes) |
| 0x2D38-0x306F | +136 | | the render-state setters store 0x2D38-0x2DF8 -> 0x2DC0-0x2E80; SetStreamSource `(n+3047)*4` -> `(n+3081)*4` (0x2F9C -> 0x3024); SetTexture 3068 -> 3102 (0x2FF0 -> 0x3078); viewport 0x3058 -> 0x30E0; 0x2E8B -> 0x2F13, 0x2E90 -> 0x2F18 |
| 0x3070-0x325F | +140 | | (Gold's seventh viewport word) SetScissorRect 8246EC20 / 82487120 stores 0x3070-0x307C -> 0x30FC-0x3108; shaders 0x3080 -> 0x310C; predication 0x3090 -> 0x311C; TileOrigins 0x31AC -> 0x3238 (BeginTiling) |
| 0x3260-0x32A3 | +144 | | one word inserted at Gold 0x32EC; the tiling functions: 0x326C -> 0x32FC (three), 0x3278 -> 0x3308, 0x3280/0x3284 -> 0x3310/0x3314; 0x3298 -> 0x3328 (KickOff 8248AD68) |
| 0x32B4-0x3453 | +224 | | 0x32D0 -> 0x33B0, 0x3314 -> 0x33F4 (BeginVertices), 0x3354 -> 0x3434, 0x3370 -> 0x3450, 0x33B0 -> 0x3490, 0x33D0 -> 0x34B0 (Swap), 0x33A4 -> 0x3484 |
| 0x345C-0x3513 | +1268 | | auto surfaces 0x345C-0x3464 -> 0x3950-0x3958; fence ring 0x34BC -> 0x39B0; present fence 0x34D0 -> 0x39C4; critical sections 0x34D4/0x34F0 -> 0x39C8/0x39E4; 0x3510 -> 0x3A04 |
| 0x3B24-0x3B33 | +1424 | | 8248CB40 |
| 0x4DF4-0x4E0B | +1424 | | FenceNoWrite 0x4DF4 -> 0x5384 (12 votes); present parameters 0x4DFC-0x4E08 -> 0x538C-0x5398 (8248C678) |
| 0x4E10-0x4E1F | +1420 | | |
| 0x4E24-0x4E7F | +1416 | | PerfFrequency 0x4E30 -> 0x53B8; Swap's 0x4E50-0x4E58 -> 0x53D8-0x53E0 |
| 0x4FC0 | +1720 | 0x5678 | behavior flags: CreateDevice `stw r30,20416` -> `stw r30,22136` |
| Renut's tail 0x5000- | +0x680 | 0x5680- | past the game's device; the gamma ramp (0x600 bytes) ends at 0x5E80, inside the 0x6000 allocation |

Votes that look like a third zone (+56 at 0x2ED8-0x2F6C, 0x2F9C, 0x38DC, 0x4798, 0x6264) come from another object whose
functions also take it in r3/r31 (one of its fields is at 0x6264, past the base's 0x5000 device). Stream sources show
it: the +56 vote gives 0x2FD4, SetStreamSource's own code 0x3024.

## Global data

| Name | Base | Gold | Evidence |
|---|---|---|---|
| kFormatTable | 0x82049ED8 | 0x82048E38 | data map (7 votes); its 128 bytes equal |
| kFullViewport | 0x82049E60 | 0x82048DC0 | 0x78 before the format table, as in the base; Gold's holds {0, 0, 0xFFFF, 0xFFFF, 0.0, 1.0} (the base's 0x7FFFFFFF) |
| kDeviceCapsVa | 0x8204B088 | 0x8204A1C0 | data map; bytes equal |
| kGlobalQwordVa | 0x82892520 | 0x828C3308 | the qword after the sampler table (00020000 13414000) |
| kVdGlobalDeviceImportSlot | 0x820005B0 | 0x820005BC | data map (10 votes); the import table is 0xC later there (8248CDB8: 0x82000610 -> 0x8200061C) |
| kGameNoLargePagesVa | 0x82BC13D8 | 0x82BF4788 | XPhysicalAlloc 8247F790 `lis 0x82BF; lwz 18312` |
| kHiZOwnerVa | 0x82BC13E4 | 0x82BF4794 | data map (3 votes); 0xC after the flag as in the base |

## By hand in the sources

- `d3d.h` Device: the head as above, `kDevicePrivateTail` 0x5680, the static_asserts.
- `command_buffers.cpp` SameButPredication: the header it skips ends at the first call table (0x40), from `offsetof`.
- `d3d_native.h` kStateTagChunks: the private render state 0x2D74 + 0x110 (+0x8 on the base's 0x108, so Gold's 0x2E80, a
  new 64-byte chunk, is in).
- `d3d_native_state.cpp` the native SetViewport writes the seventh word (0) again.
- `queued.cpp` kDeltaReadChunks: 42 (12 fetch chunks + 41 tail chunks to the snapshot's 0x3124 - the same 11 unread).
  The unread range 0x2A00-0x2CC0 stays: Gold's fields there move by +4 at most, and a lower bound only compares more.
- `hooks/state.cpp` the viewport and scissor debug line.

## Notes for the base port (no change made)

- XDK 2.0.3424 stores the viewport as integers (`stw r26,12376(r31)` after a `subf`), while Renut reads it as floats.
  Renut's native SetViewport replaces the game's (it writes floats), so this matters only where unhooked base code reads
  the field; a capture comes first if a picture shows it.
- XDK 2.0.3424 marks the fetch constants in m_Pending word 2, with the states, where Renut's TagChunks reads word 3: on
  the base the fetch tags arrive as state tags (the wide state chunks), not as fetch chunks.
