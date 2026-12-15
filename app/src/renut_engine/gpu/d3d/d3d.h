/**
 * @file    gpu/d3d/d3d.h
 * @brief   Guest D3D (Xbox 360 XDK) layouts as used by Banjo-Kazooie: Nuts & Bolts.
 *
 * Offsets come from N&B's own default.xex IDB (typed D3DDevice / D3DConstants /
 * GPU_*PACKET and resource structs); every one is static_asserted. Only fields
 * the renderer reads or maintains are named.
 */
#pragma once

#include <cstddef>

#include <rex/types.h>

namespace renut::gpu::d3d {

// ---------------------------------------------------------------------------
// Resources
// ---------------------------------------------------------------------------

// D3DRESOURCETYPE as N&B's XDK defines it (differs from other XDK versions).
// Common's low 4 bits hold the base type; the 16+ values are what
// D3DResource_GetType reports for texture variants.
enum class ResourceType : u32 {
  VertexBuffer = 1,
  IndexBuffer = 2,
  Texture = 3,
  Surface = 4,
  VertexDeclaration = 5,
  VertexShader = 6,
  PixelShader = 7,
  ConstantBuffer = 8,
  CommandBuffer = 9,
  AsyncCommandBufferCall = 10,
  PerfCounterBatch = 11,
  OcclusionQueryBatch = 12,
  Volume = 16,
  VolumeTexture = 17,
  CubeTexture = 18,
  ArrayTexture = 19,
  LineTexture = 20,
};
constexpr u32 kCommonTypeMask = 0xF;

struct Resource {
  be_u32 Common;          // +0x00
  be_u32 ReferenceCount;  // +0x04
  be_u32 Fence;           // +0x08
  be_u32 ReadFence;       // +0x0C
  be_u32 Identifier;      // +0x10
  be_u32 BaseFlush;       // +0x14
};
static_assert(sizeof(Resource) == 24);

struct TextureFetchConstant {
  be_u32 dword[6];
};
static_assert(sizeof(TextureFetchConstant) == 24);

// A texture header holds the CPU addresses of its base and mip data; the
// GPU address is what D3DDevice_SetTexture (0x821FE558) writes into the
// device's fetch constant: the low 29 bits, plus 4 KB for the 0xE0000000
// (4 KB page) physical view, which starts at physical 0x1000.
constexpr u32 CpuToGpuAddress(u32 cpu_address) {
  return (cpu_address & 0x1FFFFFFFu) + (((cpu_address >> 20) + 0x200u) & 0x1000u);
}

struct VertexFetchConstant {
  be_u32 dword[2];
};
static_assert(sizeof(VertexFetchConstant) == 8);

// D3DBaseTexture / D3DTexture / D3DCubeTexture / D3DVolumeTexture / D3DLineTexture.
struct BaseTexture {
  Resource resource;            // +0x00
  be_u32 MipFlush;              // +0x18
  TextureFetchConstant Format;  // +0x1C
};
static_assert(sizeof(BaseTexture) == 52);
static_assert(offsetof(BaseTexture, Format) == 0x1C);

struct Surface {
  Resource resource;   // +0x00
  be_u32 word[6];      // +0x18 union (surface/depth info, size, format)
};
static_assert(sizeof(Surface) == 48);

struct VertexBuffer {
  Resource resource;           // +0x00
  VertexFetchConstant Format;  // +0x18
};
static_assert(sizeof(VertexBuffer) == 32);

struct IndexBuffer {
  Resource resource;  // +0x00
  be_u32 Address;     // +0x18
  be_u32 Size;        // +0x1C
};
static_assert(sizeof(IndexBuffer) == 32);

// D3DVertexShader / D3DPixelShader / D3DVertexDeclaration headers.
struct Shader {
  Resource resource;
};
static_assert(sizeof(Shader) == 24);

// The microcode container handed to CreateVertexShader / CreatePixelShader
// (same layout XenosRecomp's shader.h reads).
struct ShaderContainer {
  be_u32 flags;
  be_u32 virtualSize;
  be_u32 physicalSize;
  be_u32 fieldC;
  be_u32 constantTableOffset;
  be_u32 definitionTableOffset;
  be_u32 shaderOffset;
  be_u32 field1C;
  be_u32 field20;
};
static_assert(sizeof(ShaderContainer) == 0x24);

// ---------------------------------------------------------------------------
// Device
// ---------------------------------------------------------------------------

constexpr u32 kTextureFetchSlots = 26;
constexpr u32 kVertexFetchConstants = 18;
constexpr u32 kFirstVertexFetchIndex = 78;  // Xenos vfetch index of VertexFetch[0]

// _D3DConstants, the register image D3D keeps for the GPU.
struct Constants {
  TextureFetchConstant TextureFetch[kTextureFetchSlots];  // +0x000
  VertexFetchConstant VertexFetch[kVertexFetchConstants];  // +0x270
  be_f32 VertexShaderF[256][4];                           // +0x300
  be_f32 PixelShaderF[256][4];                            // +0x1300
  be_u32 VertexShaderB[4];                                // +0x2300
  be_u32 PixelShaderB[4];                                 // +0x2310
  be_u32 VertexShaderI[16];                               // +0x2320
  be_u32 PixelShaderI[16];                                // +0x2360
};
static_assert(sizeof(Constants) == 9120);
static_assert(offsetof(Constants, VertexFetch) == 0x270);
static_assert(offsetof(Constants, VertexShaderF) == 0x300);
static_assert(offsetof(Constants, PixelShaderF) == 0x1300);
static_assert(offsetof(Constants, VertexShaderB) == 0x2300);
static_assert(offsetof(Constants, VertexShaderI) == 0x2320);

struct DestinationPacket {
  be_u32 SurfaceInfo;      // +0x00
  be_u32 Color0Info;       // +0x04
  be_u32 DepthInfo;        // +0x08
  be_u32 Color1Info;       // +0x0C
  be_u32 Color2Info;       // +0x10
  be_u32 Color3Info;       // +0x14
  be_u32 CoherDestBase[8]; // +0x18
  be_u32 ScreenScissorTL;  // +0x38
  be_u32 ScreenScissorBR;  // +0x3C
};
static_assert(sizeof(DestinationPacket) == 64);

struct WindowPacket {
  be_u32 WindowOffset;
  be_u32 WindowScissorTL;
  be_u32 WindowScissorBR;
};
static_assert(sizeof(WindowPacket) == 12);

struct ValuesPacket {
  be_u32 MaxVtxIndx;            // +0x00
  be_u32 MinVtxIndx;            // +0x04
  be_u32 IndxOffset;            // +0x08
  be_u32 MultiPrimIbResetIndx;  // +0x0C
  be_u32 ColorMask;             // +0x10
  be_f32 BlendRed;              // +0x14
  be_f32 BlendGreen;            // +0x18
  be_f32 BlendBlue;             // +0x1C
  be_f32 BlendAlpha;            // +0x20
  be_u32 Unused[3];             // +0x24
  be_u32 StencilRefMaskBF;      // +0x30
  be_u32 StencilRefMask;        // +0x34
  be_f32 AlphaRef;              // +0x38
  be_f32 VportXScale;           // +0x3C
  be_f32 VportXOffset;          // +0x40
  be_f32 VportYScale;           // +0x44
  be_f32 VportYOffset;          // +0x48
  be_f32 VportZScale;           // +0x4C
  be_f32 VportZOffset;          // +0x50
};
static_assert(sizeof(ValuesPacket) == 84);

struct ProgramPacket {
  be_u32 ProgramControl;
  be_u32 ContextMisc;
  be_u32 InterpolatorControl;
  be_u32 Wrapping0;
  be_u32 Wrapping1;
};
static_assert(sizeof(ProgramPacket) == 20);

struct ControlPacket {
  be_u32 DepthControl;      // +0x00
  be_u32 BlendControl0;     // +0x04
  be_u32 ColorControl;      // +0x08
  be_u32 HiControl;         // +0x0C
  be_u32 ClipControl;       // +0x10
  be_u32 ModeControl;       // +0x14
  be_u32 VteControl;        // +0x18
  be_u32 Unused;            // +0x1C
  be_u32 EdramModeControl;  // +0x20
  be_u32 BlendControl1;     // +0x24
  be_u32 BlendControl2;     // +0x28
  be_u32 BlendControl3;     // +0x2C
};
static_assert(sizeof(ControlPacket) == 48);

// Public D3DDevice (0x2B00 bytes in N&B's XDK) followed by the CDevice-private
// tail of the 0x5E00-byte allocation Direct3D_CreateDevice makes.
// mua-nx (2026-12-04): this game's device (XDK 2.0.3424) is 0x5000 bytes (Direct3D_CreateDevice 8246C660); ours is
// 0x6000, the tail past 0x5000 holding the Renut fields this XDK has no place for (tools/mua_layout_inventory.py,
// PRIVATE): no game code reads there. The public part, read by hand from InitializeApiState 82473C60 and the KickOff
// checks (docs/mua-device-layout.md): no second predicated mask, the ring words at 0x28, 97 render states, and
// m_Constants and every packet 0x80 earlier than the base's.
// gold (2026-12-08): the Gold Edition's device (XDK 2.0.4929) is 0x5680 bytes (Direct3D_CreateDevice 82484A90,
// li r3,22144), so Renut's tail starts at 0x5680 and still fits the 0x6000 allocation. Its head is the reference
// layout again: the second predicated mask at 0x28 (Resolve 824A2CB8 ld r11,40(r31)), the ring words at 0x30
// (BeginVertices 82674158), 100 render states (InitializeApiState 8248C420: tables at (n+16)*4, (n+116)*4, (n+136)*4,
// (n+236)*4, the loop bound 400). m_Constants and the packets are where the base has them (docs/gold-device-layout.md).
constexpr u32 kDeviceAllocSize = 0x6000;  // mua-nx: 0x5700->0x6000 (the game's 0x5000 plus Renut's tail)
constexpr u32 kDeviceAlignment = 0x80;
constexpr u32 kDevicePrivateTail = 0x5680;  // mua-nx: the first byte past this game's own device  // gold: 0x5000->0x5680 (hand: Direct3D_CreateDevice 82484A90)

struct Device {
  be_u64 m_Pending[5];                // +0x0000  D3DTAGCOLLECTION dirty masks
  be_u64 m_Predicated_PendingMask2;   // +0x0028  gold: the game's own again (the base had none)
  be_u32 m_pRing;                     // +0x0030  gold: 0x28->0x30
  be_u32 m_pRingLimit;                // +0x0034
  be_u32 m_pRingGuarantee;            // +0x0038
  be_u32 m_ReferenceCount;            // +0x003C
  be_u32 m_SetRenderStateCall[100];   // +0x0040  gold: 97 at 0x38 -> 100 at 0x40
  be_u32 m_SetSamplerStateCall[20];   // +0x01D0
  be_u32 m_GetRenderStateCall[100];   // +0x0220
  be_u32 m_GetSamplerStateCall[20];   // +0x03B0  (ends at 0x400: no pad)
  Constants m_Constants;              // +0x0400
  be_f32 m_ClipPlanes[6][4];          // +0x27A0
  DestinationPacket m_DestinationPacket;  // +0x2800
  WindowPacket m_WindowPacket;        // +0x2840
  ValuesPacket m_ValuesPacket;        // +0x284C
  ProgramPacket m_ProgramPacket;      // +0x28A0
  ControlPacket m_ControlPacket;      // +0x28B4
  u8 m_TessellatorPacket[84];         // +0x28E4
  u8 m_MiscPacket[152];               // +0x2938
  u8 m_PointPacket[32];               // +0x29D0
  u8 m_MaxAnisotropy[26];             // +0x29F0
  u8 m_ZFilter[26];                   // +0x2A0A
  u8 pad_2A24[0x2A80 - 0x2A24];       // +0x2A24
  u8 private_[kDeviceAllocSize - 0x2A80];  // +0x2A80  CDevice private state, then Renut's tail from 0x5680 (gold)
};
static_assert(sizeof(Device) == kDeviceAllocSize);
static_assert(offsetof(Device, m_Predicated_PendingMask2) == 0x28);
static_assert(offsetof(Device, m_pRing) == 0x30);
static_assert(offsetof(Device, m_ReferenceCount) == 0x3C);
static_assert(offsetof(Device, m_SetRenderStateCall) == 0x40);
static_assert(offsetof(Device, m_SetSamplerStateCall) == 0x1D0);
static_assert(offsetof(Device, m_GetRenderStateCall) == 0x220);
static_assert(offsetof(Device, m_GetSamplerStateCall) == 0x3B0);
static_assert(offsetof(Device, m_Constants) == 0x400);
static_assert(offsetof(Device, m_ClipPlanes) == 0x27A0);
static_assert(offsetof(Device, m_DestinationPacket) == 0x2800);
static_assert(offsetof(Device, m_WindowPacket) == 0x2840);
static_assert(offsetof(Device, m_ValuesPacket) == 0x284C);
static_assert(offsetof(Device, m_ProgramPacket) == 0x28A0);
static_assert(offsetof(Device, m_ControlPacket) == 0x28B4);
static_assert(offsetof(Device, m_TessellatorPacket) == 0x28E4);
static_assert(offsetof(Device, m_MiscPacket) == 0x2938);
static_assert(offsetof(Device, m_PointPacket) == 0x29D0);
static_assert(offsetof(Device, m_MaxAnisotropy) == 0x29F0);
static_assert(offsetof(Device, m_ZFilter) == 0x2A0A);

// CDevice-private fields Direct3D_CreateDevice initialises (byte offsets into
// the allocation, from its decompilation at 0x82634990).
constexpr u32 kDeviceOffsetCreationThreadId = 10760;  // mua-nx: 10888->10760 (rule)  // GetCurrentThreadId()
constexpr u32 kDeviceOffsetIsTitleProcess = 10764;  // mua-nx: 10892->10764 (rule)  // KeGetCurrentProcessType() == 2
constexpr u32 kDeviceOffsetBehaviorFlags = 22136;  // mua-nx: 22264->20416 (vote)  // Direct3D_CreateDevice arg 4 (katamari-nx: 23980->22264)  // gold: 20416->22136 (hand: Direct3D_CreateDevice 82484A90)

// Bound objects the Set* calls store in the CDevice-private area (guest VAs).
// TU3's CDevice grew by 4 bytes from 0x2AC0 and by 8 from 0x2E30; the fields
// from 0x3390 on are where they were.
constexpr u32 kDeviceOffsetVertexDeclaration = 0x2DA4;  // mua-nx: 0x2E24->0x2D10 (hand)  // SetVertexDeclaration (katamari-nx: 0x2E30->0x2E24)  // gold: 0x2D10->0x2DA4 (hand: SetVertexDeclaration 8248F378)
constexpr u32 kDeviceOffsetIndexBuffer = 0x300C;  // mua-nx: 0x308C->0x2F84 (vote)  // SetIndices (katamari-nx: 0x309C->0x308C)  // gold: 0x2F84->0x300C (zone)
constexpr u32 kDeviceOffsetRenderTargets = 0x3010;  // mua-nx: 0x3090->0x2F88 (vote)  // SetRenderTarget, [4] (katamari-nx: 0x30A0->0x3090)  // gold: 0x2F88->0x3010 (zone)
constexpr u32 kDeviceOffsetDepthStencil = 0x3020;  // mua-nx: 0x30A0->0x2F98 (vote)  // SetDepthStencilSurface (katamari-nx: 0x30B0->0x30A0)  // gold: 0x2F98->0x3020 (zone)
constexpr u32 kDeviceOffsetStreamSources = 0x3024;  // mua-nx: 0x30A4->0x2F9C (zone)  // SetStreamSource, [16] (katamari-nx: 0x30B4->0x30A4)  // gold: 0x2F9C->0x3024 (hand: SetStreamSource 82487220)
constexpr u32 kDeviceOffsetStreamStrides = 0x3068;  // mua-nx: 0x30E8->0x2FE0 (vote)  // SetStreamSource, u8[16], stride / 4 (katamari-nx: 0x30F8->0x30E8)  // gold: 0x2FE0->0x3068 (zone)
constexpr u32 kDeviceOffsetTextures = 0x3078;  // mua-nx: 0x30F8->0x2FF0 (hand)  // SetTexture, [kTextureFetchSlots] (katamari-nx: 0x3108->0x30F8)  // gold: 0x2FF0->0x3078 (hand: SetTexture 8248A0A0)
constexpr u32 kDeviceOffsetPixelShader = 0x310C;  // mua-nx: 0x318C->0x3080 (hand)  // SetPixelShader (katamari-nx: 0x319C->0x318C)  // gold: 0x3080->0x310C (zone)
constexpr u32 kDeviceOffsetVertexShader = 0x3110;  // mua-nx: 0x3190->0x3084 (hand)  // SetVertexShader (katamari-nx: 0x31A0->0x3190)  // gold: 0x3084->0x3110 (zone)
// renut-ultimate (2026-11-14, port 138; blur-nx's #55): CDevice's viewport floats (x, y, width, height), which D3D
// clamps a clear to (katamari-nx: 0x3170->0x3160; blur-nx's XDK: 0x3218). A port at another XDK sets its own.
constexpr u32 kDeviceOffsetViewport = 0x30E0;  // mua-nx: 0x3160->0x3058 (zone)  // gold: 0x3058->0x30E0 (hand: SetViewport 824876F8)
// In m_TessellatorPacket, which holds registers 0x2280 on: VGT_HOS_CNTL
// (tessellation mode in bits 0-1: 0 discrete, 1 continuous, 2 adaptive) and
// the float VGT_HOS_MAX_TESS_LEVEL / VGT_HOS_MIN_TESS_LEVEL.
constexpr u32 kDeviceOffsetTessellationControl = 0x28F8;  // mua-nx: 0x2978->0x28F8 (rule)
constexpr u32 kDeviceOffsetMaxTessellationLevel = 0x28FC;  // mua-nx: 0x297C->0x28FC (rule)
constexpr u32 kDeviceOffsetMinTessellationLevel = 0x2900;  // mua-nx: 0x2980->0x2900 (rule)
// Tile predication mask of the draws that follow, ~0 for none
// (D3DDevice_SetPredication 0x821C9240 and SetCommandBufferPredication).
// Bits 2i and 2i+1 run the commands in tile i's pass of predicated tiling (Z
// and render).
constexpr u32 kDeviceOffsetPredication = 0x311C;  // mua-nx: 0x319C->0x3090 (vote)  // katamari-nx: 0x31AC->0x319C  // gold: 0x3090->0x311C (zone)
// D3DCommandBuffer being recorded (BeginCommandBuffer sets, End clears).
constexpr u32 kDeviceOffsetCommandBuffer = 13364;  // mua-nx: 13492->13140 (hand)  // katamari-nx: 13516->13492  // gold: 13140->13364 (zone)
// The leading part of the device the draw, clear and resolve paths read (up
// to and including kDeviceOffsetPredication); a copy of it stands in for the
// device when a recorded command buffer is replayed.
// gold (2026-12-08): the zone's 0x3124 left a 36-byte last delta chunk (tail 0x2700-0x3124), which TakeLastChunk does
// not take (24, 32 or 40); 0x3128 is the smallest size that keeps Predication + 4 (RunPredicationState) and gives 40.
// The word it adds is PredicationSet (d3d_native.h, 0x3124), which the base's snapshot ended just before: the tile
// runs' compare skips it (command_buffers.cpp kSkipped), so it changes no comparison the base made.
constexpr u32 kDeviceSnapshotSize = 0x3128;  // mua-nx: 0x31A0->0x3098 (kDeviceOffsetPredication + 8: a 24-byte last delta chunk, as TakeLastChunk needs; the extra word is RunPredicationState)  // katamari-nx: 0x31B0->0x31A0  // gold: 0x3098->0x3124 (zone)
static_assert(kDeviceOffsetVertexShader + 4 <= kDeviceSnapshotSize);
static_assert(kDeviceOffsetPredication + 4 <= kDeviceSnapshotSize);
// m_pRing the inline end of BeginVertices / BeginIndexedVertices restores.
constexpr u32 kDeviceOffsetVerticesRingEnd = 0x33F4;  // mua-nx: 0x3474->0x3314 (hand)  // katamari-nx: 0x3484->0x3474  // gold: 0x3314->0x33F4 (zone)
// Swap bookkeeping (D3DDevice_Swap 0x822554F8).
constexpr u32 kDeviceOffsetSwapCount = 0x5680;  // mua-nx: 0x4098->0x5000 (priv)  // katamari-nx: 0x40B0->0x4098  // gold: 0x5000->0x5680 (priv)
constexpr u32 kDeviceOffsetFenceTag = 0x2A1C;  // mua-nx: 0x2A9C->0x2A1C (rule)  // current fence tag
constexpr u32 kDeviceOffsetSwapFenceTag = 0x5684;  // mua-nx: 0x2AB0->0x5004 (priv)  // fence tag at the last Swap  // gold: 0x5004->0x5684 (priv)
constexpr u32 kDeviceOffsetPresentFenceTag = 0x39C4;  // mua-nx: 0x3A44->0x34D0 (vote)  // fence tag of the last presented frame (katamari-nx: 0x3A5C->0x3A44)  // gold: 0x34D0->0x39C4 (zone)
constexpr u32 kDeviceOffsetSwapFlags = 0x2A3D;  // mua-nx: 0x2ABD->0x2A39 (vote)  // gold: 0x2A39->0x2A3D (zone)
constexpr u8 kSwapFlagPending = 0x10;

constexpr u32 kMaxStreams = 16;
constexpr u32 kMaxRenderTargets = 4;

// Stream n's vertex fetch constant is VertexFetch[17 - n] (Xenos index 95 - n).
constexpr u32 StreamFetchIndex(u32 stream) {
  return kVertexFetchConstants - 1 - stream;
}

// Common bits of an index buffer: bit 31 32-bit indices, 29-30 endian mode.
constexpr u32 kIndexBufferCommon32Bit = 0x80000000u;
constexpr u32 IndexBufferEndian(u32 common) {
  return (common >> 29) & 3;
}

// D3DSURFACE after its Resource header (SetSurfaceHeader 0x8263E60C).
struct SurfaceDesc {
  be_u32 SurfaceInfo;  // +0x18 RB_SURFACE_INFO: pitch 0-13, msaa 16-17
  be_u32 ColorInfo;    // +0x1C RB_COLOR_INFO / RB_DEPTH_INFO: EDRAM base, format at 16
  be_u32 HiControl;    // +0x20
  be_u32 Size;         // +0x24 (height - 1) << 3 | (width - 1) << 18
  be_u32 Format;       // +0x28 D3DFORMAT
  be_u32 EdramSize;    // +0x2C bytes (5120 per tile)
};
static_assert(sizeof(SurfaceDesc) == 24);

inline u32 SurfaceWidth(u32 size) {
  return ((size >> 18) & 0x3FFF) + 1;
}
inline u32 SurfaceHeight(u32 size) {
  return ((size >> 3) & 0x7FFF) + 1;
}
// D3DFORMAT low 6 bits of the two depth formats (D24S8, D24FS8).
inline bool IsDepthFormat(u32 d3d_format) {
  const u32 f = d3d_format & 0x3F;
  return f == 22 || f == 23;
}

} // namespace renut::gpu::d3d
