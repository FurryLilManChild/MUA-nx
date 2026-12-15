# The Direct3D device's layout at XDK 2.0.3424 (proposed, not yet applied)

mua-nx, 2026-12-04. Renut's `native::off` constants (app/src/renut_engine/gpu/d3d/d3d_native.h) hold Katamari's
offsets (XDK 2.0.5632). This game's device is 0x5000 bytes (CreateDevice 8246C660: `li r3,20480`; Katamari 0x5700),
so every private field moves. Nothing here is applied yet: the change goes in with the Renut build, after the shader
container work (docs/mua-notes.md, "Renut's D3D hooks: the hand map").

## How

1. `tools/d3d_field_votes.py C:/TFU-nx-ult/app/generated app/generated out/tfu_mua_pairs.txt` (TFU-nx-ult's tree read
   only; its d3d_native.h holds the same names at XDK 2.0.6534): each aligned load or store of the 274 hook pairs is a
   vote "TFU offset -> this game's" (out/field_votes_tfu_mua.txt, 100 offsets, nearly all unanimous).
2. `tools/mua_device_offsets.py <base header> <TFU header> <votes>`: a constant takes its own vote, else the delta
   its voted neighbours share, else UNSURE (out/device_offsets_mua.txt).
3. By hand, from the disassembly of this game's functions (below).

The zones (TFU -> here): -128 from 0x2880 to 0x2AA4 (the register shadow), -132 at the flags bytes 0x2ABC-0x2ABF,
-272 from 0x2E38 to 0x30F0, -276 from 0x3194 to 0x31CC, about -376 around 0x34D4-0x351C, -1420 at the auto
surfaces 0x39E8-0x39F0. Offsets under 0x2000 (the state call tables, the fetch constants) are taken as unchanged and still need checking.
**The ring pointers did move:** every KickOff check here (SetShaderGPRAllocation 824767D8, Sync 8248A130) reads the
ring pointer at +0x28 and its limit at +0x30 (`lwz r3,40` / `lwz r11,48`, `stw r11,40` after writing), where the
base has `Ring` 0x30 and `RingLimit` 0x34. **Corrected later the same day:** the word at +0x30 that the KickOff
checks compare against is the ring *guarantee* (TFU compares against its 0x38 the same way), not the limit. This XDK has
no second predicated mask, so the header is 8 bytes shorter: Ring 0x28, RingLimit 0x2C, RingGuarantee 0x30,
ReferenceCount 0x34, then the four call tables (97 render states) from 0x38 (InitializeApiState 82473C60).
PredicatedPending2 moved to Renut's own tail of the device block (0x5008; see "Applied" below).

## Votes and zones

| Name | Base (Katamari) | TFU | Proposed here | Evidence |
| --- | --- | --- | --- | --- |
| Ring | 0x0030 | 0x0030 | 0x0028 | by hand: every KickOff check here (see above) |
| RingLimit | 0x0034 | 0x0034 | 0x002C | by hand (corrected: 0x30 is the guarantee) |
| RingGuarantee | 0x0038 | 0x0038 | 0x0030 | by hand: the KickOff checks' compare word |
| PredicatedPending2 | 0x0028 | 0x0028 | 0x5008 (Renut's tail) | none at this XDK |
| SetRenderStateCall | 0x0040 | 0x0040 | 0x0040 | below the private part (0x2000): taken as unchanged. CHECK |
| SetSamplerStateCall | 0x01D4 | 0x01D4 | 0x01D4 | below the private part (0x2000): taken as unchanged. CHECK |
| GetRenderStateCall | 0x0224 | 0x0224 | 0x0224 | below the private part (0x2000): taken as unchanged. CHECK |
| GetSamplerStateCall | 0x03B8 | 0x03B8 | 0x03B8 | below the private part (0x2000): taken as unchanged. CHECK |
| TextureFetch | 0x0480 | 0x0480 | 0x0480 | below the private part (0x2000): taken as unchanged. CHECK |
| VertexFetch | 0x06F0 | 0x06F0 | 0x06F0 | below the private part (0x2000): taken as unchanged. CHECK |
| SurfaceInfo | 0x2880 | 0x2880 | 0x2800 | own vote -128 (delta -128) |
| Color0Info | 0x2884 | 0x2884 | 0x2804 | own vote -128 (delta -128) |
| DepthInfo | 0x2888 | 0x2888 | 0x2808 | zone -128 (voted 0x2884 and 0x288C) |
| WindowOffset | 0x28C0 | 0x28C0 | 0x2840 | zone -128 (voted 0x2894 and 0x28D8) |
| WindowScissorTL | 0x28C4 | 0x28C4 | 0x2844 | zone -128 (voted 0x2894 and 0x28D8) |
| WindowScissorBR | 0x28C8 | 0x28C8 | 0x2848 | zone -128 (voted 0x2894 and 0x28D8) |
| ColorMask | 0x28DC | 0x28DC | 0x285C | own vote -128 (delta -128) |
| DepthControl | 0x2934 | 0x2934 | 0x28B4 | own vote -128 (delta -128) |
| BlendControl0 | 0x2938 | 0x2938 | 0x28B8 | own vote -128 (delta -128) |
| ColorControl | 0x293C | 0x293C | 0x28BC | own vote -128 (delta -128) |
| HiControl | 0x2940 | 0x2940 | 0x28C0 | own vote -128 (delta -128) |
| ClipControl | 0x2944 | 0x2944 | 0x28C4 | own vote -128 (delta -128) |
| ModeControl | 0x2948 | 0x2948 | 0x28C8 | own vote -128 (delta -128) |
| BlendControl1 | 0x2958 | 0x2958 | 0x28D8 | own vote -128 (delta -128) |
| BlendControl2 | 0x295C | 0x295C | 0x28DC | own vote -128 (delta -128) |
| BlendControl3 | 0x2960 | 0x2960 | 0x28E0 | own vote -128 (delta -128) |
| FenceCompletion | 0x2A90 | 0x2A90 | 0x2A10 | zone -128 (voted 0x2A88 and 0x2A9C) |
| FenceTag | 0x2A9C | 0x2A9C | 0x2A1C | own vote -128 (delta -128) |
| FenceNoWrite | 0x5404 | 0x541C | 0x4DF4 | aligned vote (Swap, 1 vote; tools/mua_align_votes.py). CHECK |
| FenceRingBits | 0x3A30 | 0x3A48 | 0x34BC | aligned vote (SetRingBufferParameters); its neighbours 0x3A34-0x3A5C all -1420 |
| CommandBufferTagMask | 0x2AA0 | 0x2AA0 | 0x2A20 | own vote -128 (delta -128) |
| TilePredication | 0x2AB4 | 0x2AB4 | 0x2A30 | aligned vote (SetPredication), -132 as the flags |
| RunPredication | 0x2AB8 | 0x2AB8 | 0x2A34 | aligned vote (SetPredication), -132 |
| Flags | 0x2ABC | 0x2ABC | 0x2A38 | own vote -132 (delta -132) |
| Flags1 | 0x2ABD | 0x2ABD | 0x2A39 | zone -132 (voted 0x2ABC and 0x2ABF) |
| Flags2 | 0x2ABE | 0x2ABE | 0x2A3A | zone -132 (voted 0x2ABC and 0x2ABF) |
| Flags3 | 0x2ABF | 0x2ABF | 0x2A3B | own vote -132 (delta -132) |
| ScissorRect | 0x317C | 0x3184 | 0x3070 | by hand (below) |
| IndexBuffer | 0x308C | 0x3094 | 0x2F84 | own vote -272 (delta -272) |
| RenderTargets | 0x3090 | 0x3098 | 0x2F88 | own vote -272 (delta -272) |
| DepthStencil | 0x30A0 | 0x30A8 | 0x2F98 | own vote -272 (delta -272) |
| StreamSources | 0x30A4 | 0x30AC | 0x2F9C | zone -272 (voted 0x30A8 and 0x30F0) |
| StreamStrides | 0x30E8 | 0x30F0 | 0x2FE0 | own vote -272 (delta -272) |
| Textures | 0x30F8 | 0x3100 | 0x2FF0 | by hand: SetTexture 824719D0 indexes (r4 + 3068) * 4, TFU's 822DC378 (r4 + 3136) * 4 |
| Predication | 0x319C | 0x31A4 | 0x3090 | own vote -276 (delta -276) |
| RunPredicationState | 0x31A0 | 0x31A8 | 0x3094 | own vote -276 (delta -276) |
| PredicationSet | 0x31A4 | 0x31AC | 0x3098 | zone -276 (voted 0x31A8 and 0x31B8) |
| TilingSurfaces | 0x31B0 | 0x31B8 | 0x30A4 | own vote -276 (delta -276) |
| TileCount | 0x31C4 | 0x31CC | 0x30B8 | own vote -276 (delta -276) |
| TileRects | 0x31C8 | 0x31D0 | 0x30BC | by hand (below). CHECK |
| TileOrigins | 0x32B8 | 0x32C0 | 0x31AC | by hand (below). CHECK |
| TilingExtent | 0x3374 | 0x337C | 0x3264 | aligned vote (D3D_SetViewport pair) and by hand: Flags - 8 |
| CommandBuffer | 0x34B4 | 0x34CC | 0x3354 | aligned votes put TFU 0x34D4 at 0x335C (12 votes, -376); 0x34CC by the same delta. CHECK |
| SideBuffer | 0x4140 | 0x4158 | ? | UNSURE: no votes; read the side buffer functions |
| AutoDepthStencil | 0x39D0 | 0x39E8 | 0x345C | own vote -1420 (delta -1420) |
| AutoFrontBuffer | 0x39D4 | 0x39EC | 0x3460 | zone -1420 (voted 0x39E8 and 0x39F0) |
| AutoBackBuffer | 0x39D8 | 0x39F0 | 0x3464 | own vote -1420 (delta -1420) |

## By hand

| Field | Here | Base (Katamari) | Evidence |
| --- | --- | --- | --- |
| ScissorRect | 0x3070 | 0x317C | D3DDevice_SetScissorRect 8246EC20 stores the rect at 0x3070-0x307C, where TFU's 822D71B0 stores at 0x3184 (-276, as the zone) |
| TileCount | 0x30B8 | 0x31C4 | BeginTiling 8248AA00 stores Count (r5) there; the vote agrees |
| TileRects | 0x30BC | 0x31C8 | follows TileCount, as in the base. CHECK |
| TileOrigins | 0x31AC | 0x32B8 | TileRects + 0xF0 (15 rects of 16 bytes), as in the base. CHECK |
| TilingExtent | 0x3264 | 0x3374 | Flags - 8, as in the base. CHECK |
| BeginTiling Flags | 0x326C | 0x337C | BeginTiling stores Flags (r4) there |
| BeginTiling clear colour | 0x3270 | 0x3380 | 16 bytes (two std) |
| BeginTiling clear Z | 0x3280 | 0x3390 | stfs f31 |
| BeginTiling clear stencil | 0x3284 | 0x3394 | stw of r9 |
| Vertex declaration | 0x2D10 | (TFU 0x2E2C) | SetVertexDeclaration 824766D8 |
| VerticesRingEnd (d3d.h kDeviceOffsetVerticesRingEnd) | 0x3314 | 0x3474 | BeginVertices 82659778 keeps the ring end there; EndVertices 8265A168 (called, not inline, at this XDK) restores m_pRing +0x28 from it, which also confirms Ring at 0x28 |
| GPR allocation | 0x2A28 | - | SetShaderGPRAllocation 824767D8 |
| Viewport MinZ / MaxZ | 0x3068 / 0x306C | - | D3DDevice_SetViewport 8246ECE8 |

The tiling fields are Katamari's minus 0x110 from Flags to the stencil, and minus 0x10C at TileCount: 4 bytes went
somewhere between, so TileRects, TileOrigins and TilingExtent need a second reading (EndTiling 8248AEF8 reads
0x30A4-0x30B8, 0x326C, 0x3280, 0x3284, 0x32A0, 0x32B4).

## Still open

- Second pass (tools/mua_align_votes.py: the pairs aligned instruction by instruction, so functions of different
  lengths vote too, plus hand reads) settled 10 of the 11 UNSURE rows. Left: SideBuffer (no votes), RingGuarantee
  and PredicatedPending2 (the ring moved, so their old values are suspect), and every row marked CHECK.
- `kStateTagChunks` (TouchBits ranges) and every `static_assert` on the device size.
- The state tables (applied 14:00): `kRenderStateTable` 0x82AD8E48 -> **0x82891FA0** (indexed by state number, 10
  placeholder records before the first real one at 0x82892018) and `kSamplerStateTable` 0x82AD9308 -> **0x82892430** (d3d_native_state.cpp), with the record counts read from this game's tables
  (out/mua_state_tables.txt). Leaving Katamari's addresses would make the device call whatever words sit there.

## Applied (2026-12-04, 13:20-14:20)

`tools/mua_layout_inventory.py` lists every device offset literal in Renut's Direct3D sources (268, from the named
constants, the accessor calls and every line the base's own remap tagged `katamari-nx: A->B`) with TFU-nx-ult's value
on the same line and a proposal: rule (the public part, hand-read), vote, zone, hand, or priv. `tools/mua_layout_apply.py`
writes them, each line tagged `// mua-nx: old->new (basis)`. Done by hand on top:

- d3d.h `Device`: no predicated mask; ring words 0x28-0x34; call tables of 97 / 20 / 97 / 20 from 0x38; m_Constants
  0x400; the packets 0x80 earlier; static_asserts to match.
- `kDeviceAllocSize` 0x6000: the game's device is 0x5000 (Direct3D_CreateDevice 8246C660); Renut's fields with no place
  at this XDK live past 0x5000, where no game code reads: SwapCount 0x5000, SwapFenceTag 0x5004, PredicatedPending2
  0x5008, the Swap's pending word and flag 0x500C / 0x5010, GammaUpdateFlags 0x5014, SideBuffer 0x5018, the cleared word
  0x501C, the 41 -1 words 0x5020, ScalerParameters 0x5100, the refresh rate 0x5140, the tile index array 0x5180, the
  gamma ramp 0x5200-0x5E00. CHECK at boot whether the game reads any of them (the swap count above all).
- By hand from this game's code: the critical sections 0x34D4 / 0x34F0 and QueryPerformanceFrequency 0x4E30 (device
  init 82474360), BehaviorFlags 0x4FC0 (CreateDevice), the Swap's present block 0x33D0 (Swap 8248A2B8, r31+13264).
- The viewport (0x3058) is six words here (SetViewport 8246ECE8 stores 0x3058-0x306C, x/y/width/height as integers):
  Renut's seventh-word write would hit the scissor rect (0x3070), so it is gone. CHECK whether any unhooked code reads
  the viewport as integers (Renut writes floats).
- The snapshot is 0x3098 (Predication + 8: the 24-byte last delta chunk TakeLastChunk handles); render/draw.h's field
  bounds, the touch table (0x400 / 0x700 / 0x2700), the state tag chunks (0x2700, 0x2CEC + 0x108), the chain constants
  (28 head chunks, tail from 9984) and queued.cpp's unread private window (0x2A00-0x2CC0) moved with m_Constants and the
  private render state.
