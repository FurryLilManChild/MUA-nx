/**
 * @file    gpu/d3d/hooks/state.cpp
 * @brief   N&B's D3D state calls, hooked with the native ports (d3d_native.h).
 *
 * The render and sampler state setters are the ones N&B's state tables name
 * (D3D::InitializeApiState puts them into every device's dispatch table,
 * which the game's inline SetRenderState / SetSamplerState call through).
 * The rest are D3DDevice_Set* and the CDevice internals that write the ring.
 */
#include "renut_engine/gpu/ssasr_host50.h"  // ssasr-nx (2026-11-26, batch 4)
#include <rex/latched_switch.h>  // port 459
#include <cstring>

#include <rex/hook.h>

#include "renut_engine/gpu/banjo_renut_select.h"
#include <rex/types.h>

#include "renut_engine/gpu/d3d/d3d_native.h"
#include "renut_engine/gpu/guest/guest_memory.h"
#include "renut_engine/gpu/banjo_renut_tuning.h"  // blur-nx (2026-11-10, port 76; its key 213): OcclusionQueriesOn
#include "renut_engine/gpu/log.h"
#include "renut_engine/gpu/render/surfaces.h"  // blur-nx (2026-11-10, port 76; its key 215): NoteSurfaceHeader
#include "renut_engine/gpu/backend/queued.h"  // dmc_devil-nx: FlushDeferredVertices (D3DDevice_EndIndexedVertices_hook)
// Port 395 (Gears-NX): real occlusion queries (renut_occlusion_real)
#include "renut_engine/gpu/backend/backend.h"
#include "renut_engine/gpu/banjo_renut_record.h"  // record::ReportCounter
#include "renut_engine/gpu/backend/render_thread.h"
#include "renut_engine/gpu/backend/video.h"
#include "renut_engine/gpu/guest/command_buffers.h"
#include <atomic>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <plume_render_interface.h>
#if defined(PLUME_DEKO3D)
#include <plume_deko3d.h>
#endif
#include <algorithm>
#include <bit>
#include <chrono>

#include <rex/cvar.h>
#include "renut_engine/gpu/occlusion_count_rule.h"  // port 550 (tested)

// katamari-nx (2026-11-24, the collection screen's columns 2 and 4): the game's viewport and scissor calls as given,
// and what the device holds after each, for a short window.
REXCVAR_DEFINE_INT32(katamari_diag_viewport_log_s, 0, "Katamari/Debug",
                     "Diagnostic: this many seconds after the first SetViewport, log the next "
                     "katamari_diag_viewport_log_count SetViewport / SetScissorRect calls with their arguments and the "
                     "device's viewport and window scissor after each ([vplog]; 0 = off)");
REXCVAR_DEFINE_INT32(katamari_diag_viewport_log_count, 400, "Katamari/Debug",
                     "Diagnostic: how many calls katamari_diag_viewport_log_s logs");
// dmc_devil-nx (527367bb, its D3DDevice_EndVertices_hook; BUGLOG DMC-02): see D3DDevice_EndIndexedVertices_hook.
REXCVAR_DEFINE_BOOL(dmc_end_vertices_flush, true, "Banjo/Enhancements",
                    "dmc_devil-nx: the end of a Begin*Vertices draw (EndIndexedVertices, or XDK 21119's called "
                    "EndVertices, where a port binds the same body) queues the device's deferred draw at once, with "
                    "its vertices and indices as the game has written them, as an ordinary draw is queued at its call "
                    "(on the 360 the inline data is complete in the ring at End). Exact: the device's next hook "
                    "copied the same bytes. "
                    "Inert until a port binds the hook. false: the ring pointer restored only, as before")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

using namespace renut::gpu;

namespace {

// Whether this call is in katamari_diag_viewport_log_s's window (game thread only): from that second for 15 s, calls
// that pass 'wanted' (the full-screen ones are thousands a frame), at most katamari_diag_viewport_log_count.
bool ViewportLogOn(bool wanted = true) {
  static const int32_t at = REXCVAR_GET(katamari_diag_viewport_log_s);
  if (at <= 0) [[likely]]
    return false;
  static const auto start = std::chrono::steady_clock::now();
  static int32_t left = REXCVAR_GET(katamari_diag_viewport_log_count);
  const auto since = std::chrono::steady_clock::now() - start;
  if (!wanted || left <= 0 || since < std::chrono::seconds(at) || since > std::chrono::seconds(at + 15))
    return false;
  --left;
  return true;
}

void ViewportLogAfter(const char *what, u32 device) {
  const native::Device d = native::DeviceAt(device);
  if (!d)
    return;
  const auto f = [&](u32 o) { return std::bit_cast<float>(d.W(o)); };
  const u32 tl = d.W(native::off::WindowScissorTL), br = d.W(native::off::WindowScissorBR);
  RGPU_INFO("[vplog]   after {}: viewport {} {} {} {} | scissor rect {} {} {} {} test {} | window {},{} - {},{} | "
            "vport x {} + {} y {} + {}",
            what, f(0x30E0), f(0x30E4), f(0x30E8), f(0x30EC), i32(d.W(0x30FC)), i32(d.W(0x3100)), i32(d.W(0x3104)),  // mua-nx: 0x3160->0x3058 (kDeviceOffsetViewport), 0x317C->0x3070 (hand), 0x3180->0x3074 (vote), 0x3184->0x3078  // gold: 0x3058->0x30E0 (hand: SetViewport 824876F8), 0x3070->0x30FC (hand: SetScissorRect 82487120), 0x3074->0x3100 (zone), 0x3078->0x3104 (zone)
            i32(d.W(0x3104)), d.W(0x2DC8), tl & 0x7FFF, (tl >> 16) & 0x7FFF, br & 0x7FFF, (br >> 16) & 0x7FFF,  // mua-nx: 0x3188->0x3078 (vote), 0x2E48->0x2D40 (vote)  // gold: 0x3078->0x3104 (zone), 0x2D40->0x2DC8 (zone)
            f(0x2908), f(0x290C), f(0x2910), f(0x2914));
}

template <u32 State>
void SetRenderStateHook(u32 device, u32 value) {
  // ssasr-nx (2026-11-26, batch 4 #11): the state's function at compile time; pgr4-nx (A/B 610): the item from the
  // setter line
  const native::SetterHot &h = native::g_setter_hot;
  if (h.on ? h.fixed_states : ::ssasr::host50::On(11)) {
    native::SetRenderStateFixed<State>(native::DeviceAt(device), value);
    return;
  }
  native::SetRenderState(native::DeviceAt(device), State, value);
}

template <u32 State>
void SetSamplerStateHook(u32 device, u32 sampler, u32 value) {
  const native::SetterHot &h = native::g_setter_hot;  // pgr4-nx (A/B 610)
  if (h.on ? h.fixed_samplers : ::ssasr::host50::On(10)) {  // ssasr-nx (2026-11-26, batch 4 #10)
    native::SetSamplerStateFixed<State>(native::DeviceAt(device), sampler, value);
    return;
  }
  native::SetSamplerState(native::DeviceAt(device), sampler, State, value);
}

template <u32 State>
u32 GetRenderStateHook(u32 device) {
  return native::GetRenderState(native::DeviceAt(device), State);
}

template <u32 State>
u32 GetSamplerStateHook(u32 device, u32 sampler) {
  return native::GetSamplerState(native::DeviceAt(device), sampler, State);
}

// The device's AddRef of a resource it hands out (D3DResource_AddRef,
// resource.cpp).
u32 AddRefResource(u32 resource) {
  return native::AddRefResource(resource);
}

// D3DSurface *GetRenderTarget(D3DDevice*, DWORD Index) [0x82636ED0]
u32 D3DDevice_GetRenderTarget_hook(u32 device, u32 index) {
  const native::Device d = native::DeviceAt(device);
  const u32 surface = d && index < 4 ? d.W(native::off::RenderTargets + index * 4) : 0;
  if (surface)
    AddRefResource(surface);
  return surface;
}

// D3DSurface *GetDepthStencilSurface(D3DDevice*) [0x82636F10]
u32 D3DDevice_GetDepthStencilSurface_hook(u32 device) {
  const native::Device d = native::DeviceAt(device);
  const u32 surface = d ? d.W(native::off::DepthStencil) : 0;
  if (surface)
    AddRefResource(surface);
  return surface;
}

// D3DVertexBuffer *GetStreamSource(D3DDevice*, UINT StreamNumber,
//     UINT *pOffsetInBytes, UINT *pStride) [0x82636E40]: the offset is the
// stream's fetch constant address less the buffer's.
u32 D3DDevice_GetStreamSource_hook(u32 device, u32 stream, mapped_u32 offset, mapped_u32 stride) {
  const native::Device d = native::DeviceAt(device);
  if (!d || stream >= 16)
    return 0;
  const u32 buffer = d.W(native::off::StreamSources + stream * 4);
  u32 bytes = 0;
  if (buffer) {
    const u32 fetch = d.W(native::off::TextureFetch + (95 - stream) * 8);
    bytes = fetch - native::GpuAddress(GuestPtr<const be_u32>(buffer)[6]);
    AddRefResource(buffer);
  }
  if (offset)
    *offset = bytes;
  if (stride)
    *stride = u32(d.B(native::off::StreamStrides + stream)) << 2;
  return buffer;
}

// void D3DDevice_GetViewport(D3DDevice*, D3DVIEWPORT9*) [0x82244B18]
void D3DDevice_GetViewport_hook(u32 device, mapped_u32 viewport) {
  const native::Device d = native::DeviceAt(device);
  if (!d || !viewport)
    return;
  for (u32 i = 0; i < 4; ++i)  // fctidz, the low word
    viewport[i] = u32(native::TruncateToI64(d.F(d3d::kDeviceOffsetViewport + i * 4)));  // dmc_devil-nx: d3d.h's (katamari-nx: 0x3170->0x3160)
  viewport[4] = d.W(d3d::kDeviceOffsetViewport + 16);  // min z, 0x3170 (katamari-nx: 0x3180->0x3170)
  viewport[5] = d.W(d3d::kDeviceOffsetViewport + 20);  // max z, 0x3174 (katamari-nx: 0x3184->0x3174)
}

// void D3DDevice_SetClipPlane(D3DDevice*, DWORD Index, const float *pPlane) [0x826370E8]
void D3DDevice_SetClipPlane_hook(u32 device, u32 index, mapped_u32 plane) {
  native::Device d = native::DeviceAt(device);
  if (!d || !plane || index >= 6)
    return;
  for (u32 i = 0; i < 4; ++i)
    d.SetW(0x27A0 + index * 16 + i * 4, plane[i]);  // mua-nx: 0x2820->0x27A0 (rule)
  d.Dirty(4, u64(1) << (54 - index));
}

// void D3DDevice_SetVertexFetchConstant(D3DDevice*, UINT VertexFetchRegister,
//     D3DVertexBuffer*, UINT Offset) [0x82637138]: a vertex fetch slot of the
// 3 in a fetch constant, made a vertex fetch constant first.
void D3DDevice_SetVertexFetchConstant_hook(u32 device, u32 reg, u32 vertex_buffer, u32 offset) {
  native::Device d = native::DeviceAt(device);
  const auto *vb = vertex_buffer ? GuestPtr<const be_u32>(vertex_buffer) : nullptr;
  if (!d || !vb || reg > 0x5F)
    return;
  const u32 slot = (0x5F - reg) / 3;
  const u32 part = (0x5F - reg) - slot * 3;
  const u32 constant = native::off::TextureFetch + slot * 24;
  const u32 type = d.W(constant) & 3;
  if (type == 0 || type == 2)
    std::memset(d.bytes + constant, 0, 24);
  d.TouchRange(constant, 24);  // banjo-nx (2026-10-26, banjo_renut_tags)
  d.SetW(constant, native::Insert(d.W(constant), 1, 0, 2));
  d.Dirty(3, u64(1) << (31 - slot));
  d.SetW(constant + part * 8, native::GpuAddress(u32(vb[6]) + offset));
  d.SetW(constant + part * 8 + 4, native::Insert(u32(vb[7]) - offset, 1, 28, 2));
}

// The boolean and integer shader constants (D3DDevice_Set{Vertex,Pixel}
// ShaderConstant{B,I}): bits from 0x2780 (vertex) / 0x2790 (pixel), a word
// of x, y, z bytes each from 0x27A0 / 0x27E0.
void SetShaderConstantsB(u32 device, u32 base, u32 start, mapped_u32 data, u32 count) {
  native::Device d = native::DeviceAt(device);
  if (!d || !data)
    return;
  // pgr4-nx (2026-12-10, the main game thread's host code): each word's bits gathered and set once (SetW's
  // compare-on-set and mark once a word, not once a bool). The same words, the same marks.
  for (u32 i = 0; i < count;) {
    const u32 first = start & 31;
    const u32 n = std::min<u32>(32 - first, count - i);
    u32 mask = 0, bits = 0;
    for (u32 k = 0; k < n; ++k) {
      mask |= 1u << (first + k);
      bits |= (u32(data[i + k]) & 1) << (first + k);
    }
    const u32 word = base + (start >> 5) * 4;
    d.SetW(word, (d.W(word) & ~mask) | bits);
    i += n;
    start += n;
  }
  d.Dirty(4, u64(1) << 56);
}

void SetShaderConstantsI(u32 device, u32 base, u32 start, mapped_u32 data, u32 count) {
  native::Device d = native::DeviceAt(device);
  if (!d || !data)
    return;
  for (u32 i = 0; i < count; ++i) {
    const u32 x = u32(data[i * 4]) & 0xFF, y = u32(data[i * 4 + 1]) & 0xFF;
    const u32 z = u32(data[i * 4 + 2]) & 0xFF;
    d.SetW(base + (start + i) * 4, (z << 16) | (y << 8) | x);
  }
  d.Dirty(4, u64(1) << 56);
}

// void D3DDevice_SetVertexShaderConstantB(D3DDevice*, UINT StartRegister,
//     const BOOL*, UINT BoolCount) [0x821F0B40], and the others alike.
void D3DDevice_SetVertexShaderConstantB_hook(u32 device, u32 start, mapped_u32 data, u32 count) {
  SetShaderConstantsB(device, 0x2700, start, data, count);  // mua-nx: 0x2780->0x2700 (m_Constants at 0x400)
}
void D3DDevice_SetPixelShaderConstantB_hook(u32 device, u32 start, mapped_u32 data, u32 count) {
  SetShaderConstantsB(device, 0x2710, start, data, count);  // mua-nx: 0x2790->0x2710
}
void D3DDevice_SetVertexShaderConstantI_hook(u32 device, u32 start, mapped_u32 data, u32 count) {
  SetShaderConstantsI(device, 0x2720, start, data, count);  // mua-nx: 0x27A0->0x2720
}
void D3DDevice_SetPixelShaderConstantI_hook(u32 device, u32 start, mapped_u32 data, u32 count) {
  SetShaderConstantsI(device, 0x2760, start, data, count);  // mua-nx: 0x27E0->0x2760
}

// void D3DDevice_EndIndexedVertices(D3DDevice*) [0x8263ED90]: the inline end
// of BeginIndexedVertices, back to the ring pointer it saved.
// dmc_devil-nx (527367bb): XDK 21119 ends both Begin*Vertices forms with a called D3DDevice_EndVertices (DmC's
// sub_8253A390, "D3DDevice_EndVertices / EndIndexedVertices"); a port at such an XDK binds this body there:
//   BANJO_RENUT_HOOK(sub_<its address>, D3DDevice_EndIndexedVertices_hook);
// The saved ring pointer is d3d.h's kDeviceOffsetVerticesRingEnd (0x3474 here, the literal before), the one
// BeginVertices / BeginIndexedVertices store, so a port's remap of d3d.h moves both.
void D3DDevice_EndIndexedVertices_hook(u32 device) {
  native::Device d = native::DeviceAt(device);
  if (d)
    d.SetW(native::off::Ring, d.W(d3d::kDeviceOffsetVerticesRingEnd));  // katamari-nx: 0x3484->0x3474
  // dmc_devil-nx (dmc_end_vertices_flush): the draw's data is complete here; queued now rather than at the device's
  // next hook (the same bytes: the game writes a Begin*Vertices draw's data only between Begin and End).
  static std::atomic<int8_t> flush_latch{0};  // port 459: latched without a guard
  const bool flush = ::rex::LatchedFlag(flush_latch, [&] { return bool(REXCVAR_GET(dmc_end_vertices_flush)); });
  if (flush && d)
    FlushDeferredVertices(device);
}

// void D3DDevice_SetTexture(D3DDevice*, DWORD Sampler, D3DBaseTexture*,
//     UINT64 PendingMask3) [0x821FE558]; the mask is the sampler's fetch
// constant bit, which the port derives from Sampler.
void D3DDevice_SetTexture_hook(u32 device, u32 sampler, u32 texture) {
  namespace h50 = ::ssasr::host50;
  if (h50::CensusOn()) [[unlikely]] {  // ssasr-nx (2026-11-26, batch 4 #50, #8): its time, and whether it changed anything
    const native::Device d = native::DeviceAt(device);
    const uint64_t before = d ? native::g_touch[d.slot].chunks : 0;
    if (d)
      native::g_touch[d.slot].chunks = 0;
    const uint64_t t0 = h50::Ticks();
    native::SetTexture(d, sampler, texture);
    h50::Add(h50::kTextureTicks, h50::Ticks() - t0);
    h50::Add(h50::kTextureCalls);
    if (d) {
      if (!native::g_touch[d.slot].chunks)
        h50::Add(h50::kTextureSame);
      native::g_touch[d.slot].chunks |= before;
    }
    return;
  }
  native::SetTexture(native::DeviceAt(device), sampler, texture);
}

// void D3DDevice_SetStreamSource(D3DDevice*, UINT StreamNumber, D3DVertexBuffer*,
//     UINT OffsetInBytes, UINT Stride, UINT64 PendingMask3) [0x821F9438]
void D3DDevice_SetStreamSource_hook(u32 device, u32 stream, u32 vertex_buffer, u32 offset,
                                    u32 stride) {
  namespace h50 = ::ssasr::host50;
  if (h50::CensusOn()) [[unlikely]] {  // ssasr-nx (2026-11-26, batch 4 #50, #12)
    const native::Device d = native::DeviceAt(device);
    const uint64_t before = d ? native::g_touch[d.slot].chunks : 0;
    if (d)
      native::g_touch[d.slot].chunks = 0;
    const uint64_t t0 = h50::Ticks();
    native::SetStreamSource(d, stream, vertex_buffer, offset, stride);
    h50::Add(h50::kStreamTicks, h50::Ticks() - t0);
    h50::Add(h50::kStreamCalls);
    if (d) {
      if (!native::g_touch[d.slot].chunks)
        h50::Add(h50::kStreamSame);
      native::g_touch[d.slot].chunks |= before;
    }
    return;
  }
  native::SetStreamSource(native::DeviceAt(device), stream, vertex_buffer, offset, stride);
}

// void D3DDevice_SetIndices(D3DDevice*, D3DIndexBuffer*) [0x821DE438]
void D3DDevice_SetIndices_hook(u32 device, u32 index_buffer) {
  native::SetIndices(native::DeviceAt(device), index_buffer);
}

// void D3DDevice_SetVertexDeclaration(D3DDevice*, D3DVertexDeclaration*) [0x821D5060]
void D3DDevice_SetVertexDeclaration_hook(u32 device, u32 declaration) {
  native::SetVertexDeclaration(native::DeviceAt(device), declaration);
}

// void D3DDevice_SetViewport(D3DDevice*, const D3DVIEWPORT9*) [0x821F2090]
void D3DDevice_SetViewport_hook(u32 device, u32 viewport) {
  static std::atomic<int8_t> vplog_latch{0};  // port 459: latched without a guard
  const bool vplog = ::rex::LatchedFlag(vplog_latch, [&] { return bool(REXCVAR_GET(katamari_diag_viewport_log_s) > 0); });
  const auto *v = vplog ? GuestPtr<const be_u32>(viewport) : nullptr;
  if (v && ViewportLogOn(u32(v[2]) <= 300 || u32(v[3]) <= 300)) [[unlikely]] {
      RGPU_INFO("[vplog] SetViewport(struct {:08X}): {} {} {} {} z {} {}", viewport, u32(v[0]), u32(v[1]), u32(v[2]),
                u32(v[3]), std::bit_cast<float>(u32(v[4])), std::bit_cast<float>(u32(v[5])));
    native::SetViewport(native::DeviceAt(device), viewport);
    ViewportLogAfter("SetViewport", device);
    return;
  }
  native::SetViewport(native::DeviceAt(device), viewport);
}

// void D3D::SetViewport(D3DDevice*, float X, float Y, float Width, float Height,
//     float MinZ, float MaxZ) [0x821F2110]
void D3D_SetViewport_hook(u32 device, float x, float y, float width, float height, float min_z,
                          float max_z) {
  static std::atomic<int8_t> vplog_latch{0};  // port 459: latched without a guard
  const bool vplog = ::rex::LatchedFlag(vplog_latch, [&] { return bool(REXCVAR_GET(katamari_diag_viewport_log_s) > 0); });
  if (vplog && ViewportLogOn(width <= 300.0f || height <= 300.0f)) [[unlikely]] {
    RGPU_INFO("[vplog] D3D::SetViewport(floats): {} {} {} {} z {} {}", x, y, width, height, min_z, max_z);
    native::SetViewport(native::DeviceAt(device), x, y, width, height, min_z, max_z);
    ViewportLogAfter("D3D::SetViewport", device);
    return;
  }
  native::SetViewport(native::DeviceAt(device), x, y, width, height, min_z, max_z);
}

// void D3DDevice_SetScissorRect(D3DDevice*, const RECT*) [0x821F2368]
void D3DDevice_SetScissorRect_hook(u32 device, mapped_u32 rect) {
  if (!rect)
    return;
  static std::atomic<int8_t> vplog_latch{0};  // port 459: latched without a guard
  const bool vplog = ::rex::LatchedFlag(vplog_latch, [&] { return bool(REXCVAR_GET(katamari_diag_viewport_log_s) > 0); });
  const bool log = vplog && ViewportLogOn(!(u32(rect[0]) == 0 && u32(rect[1]) == 0 &&
                                            ((u32(rect[2]) == 65535 && u32(rect[3]) == 65535) ||
                                             (u32(rect[2]) == 1280 && u32(rect[3]) == 720))));
  if (log) [[unlikely]]
    RGPU_INFO("[vplog] SetScissorRect: {} {} {} {}", i32(u32(rect[0])), i32(u32(rect[1])), i32(u32(rect[2])),
              i32(u32(rect[3])));
  native::SetScissorRect(native::DeviceAt(device), i32(u32(rect[0])), i32(u32(rect[1])),
                         i32(u32(rect[2])), i32(u32(rect[3])));
  if (log) [[unlikely]]
    ViewportLogAfter("SetScissorRect", device);
}

// void D3D::SetSurfaceClip(CDevice*, int, int, int, int) [0x821F2460]: the
// window scissor and per-tile clip packets, nothing else.
void D3D_SetSurfaceClip_hook(u32 /*device*/, u32, u32, u32, u32) {}

// void D3DDevice_SetRenderTarget(D3DDevice*, DWORD Index, D3DSurface*) [0x82248BD0]
void D3DDevice_SetRenderTarget_hook(u32 device, u32 index, u32 surface) {
  NoteSurfaceHeader(surface);  // blur-nx (2026-11-10, port 76; its key 215: blur_renut_stack_surface_headers)
  native::SetRenderTarget(native::DeviceAt(device), index, surface);
}

// void D3DDevice_SetDepthStencilSurface(D3DDevice*, D3DSurface*) [0x82248FB0]
void D3DDevice_SetDepthStencilSurface_hook(u32 device, u32 surface) {
  NoteSurfaceHeader(surface);  // blur-nx (2026-11-10, port 76; its key 215: blur_renut_stack_surface_headers)
  native::SetDepthStencilSurface(native::DeviceAt(device), surface);
}

// void D3D::SetSurfaceInfo(CDevice*, D3DSurface*) [0x82248F20]
void D3D_SetSurfaceInfo_hook(u32 device, u32 surface) {
  native::SetSurfaceInfo(native::DeviceAt(device), surface);
}

// void D3DDevice_SetPredication(D3DDevice*, DWORD PredicationMask) [0x821F9A48]
void D3DDevice_SetPredication_hook(u32 device, u32 mask) {
  native::SetPredication(native::DeviceAt(device), mask);
}

// void D3DDevice_SetCommandBufferPredication(D3DDevice*, DWORD TilePredication,
//     DWORD RunPredication) [0x826411C0]
void D3DDevice_SetCommandBufferPredication_hook(u32 device, u32 tile_predication,
                                                u32 run_predication) {
  native::SetCommandBufferPredication(native::DeviceAt(device), tile_predication,
                                      run_predication);
}

// void D3DDevice_SetShaderGPRAllocation(D3DDevice*, DWORD Flags,
//     DWORD VertexShaderCount, DWORD PixelShaderCount) [0x821EFD38]
void D3DDevice_SetShaderGPRAllocation_hook(u32 device, u32 flags, u32 vertex_count,
                                           u32 pixel_count) {
  native::SetShaderGPRAllocation(native::DeviceAt(device), flags, vertex_count, pixel_count);
}

// void D3D::CleanupGprAllocationSetup(CDevice*) [0x82637208]
void D3D_CleanupGprAllocationSetup_hook(u32 device) {
  native::CleanupGprAllocationSetup(native::DeviceAt(device));
}

// void D3DDevice_SetScreenExtentQueryMode(D3DDevice*, D3DSCREENEXTENTQUERYMODE)
// [0x826414C0]
void D3DDevice_SetScreenExtentQueryMode_hook(u32 device, u32 mode) {
  native::SetScreenExtentQueryMode(native::DeviceAt(device), mode);
}

// void D3DDevice_UnsetAll(D3DDevice*) [0x82634C10]
void D3DDevice_UnsetAll_hook(u32 device) {
  native::UnsetAll(native::DeviceAt(device));
}

// void D3D::ResetAllState(CDevice*, BOOL) [0x82255C98]
void D3D_ResetAllState_hook(u32 device, u32 /*skip_packets*/) {
  native::ResetAllState(native::DeviceAt(device));
}

// void D3D::InvalidateConstants(D3DDevice*) [0x82634B90]
void D3D_InvalidateConstants_hook(u32 device) {
  native::InvalidateConstants(native::DeviceAt(device));
}

// void D3DDevice_BlockUntilIdle(D3DDevice*) [0x82640010] (IDA: the second
// D3D::InvalidateConstants): waits for the device's current fence (N&B calls
// it before releasing a device).
void D3DDevice_BlockUntilIdle_hook(u32 device) {
  native::InvalidateConstantsAndWait(native::DeviceAt(device));
}

} // namespace

// blur-nx (2026-11-10/11, port 76; its key 213: blur_renut_occlusion_queries): D3DQuery_GetData's answer. Renut runs no
// GPU packets, so the counts an occlusion query waits for never come: under Renut, Issue(END) leaves the sample blocks
// as they were (zeros, then whatever the memory held) and GetData said "not ready" to every query for ever, so whatever
// a game hides by a query was never drawn (Blur's light glows, the tail lights' red glow). AnswerOcclusionQuery, called
// before the game's own GetData runs, writes into every block of an issued occlusion query what the reference's GPU
// writes at the ZPASS event (the SDK's command_processor.cpp, ExecutePacketType3_EVENT_WRITE_ZPD): the block zeroed,
// Total_A and ZPass_A = 1000 samples passed (little-endian, as the GPU writes them), and clears the issue's fence word,
// which GetData compares with the GPU's read pointer: the counts are in.
// The query object as XDK 2.0.11164's GetData reads it (blur-nx, sub_8224CD70; D3DQuery_Issue is sub_8224CAE8, the two
// functions holding the 0xFFFFFEED sentinel): type 9 (occlusion) at +4, issued (bit 0x40) in the byte at +20, the fence
// at +24, up to 30 sample-block pointers from +28 and their number at +148, 64-byte blocks (END counts at +0, BEGIN at
// +32). A game at another XDK checks its own GetData against this before it registers it.
// Not hooked in the base: Beautiful Katamari's XDK 2.0.5632 image links no D3DQuery_Issue / GetData (no instruction or
// data word of it holds 0xFFFFFEED). A game whose image has GetData adds RENUT_D3DQUERY_GETDATA_HOOK(sub_<address>) to
// the hook list below (or calls AnswerOcclusionQuery from a GetData hook of its own), and runs post-codegen again
// (tools/post_codegen.py: direct_calls.py --redo) so GetData's callers go through the hooked entry.
namespace renut::gpu::native {
namespace {
constexpr u32 kQueryFakeSamples = 1000;  // the SDK's query_occlusion_fake_sample_count
u32 QueryBe(const u8 *p) { return u32(p[0]) << 24 | u32(p[1]) << 16 | u32(p[2]) << 8 | u32(p[3]); }
void QueryLe(u8 *p, u32 v) {
  p[0] = u8(v);
  p[1] = u8(v >> 8);
  p[2] = u8(v >> 16);
  p[3] = u8(v >> 24);
}
}  // namespace

// blur-nx (2026-11-11, port 76; its key 213): a query block's physical address as the game's GetData forms it from a
// pointer at query +28: (p & 0x1FFFFFFF) + (((p >> 20) + 0x200) & 0x1000), read through the 0xC0000000 mapping. A
// pointer in the 0xE0000000 range (Blur's blocks: E6D8DFC0) is a page further on (the console's 4 KB offset of that
// range). Answers written at the pointer's own page were never read: GetData read the sentinel there and said not ready.
u32 QueryBlockPhysical(u32 p) { return (p & 0x1FFFFFFFu) + ((((p >> 20) + 0x200u) & 0x1000u)); }

// Port 395 (Gears-NX, StevensND/Gears-NX 1.0.0, 2026-11-20; renut_occlusion_real, off): real occlusion queries. A game
// that culls by occlusion queries (Gears' UE3 culls nearly everything it draws by them) read "1000 samples passed" for
// every one, so nothing behind a wall was ever culled. With this on (deko3d), the game's D3DQuery_Issue (a port's
// RENUT_D3DQUERY_ISSUE_HOOK) puts a samples-passed report of the GPU (DkCounter_SamplesPassed) into the render
// thread's stream at BEGIN and END, in order with the draws, into a ring of report pairs; AnswerOcclusionQuery (the
// port's RENUT_D3DQUERY_GETDATA_HOOK, blur_renut_occlusion_queries on) answers END minus BEGIN once the GPU has written
// both (each report's timestamp word, zeroed when its pair is handed out, no longer 0), and 1000 until then, as before:
// never a wait (UE3 spins on GetData until it is ready, so a query the GPU has not run yet reads visible instead of
// stalling the game on the GPU). Gears' console: 442,000 -> 317,000-335,000 draws a 10 s, GPU 28.5 -> 24.1 ms, render
// thread 23.2 -> 16.4 ms, 23 -> 26-27 fps; a picture change only in that culled primitives are not drawn, as on the 360.
// The query object's layout (the type at +4, the issued state, the fence, the blocks and their count) is the XDK's:
// this file's is Blur's XDK; Gears' 2.0.3529 had to change AnswerOcclusionQuery's offsets (its docs/gears-notes.md).
REXCVAR_DEFINE_BOOL(renut_occlusion_real, false, "Banjo/Renut",
                    "deko3d, with blur_renut_occlusion_queries and a port's D3DQuery_Issue and GetData hooks: occlusion "
                    "queries answered with the GPU's real count of samples passed when it is in by the time the game "
                    "asks (visible until then): primitives behind walls culled as on the 360 (Gears-NX: 23 -> 26-27 "
                    "fps). false: every query reads 1000 samples passed, as before")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

namespace {
constexpr u32 kOcclusionPairs = 4096;  // ~100 queries a frame: a pair is handed out again ~40 frames later
// Port 550 (fnxf_xiii-2, renut_edram_stencil): report pairs of the renderer's own draws inside an open query, after the
// query pairs in the same pool (OcclusionExcludeBeginLocked); a query pair keeps up to kExclusionsPerPair of them.
constexpr u32 kExcludePairs = 64, kExclusionsPerPair = 4;
std::unique_ptr<plume::RenderQueryPool> g_occlusion_pool;           // render thread
std::atomic<const volatile uint64_t *> g_occlusion_words{nullptr};  // its memory (CPU uncached), 2 words a report
std::atomic<bool> g_occlusion_pool_asked{false};
std::mutex g_occlusion_mutex;
struct OcclusionPair {
  u32 pair = 0;
  bool ended = false;
  // pgr3-nx (2026-12-01, OcclusionLatest): the ended pairs this query object had before, newest first. A game that
  // issues the same query every frame and reads it before issuing it again (PGR3's sun glare) would never find its
  // newest pair in: under Renut the render thread and the GPU run a frame or two behind the game.
  u32 older[3] = {};
  u32 older_count = 0;
  uint64_t begun_ns = 0;  // pgr3-nx: when the newest pair's BEGIN was issued (steady clock), for OcclusionLatest
};
std::unordered_map<u32, OcclusionPair> g_occlusion_queries;  // by query object; g_occlusion_mutex
u32 g_occlusion_next = 0;
std::atomic<uint64_t> g_occlusion_counts[4];  // answered with a count above 0, with 0, not in yet, without a pair
// pgr3-nx (2026-12-01): host samples per guest sample of each pair's draws (the render thread's
// g_occlusion_draw_ratio at its END; 0: no draw between, taken as 1).
std::atomic<float> g_occlusion_ratio[kOcclusionPairs];
// Port 550: each query pair's exclusions (the renderer's own draws while it was open: indices into the exclusion pairs);
// g_occlusion_mutex. Render thread: the open pair and the next exclusion pair.
struct OcclusionExclusions {
  u32 slot[kExclusionsPerPair] = {};
  u32 count = 0;
};
OcclusionExclusions g_occlusion_excl[kOcclusionPairs];
u32 g_occlusion_open_pair = UINT32_MAX;
u32 g_occlusion_excl_next = 0;
int32_t g_occlusion_excl_pending = -1;  // the exclusion pair begun and not ended (-1: none)
}  // namespace
bool g_occlusion_query_open = false;  // render thread: between a BEGIN and its END (draw.cpp keeps such draws)
float g_occlusion_draw_ratio = 0.0f;  // render thread: render/draw.cpp's BindTargets, inside a query (pgr3-nx)

bool RealOcclusionOn() {
#if defined(PLUME_DEKO3D)
  static const bool on = REXCVAR_GET(renut_occlusion_real) && IsDeko3D() && banjo::renut_gpu::OcclusionQueriesOn();
  return on;
#else
  return false;
#endif
}

namespace {
void OcclusionReportLocked(u32 index) {
#if defined(PLUME_DEKO3D)
  VideoState &s = State();
  // Through the record wrapper: with the deko3d command stage (port 251) the list is the stage's proxy (plume's own call
  // on it aborted deko3d at the first query in Gears-NX).
  if (s.command_list && g_occlusion_pool)
    banjo::renut_gpu::record::ReportCounter(s.command_list, g_occlusion_pool.get(), index, 2);  // DkCounter_SamplesPassed
#else
  (void)index;
#endif
}
}  // namespace

// D3DQuery_Issue(query, flags), on the game's thread, after the game's own: BEGIN (flags bit 2) hands the query a pair
// and queues its first report, END (bit 1) its second; the draws between went into the stream in between (the deferred
// Begin*Vertices ones are flushed first).
void NoteOcclusionIssue(u32 query, u32 flags) {
  if (!RealOcclusionOn())
    return;
  const u8 *q = GuestPtr<u8>(query);
  if (!q || QueryBe(q + 4) != 9 || !(flags & 3))
    return;
  const u32 device_va = QueryBe(q);
  if (IsRecordingCommandBuffer(device_va))
    return;
  const volatile uint64_t *words = g_occlusion_words.load(std::memory_order_acquire);
  if (!words) {
    if (!g_occlusion_pool_asked.exchange(true)) {
      render_thread::Queue([] {
        VideoState &s = State();
        g_occlusion_pool = s.device ? s.device->createQueryPool((kOcclusionPairs + kExcludePairs) * 2) : nullptr;
#if defined(PLUME_DEKO3D)
        if (g_occlusion_pool)
          g_occlusion_words.store(plume::Deko3DQueryPoolWords(g_occlusion_pool.get()), std::memory_order_release);
#endif
        RGPU_INFO("[renut] occlusion queries: a ring of {} report pairs {} (renut_occlusion_real)", kOcclusionPairs,
                  g_occlusion_pool ? "made" : "NOT made");
      });
    }
    return;
  }
  FlushDeferredVertices(device_va);
  u32 index;
  {
    std::lock_guard lock(g_occlusion_mutex);
    if (flags & 2) {  // BEGIN
      const u32 pair = g_occlusion_next++ % kOcclusionPairs;
      auto *w = const_cast<uint64_t *>(words) + size_t(pair) * 4;  // both reports' value and timestamp words
      w[0] = w[1] = w[2] = w[3] = 0;
      OcclusionPair next{pair, false};
      next.begun_ns = uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(
                                   std::chrono::steady_clock::now().time_since_epoch()).count());
      // pgr3-nx (2026-12-01): the query's earlier pairs kept, newest first (OcclusionLatest); OcclusionSamples (Gears)
      // reads only the newest, as before.
      if (const auto it = g_occlusion_queries.find(query); it != g_occlusion_queries.end()) {
        const OcclusionPair &was = it->second;
        if (was.ended)
          next.older[next.older_count++] = was.pair;
        for (u32 i = 0; i < was.older_count && next.older_count < 3; ++i)
          next.older[next.older_count++] = was.older[i];
      }
      g_occlusion_queries[query] = next;
      g_occlusion_excl[pair].count = 0;  // port 550: the pair's exclusions start again
      index = pair * 2;
    } else {  // END
      const auto it = g_occlusion_queries.find(query);
      if (it == g_occlusion_queries.end() || it->second.ended)
        return;
      it->second.ended = true;
      index = it->second.pair * 2 + 1;
    }
  }
  const bool begin = (flags & 2) != 0;
  render_thread::Queue([index, begin] {
    OcclusionReportLocked(index);
    // pgr3-nx (2026-12-01): the units of the pair's count, from the targets its draws went to (BindTargets).
    if (begin)
      g_occlusion_draw_ratio = 0.0f;
    else
      g_occlusion_ratio[index / 2].store(g_occlusion_draw_ratio, std::memory_order_release);
    g_occlusion_query_open = begin;
    g_occlusion_open_pair = begin ? index / 2 : UINT32_MAX;  // port 550: the pair the renderer's own draws are taken off
  });
}

// Port 550 (fnxf_xiii-2, renut_edram_stencil; gpu/occlusion_count_rule.h): the renderer's own samples inside a query
// pair (its exclusions' report pairs); false while any of them is not written yet.
bool PairOwnSamples(u32 pair, const volatile uint64_t *words, uint64_t &own) {
  own = 0;
  OcclusionExclusions excl;
  {
    std::lock_guard lock(g_occlusion_mutex);
    excl = g_occlusion_excl[pair % kOcclusionPairs];
  }
  for (u32 i = 0; i < excl.count && i < kExclusionsPerPair; ++i) {
    const volatile uint64_t *w = words + size_t(kOcclusionPairs + excl.slot[i] % kExcludePairs) * 4;
    if (!w[1] || !w[3])
      return false;
    own += OcclusionOwnSamples(w[0], w[2]);
  }
  return true;
}

// Port 550 (renut_edram_stencil, render/draw.cpp EdramStencilFromColourLocked): render thread, State().mutex held. The
// renderer's own draws between these two, while a game query is open, are kept out of its count: a pair of reports of
// their own around them, taken off the query's when it is answered. Nothing while no query is open.
void OcclusionExcludeBeginLocked() {
  g_occlusion_excl_pending = -1;
  if (!RealOcclusionOn() || !g_occlusion_query_open || g_occlusion_open_pair >= kOcclusionPairs)
    return;
  const volatile uint64_t *words = g_occlusion_words.load(std::memory_order_acquire);
  if (!words)
    return;
  const u32 e = g_occlusion_excl_next++ % kExcludePairs;
  auto *w = const_cast<uint64_t *>(words) + size_t(kOcclusionPairs + e) * 4;
  w[0] = w[1] = w[2] = w[3] = 0;
  OcclusionReportLocked((kOcclusionPairs + e) * 2);
  g_occlusion_excl_pending = int32_t(e);
}

void OcclusionExcludeEndLocked() {
  if (g_occlusion_excl_pending < 0)
    return;
  const u32 e = u32(g_occlusion_excl_pending);
  g_occlusion_excl_pending = -1;
  OcclusionReportLocked((kOcclusionPairs + e) * 2 + 1);
  if (g_occlusion_open_pair >= kOcclusionPairs)
    return;
  std::lock_guard lock(g_occlusion_mutex);
  OcclusionExclusions &x = g_occlusion_excl[g_occlusion_open_pair];
  if (x.count < kExclusionsPerPair) {
    x.slot[x.count++] = e;
  } else {
    static std::atomic<bool> told{false};
    if (!told.exchange(true))
      RGPU_INFO("[renut] occlusion queries: more than {} renderer draws in one query: the rest counted as the game's "
                "(renut_edram_stencil)", kExclusionsPerPair);
  }
}

// pgr3-nx (2026-12-01, the user: "please fix the sun glare"; renut_occlusion_real): the newest of a query object's
// pairs (its last BEGIN / END, then up to three before it) that the GPU has written both reports of, its count in
// guest samples (divided by g_occlusion_ratio: the render scale squared and the host's samples per pixel over the
// guest's). Unlike OcclusionSamples (Gears: the newest pair or visible), a game reading a query each frame before it
// issues it again gets a count a frame or two old.
// The answer (d3d_native.h OcclusionAnswer): kOcclusionIn with the count; kOcclusionPending while the query was issued
// under a second ago and no pair is in (a GetData hook answers "not ready", S_FALSE, as the console's D3D does while its
// GPU has not written the counts); kOcclusionNever for a query never issued (the console's GetData then sums blocks
// holding no counts: S_OK, 0 samples; PGR3's glare issues a query only after a GetData that said S_OK, so answering
// S_FALSE there stopped every glare query for good: Ryujinx run ryuglare4); kOcclusionStale when it has been pending
// for a second (a GPU that writes no reports: the hook answers as without real queries); kOcclusionOff.
int OcclusionLatest(u32 query, u32 &samples) {
  if (!RealOcclusionOn())
    return kOcclusionOff;
  const volatile uint64_t *words = g_occlusion_words.load(std::memory_order_acquire);
  if (!words)
    return kOcclusionNever;  // the pool is being made: its first query is issued after this answer
  u32 pairs[4];
  u32 count = 0;
  bool known = false;
  uint64_t begun_ns = 0;
  {
    std::lock_guard lock(g_occlusion_mutex);
    const auto it = g_occlusion_queries.find(query);
    if (it != g_occlusion_queries.end()) {
      known = true;
      begun_ns = it->second.begun_ns;
      if (it->second.ended)
        pairs[count++] = it->second.pair;
      for (u32 i = 0; i < it->second.older_count; ++i)
        pairs[count++] = it->second.older[i];
    }
  }
  bool in = false;
  for (u32 i = 0; i < count && !in; ++i) {
    const volatile uint64_t *w = words + size_t(pairs[i]) * 4;
    if (!w[1] || !w[3])
      continue;
    const uint64_t a = w[0], b = w[2];
    if (b < a)
      continue;
    uint64_t own = 0;  // port 550: the renderer's own draws inside it
    if (!PairOwnSamples(pairs[i], words, own))
      continue;
    float ratio = g_occlusion_ratio[pairs[i]].load(std::memory_order_acquire);
    if (!(ratio > 0.0f))
      ratio = 1.0f;
    samples = u32(std::min(double(OcclusionGameSamples(a, b, own)) / double(ratio) + 0.5, double(0xFFFFFFFFu)));
    g_occlusion_counts[samples ? 0 : 1].fetch_add(1, std::memory_order_relaxed);
    in = true;
  }
  int answer = kOcclusionIn;
  if (!in) {
    const uint64_t now_ns = uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(
                                         std::chrono::steady_clock::now().time_since_epoch()).count());
    answer = !known ? kOcclusionNever : now_ns - begun_ns < 1'000'000'000ull ? kOcclusionPending : kOcclusionStale;
    g_occlusion_counts[answer == kOcclusionPending ? 2 : 3].fetch_add(1, std::memory_order_relaxed);
  }
  static std::atomic<uint32_t> calls{0};
  const uint32_t n = calls.fetch_add(1, std::memory_order_relaxed) + 1;
  if (n <= 4 || n % 2000 == 0)
    RGPU_INFO("[renut] occlusion queries (renut_occlusion_real, OcclusionLatest), so far: {} with the GPU's count ({} "
              "of them 0 samples), {} not in yet, {} never issued or stale; this one {:08X}: {}",
              g_occlusion_counts[0].load() + g_occlusion_counts[1].load(), g_occlusion_counts[1].load(),
              g_occlusion_counts[2].load(), g_occlusion_counts[3].load(), query,
              in ? fmt::format("{} samples", samples)
                 : std::string(answer == kOcclusionPending ? "not in yet"
                               : answer == kOcclusionNever ? "never issued" : "stale"));
  return answer;
}

// The samples GetData reads for an issued query: the GPU's count once both reports are in, else the fallback.
u32 OcclusionSamples(u32 query, u32 fallback) {
  if (!RealOcclusionOn())
    return fallback;
  const volatile uint64_t *words = g_occlusion_words.load(std::memory_order_acquire);
  u32 pair = 0;
  bool have = false;
  {
    std::lock_guard lock(g_occlusion_mutex);
    const auto it = g_occlusion_queries.find(query);
    if (it != g_occlusion_queries.end() && it->second.ended) {
      pair = it->second.pair;
      have = true;
    }
  }
  u32 samples = fallback;
  if (!have || !words) {
    g_occlusion_counts[3].fetch_add(1, std::memory_order_relaxed);
  } else {
    const volatile uint64_t *w = words + size_t(pair) * 4;
    uint64_t own = 0;  // port 550: the renderer's own draws inside it
    if (w[1] && w[3] && PairOwnSamples(pair, words, own)) {
      const uint64_t a = w[0], b = w[2];
      samples = b >= a ? u32(std::min<uint64_t>(OcclusionGameSamples(a, b, own), 0xFFFFFFFFull)) : fallback;
      g_occlusion_counts[samples ? 0 : 1].fetch_add(1, std::memory_order_relaxed);
    } else {
      g_occlusion_counts[2].fetch_add(1, std::memory_order_relaxed);
    }
  }
  static std::atomic<uint32_t> calls{0};
  if ((calls.fetch_add(1, std::memory_order_relaxed) + 1) % 5000 == 0)
    RGPU_INFO("[renut] occlusion queries (renut_occlusion_real), so far: {} answered with the GPU's count ({} of them 0 "
              "samples: culled), {} not in yet (visible), {} without a pair (visible)",
              g_occlusion_counts[0].load() + g_occlusion_counts[1].load(), g_occlusion_counts[1].load(),
              g_occlusion_counts[2].load(), g_occlusion_counts[3].load());
  return samples;
}

bool AnswerOcclusionQuery(u32 query) {
  if (!banjo::renut_gpu::OcclusionQueriesOn())
    return false;
  u8 *q = GuestPtr<u8>(query);
  if (!q || QueryBe(q + 4) != 9 || !(q[20] & 0x40))
    return false;
  const u32 blocks = std::min<u32>(QueryBe(q + 148), 30);
  // Port 395 (Gears-NX): the GPU's count in the first block and 0 in the rest with renut_occlusion_real; off, 1000 in
  // every block, as before.
  const bool real = RealOcclusionOn();
  u32 samples = real ? OcclusionSamples(query, kQueryFakeSamples) : kQueryFakeSamples;
  bool answered = false;
  for (u32 i = 0; i < blocks; ++i) {
    const u32 pointer = QueryBe(q + 28 + 4 * i);
    if (!pointer)
      continue;
    // Every issued query, not only blocks holding the sentinel (under Renut they hold zeros or leftover memory): the
    // reference's answer for every query is 1000 passed.
    u8 *block = GuestPhysicalPtr<u8>(QueryBlockPhysical(pointer));
    std::memset(block, 0, 64);
    QueryLe(block + 0, samples);   // Total_A
    QueryLe(block + 16, samples);  // ZPass_A
    if (real)
      samples = 0;  // port 395: the later blocks add nothing (the count is the first block's)
    answered = true;
  }
  if (answered) {
    std::memset(q + 24, 0, 4);
    static uint32_t logged = 0;
    if (logged++ < 4)
      RGPU_INFO("[renut] occlusion query {:08X}: {} block(s) answered with {} samples passed, as the reference's GPU "
                "does (blur_renut_occlusion_queries)", query, blocks, kQueryFakeSamples);
  }
  return answered;
}
}  // namespace renut::gpu::native

// blur-nx (2026-11-10/11, port 76; its key 213): D3DQuery_GetData(query, data, size, flags) at the game's own address:
// the answer above, then the game's GetData (its __imp__), whose result the game gets. Under the emulated renderer the
// game's GetData alone (BANJO_RENUT_HOOK). One line in the hook list: RENUT_D3DQUERY_GETDATA_HOOK(sub_8224CD70);
// (blur-nx's address; the base registers none, see AnswerOcclusionQuery).
#define RENUT_D3DQUERY_GETDATA_HOOK(subroutine)                                                                   \
  REX_IMPORT(__imp__##subroutine, renut_query_get_data_original_##subroutine, u32(u32, u32, u32, u32));          \
  static u32 renut_query_get_data_##subroutine(u32 query, u32 data, u32 size, u32 flags) {                        \
    ::renut::gpu::native::AnswerOcclusionQuery(query);                                                            \
    return renut_query_get_data_original_##subroutine(query, data, size, flags);                                  \
  }                                                                                                               \
  BANJO_RENUT_HOOK(subroutine, renut_query_get_data_##subroutine)

// Port 395 (Gears-NX; renut_occlusion_real): a port's D3DQuery_Issue (the device at query +0, flags bit 2 BEGIN, bit 1
// END), the game's own first, then the query's report into the render thread's stream. One line in the hook list:
// RENUT_D3DQUERY_ISSUE_HOOK(sub_82242AC0); (Gears' address; the base registers none).
#define RENUT_D3DQUERY_ISSUE_HOOK(subroutine)                                                                     \
  REX_IMPORT(__imp__##subroutine, renut_query_issue_original_##subroutine, void(u32, u32));                       \
  static void renut_query_issue_##subroutine(u32 query, u32 flags) {                                              \
    renut_query_issue_original_##subroutine(query, flags);                                                        \
    ::renut::gpu::native::NoteOcclusionIssue(query, flags);                                                       \
  }                                                                                                               \
  BANJO_RENUT_HOOK(subroutine, renut_query_issue_##subroutine)

// Port 629 (nier-nx dc28b744, 2026-12-08; LoLrD/nier-nx): the XDK's D3DDevice_GpuLoadShaderConstantF4Pointer(device,
// pixel, start, count, constant buffer, offset in vectors) loads a shader's float constants from a constant buffer by a
// LOAD_ALU_CONSTANT packet the game's own code writes into its ring, past every SetShaderConstantF: Renut never saw them
// (NieR's sky, many of its materials and every effect pass drew with the constants before). At the game's own address the
// constants are copied from the buffer (its data address at +24, as a vertex buffer's) into the device's m_Constants and
// their groups marked in m_Pending, as SetVertexShaderConstantF / SetPixelShaderConstantF do. Hardened: at most 256
// registers, the device, the buffer and its data checked. renut_gpu_load_shader_constants = false: the game's own
// function, as before. One line in the hook list: RENUT_GPU_LOAD_SHADER_CONSTANTS_HOOK(sub_8260C7D0); (NieR's address;
// the base registers none: Katamari does not call it).
REXCVAR_DEFINE_BOOL(renut_gpu_load_shader_constants, true, "Renut",
                    "A port's D3DDevice_GpuLoadShaderConstantF4Pointer (RENUT_GPU_LOAD_SHADER_CONSTANTS_HOOK) copies "
                    "the constants into the device as SetShaderConstantF does (nier-nx). false: the game's own "
                    "function, whose ring packet Renut does not read")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);
namespace renut::gpu::native {
bool GpuLoadShaderConstantsOn() {
  static const bool on = REXCVAR_GET(renut_gpu_load_shader_constants);
  return on;
}
void GpuLoadShaderConstantF4Pointer(u32 device_va, u32 pixel, u32 start, u32 count, u32 buffer_va, u32 offset) {
  auto *device = GuestPtr<d3d::Device>(device_va);
  const auto *buffer = GuestPtr<const be_u32>(buffer_va);
  if (!device || !buffer || !count || start >= 256)
    return;
  count = std::min(count, 256u - start);
  const u32 data_va = u32(buffer[6]) + offset * 16;
  const auto *data = GuestPtr<const u8>(data_va);
  if (!data)
    return;
  auto *registers = pixel ? device->m_Constants.PixelShaderF : device->m_Constants.VertexShaderF;
  std::memcpy(registers[start], data, size_t(count) * 16);
  uint64_t mask = 0;
  for (u32 group = start >> 2; group <= (start + count - 1) >> 2; ++group)
    mask |= uint64_t(1) << (63 - group);
  device->m_Pending[pixel ? 1 : 0] = uint64_t(device->m_Pending[pixel ? 1 : 0]) | mask;
  static uint32_t logged = 0;
  if (logged++ < 4)
    RGPU_INFO("[renut] GpuLoadShaderConstantF4Pointer: {} constants {}-{} from {:08X} (renut_gpu_load_shader_constants)",
              pixel ? "pixel" : "vertex", start, start + count - 1, data_va);
}
}  // namespace renut::gpu::native
#define RENUT_GPU_LOAD_SHADER_CONSTANTS_HOOK(subroutine)                                                           \
  REX_IMPORT(__imp__##subroutine, renut_gpu_load_constants_original_##subroutine,                                 \
             void(u32, u32, u32, u32, u32, u32));                                                                \
  static void renut_gpu_load_constants_##subroutine(u32 device, u32 pixel, u32 start, u32 count, u32 buffer,        \
                                                    u32 offset) {                                                   \
    if (::renut::gpu::native::GpuLoadShaderConstantsOn()) {                                                         \
      ::renut::gpu::native::GpuLoadShaderConstantF4Pointer(device, pixel, start, count, buffer, offset);            \
      return;                                                                                                       \
    }                                                                                                               \
    renut_gpu_load_constants_original_##subroutine(device, pixel, start, count, buffer, offset);                    \
  }                                                                                                                 \
  BANJO_RENUT_HOOK(subroutine, renut_gpu_load_constants_##subroutine)

// Render states, by their index in N&B's table (off_82E506F0).
BANJO_RENUT_HOOK(sub_82485548, SetRenderStateHook<10>);  // D3DDevice_SetRenderState_ZEnable  // katamari-nx: N&B sub_82635740, render state 10 setter (state tables, this game index 10)  // mua-nx: Katamari sub_824DC2F8, render state 10 setter: table 0x82892018 record 0 (the base's state N is table record N-10, as TFU-nx-ult's...  // gold: base sub_8246D070, render state 10 setter, Gold state table record 10
BANJO_RENUT_HOOK(sub_824855B8, SetRenderStateHook<11>);  // D3DDevice_SetRenderState_ZFunc  // katamari-nx: N&B sub_821CB040, render state 11 setter (state tables, this game index 11)  // mua-nx: Katamari sub_824DC368, render state 11 setter: table 0x82892018 record 1 (the base's state N is table record N-10, as TFU-nx-ult's...  // gold: base sub_8246D0E8, render state 11 setter, Gold state table record 11
BANJO_RENUT_HOOK(sub_82485588, SetRenderStateHook<12>);  // D3DDevice_SetRenderState_ZWriteEnable  // katamari-nx: N&B sub_82635780, render state 12 setter (state tables, this game index 12)  // mua-nx: Katamari sub_824DC338, render state 12 setter: table 0x82892018 record 2 (the base's state N is table record N-10, as TFU-nx-ult's...  // gold: base sub_8246D0B8, render state 12 setter, Gold state table record 12
BANJO_RENUT_HOOK(sub_82484E58, SetRenderStateHook<13>);  // D3DDevice_SetRenderState_FillMode  // katamari-nx: N&B sub_8225D148, render state 13 setter (state tables, this game index 13)  // mua-nx: Katamari sub_824DBBD8, render state 13 setter: table 0x82892018 record 3 (the base's state N is table record N-10, as TFU-nx-ult's...  // gold: base sub_8246CA28, render state 13 setter, Gold state table record 13
BANJO_RENUT_HOOK(sub_82484E28, SetRenderStateHook<14>);  // D3DDevice_SetRenderState_CullMode  // katamari-nx: N&B sub_8225D168, render state 14 setter (state tables, this game index 14)  // mua-nx: Katamari sub_824DBBA8, render state 14 setter: table 0x82892018 record 4 (the base's state N is table record N-10, as TFU-nx-ult's...  // gold: base sub_8246C9F8, render state 14 setter, Gold state table record 14
BANJO_RENUT_HOOK(sub_82484EC0, SetRenderStateHook<15>);  // D3DDevice_SetRenderState_AlphaBlendEnable  // katamari-nx: N&B sub_821F9748, render state 15 setter (state tables, this game index 15)  // mua-nx: Katamari sub_824DBC40, render state 15 setter: table 0x82892018 record 5 (the base's state N is table record N-10, as TFU-nx-ult's...  // gold: base sub_8246CA98, render state 15 setter, Gold state table record 15
BANJO_RENUT_HOOK(sub_82485250, SetRenderStateHook<16>);  // D3DDevice_SetRenderState_SeparateAlphaBlendEnable  // katamari-nx: N&B sub_821F96C0, render state 16 setter (state tables, this game index 16)  // mua-nx: Katamari sub_824DBFD0, render state 16 setter: table 0x82892018 record 6 (the base's state N is table record N-10, as TFU-nx-ult's...  // gold: base sub_8246CE28, render state 16 setter, Gold state table record 16
BANJO_RENUT_HOOK(sub_82485380, SetRenderStateHook<17>);  // D3DDevice_SetRenderState_BlendFactor  // katamari-nx: N&B sub_8223D118, render state 17 setter (state tables, this game index 17)  // mua-nx: Katamari sub_824DC100, render state 17 setter: table 0x82892018 record 7 (the base's state N is table record N-10, as TFU-nx-ult's...  // gold: base sub_8246CF58, render state 17 setter, Gold state table record 17
BANJO_RENUT_HOOK(sub_82484FE0, SetRenderStateHook<18>);  // D3DDevice_SetRenderState_SrcBlend  // katamari-nx: N&B sub_821FF1D0, render state 18 setter (state tables, this game index 18)  // mua-nx: Katamari sub_824DBD60, render state 18 setter: table 0x82892018 record 8 (the base's state N is table record N-10, as TFU-nx-ult's...  // gold: base sub_8246CBB8, render state 18 setter, Gold state table record 18
BANJO_RENUT_HOOK(sub_82485070, SetRenderStateHook<19>);  // D3DDevice_SetRenderState_DestBlend  // katamari-nx: N&B sub_821FF8D8, render state 19 setter (state tables, this game index 19)  // mua-nx: Katamari sub_824DBDF0, render state 19 setter: table 0x82892018 record 9 (the base's state N is table record N-10, as TFU-nx-ult's...  // gold: base sub_8246CC48, render state 19 setter, Gold state table record 19
BANJO_RENUT_HOOK(sub_82484F50, SetRenderStateHook<20>);  // D3DDevice_SetRenderState_BlendOp  // katamari-nx: N&B sub_821F54F0, render state 20 setter (state tables, this game index 20)  // mua-nx: Katamari sub_824DBCD0, render state 20 setter: table 0x82892018 record 10 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246CB28, render state 20 setter, Gold state table record 20
BANJO_RENUT_HOOK(sub_82485170, SetRenderStateHook<21>);  // D3DDevice_SetRenderState_SrcBlendAlpha  // katamari-nx: N&B sub_82235CD8, render state 21 setter (state tables, this game index 21)  // mua-nx: Katamari sub_824DBEF0, render state 21 setter: table 0x82892018 record 11 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246CD48, render state 21 setter, Gold state table record 21
BANJO_RENUT_HOOK(sub_824851E0, SetRenderStateHook<22>);  // D3DDevice_SetRenderState_DestBlendAlpha  // katamari-nx: N&B sub_821EFB00, render state 22 setter (state tables, this game index 22)  // mua-nx: Katamari sub_824DBF60, render state 22 setter: table 0x82892018 record 12 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246CDB8, render state 22 setter, Gold state table record 22
BANJO_RENUT_HOOK(sub_82485100, SetRenderStateHook<23>);  // D3DDevice_SetRenderState_BlendOpAlpha  // katamari-nx: N&B sub_821EE830, render state 23 setter (state tables, this game index 23)  // mua-nx: Katamari sub_824DBE80, render state 23 setter: table 0x82892018 record 13 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246CCD8, render state 23 setter, Gold state table record 23
BANJO_RENUT_HOOK(sub_82484E88, SetRenderStateHook<24>);  // D3DDevice_SetRenderState_AlphaTestEnable  // katamari-nx: N&B sub_82635498, render state 24 setter (state tables, this game index 24)  // mua-nx: Katamari sub_824DBC08, render state 24 setter: table 0x82892018 record 14 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246CA58, render state 24 setter, Gold state table record 24
BANJO_RENUT_HOOK(sub_824852E8, SetRenderStateHook<25>);  // D3DDevice_SetRenderState_AlphaRef  // katamari-nx: N&B sub_82635550, render state 25 setter (state tables, this game index 25)  // mua-nx: Katamari sub_824DC068, render state 25 setter: table 0x82892018 record 15 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246CEC0, render state 25 setter, Gold state table record 25
BANJO_RENUT_HOOK(sub_82485350, SetRenderStateHook<26>);  // D3DDevice_SetRenderState_AlphaFunc  // katamari-nx: N&B sub_826355B8, render state 26 setter (state tables, this game index 26)  // mua-nx: Katamari sub_824DC0D0, render state 26 setter: table 0x82892018 record 16 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246CF28, render state 26 setter, Gold state table record 26
BANJO_RENUT_HOOK(sub_824855F0, SetRenderStateHook<27>);  // D3DDevice_SetRenderState_StencilEnable  // katamari-nx: N&B sub_826357C0, render state 27 setter (state tables, this game index 27)  // mua-nx: Katamari sub_824DC3A0, render state 27 setter: table 0x82892018 record 17 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246D128, render state 27 setter, Gold state table record 27
BANJO_RENUT_HOOK(sub_82485630, SetRenderStateHook<28>);  // D3DDevice_SetRenderState_TwoSidedStencilMode  // katamari-nx: N&B sub_82635800, render state 28 setter (state tables, this game index 28)  // mua-nx: Katamari sub_824DC3E0, render state 28 setter: table 0x82892018 record 18 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246D170, render state 28 setter, Gold state table record 28
BANJO_RENUT_HOOK(sub_82485698, SetRenderStateHook<29>);  // D3DDevice_SetRenderState_StencilFail  // katamari-nx: N&B sub_82635868, render state 29 setter (state tables, this game index 29)  // mua-nx: Katamari sub_824DC448, render state 29 setter: table 0x82892018 record 19 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246D1E0, render state 29 setter, Gold state table record 29
BANJO_RENUT_HOOK(sub_824856D0, SetRenderStateHook<30>);  // D3DDevice_SetRenderState_StencilZFail  // katamari-nx: N&B sub_826358A0, render state 30 setter (state tables, this game index 30)  // mua-nx: Katamari sub_824DC480, render state 30 setter: table 0x82892018 record 20 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246D220, render state 30 setter, Gold state table record 30
BANJO_RENUT_HOOK(sub_82485708, SetRenderStateHook<31>);  // D3DDevice_SetRenderState_StencilPass  // katamari-nx: N&B sub_826358D8, render state 31 setter (state tables, this game index 31)  // mua-nx: Katamari sub_824DC4B8, render state 31 setter: table 0x82892018 record 21 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246D260, render state 31 setter, Gold state table record 31
BANJO_RENUT_HOOK(sub_82485668, SetRenderStateHook<32>);  // D3DDevice_SetRenderState_StencilFunc  // katamari-nx: N&B sub_82635838, render state 32 setter (state tables, this game index 32)  // mua-nx: Katamari sub_824DC418, render state 32 setter: table 0x82892018 record 22 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246D1B0, render state 32 setter, Gold state table record 32
BANJO_RENUT_HOOK(sub_82485808, SetRenderStateHook<33>);  // D3DDevice_SetRenderState_StencilRef  // katamari-nx: N&B sub_826359D8, render state 33 setter (state tables, this game index 33)  // mua-nx: Katamari sub_824DC5B8, render state 33 setter: table 0x82892018 record 23 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246D370, render state 33 setter, Gold state table record 33
BANJO_RENUT_HOOK(sub_82485828, SetRenderStateHook<34>);  // D3DDevice_SetRenderState_StencilMask  // katamari-nx: N&B sub_826359F8, render state 34 setter (state tables, this game index 34)  // mua-nx: Katamari sub_824DC5D8, render state 34 setter: table 0x82892018 record 24 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246D390, render state 34 setter, Gold state table record 34
BANJO_RENUT_HOOK(sub_82485848, SetRenderStateHook<35>);  // D3DDevice_SetRenderState_StencilWriteMask  // katamari-nx: N&B sub_82635A18, render state 35 setter (state tables, this game index 35)  // mua-nx: Katamari sub_824DC5F8, render state 35 setter: table 0x82892018 record 25 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246D3B0, render state 35 setter, Gold state table record 35
BANJO_RENUT_HOOK(sub_82485768, SetRenderStateHook<36>);  // D3DDevice_SetRenderState_CCWStencilFail  // katamari-nx: N&B sub_82635938, render state 36 setter (state tables, this game index 36)  // mua-nx: Katamari sub_824DC518, render state 36 setter: table 0x82892018 record 26 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246D2C0, render state 36 setter, Gold state table record 36
BANJO_RENUT_HOOK(sub_824857A0, SetRenderStateHook<37>);  // D3DDevice_SetRenderState_CCWStencilZFail  // katamari-nx: N&B sub_82635970, render state 37 setter (state tables, this game index 37)  // mua-nx: Katamari sub_824DC550, render state 37 setter: table 0x82892018 record 27 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246D300, render state 37 setter, Gold state table record 37
BANJO_RENUT_HOOK(sub_824857D8, SetRenderStateHook<38>);  // D3DDevice_SetRenderState_CCWStencilPass  // katamari-nx: N&B sub_826359A8, render state 38 setter (state tables, this game index 38)  // mua-nx: Katamari sub_824DC588, render state 38 setter: table 0x82892018 record 28 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246D340, render state 38 setter, Gold state table record 38
BANJO_RENUT_HOOK(sub_82485738, SetRenderStateHook<39>);  // D3DDevice_SetRenderState_CCWStencilFunc  // katamari-nx: N&B sub_82635908, render state 39 setter (state tables, this game index 39)  // mua-nx: Katamari sub_824DC4E8, render state 39 setter: table 0x82892018 record 29 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246D290, render state 39 setter, Gold state table record 39
BANJO_RENUT_HOOK(sub_82485868, SetRenderStateHook<40>);  // D3DDevice_SetRenderState_CCWStencilRef  // katamari-nx: N&B sub_82635A38, render state 40 setter (state tables, this game index 40)  // mua-nx: Katamari sub_824DC618, render state 40 setter: table 0x82892018 record 30 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246D3D0, render state 40 setter, Gold state table record 40
BANJO_RENUT_HOOK(sub_82485888, SetRenderStateHook<41>);  // D3DDevice_SetRenderState_CCWStencilMask  // katamari-nx: N&B sub_82635A58, render state 41 setter (state tables, this game index 41)  // mua-nx: Katamari sub_824DC638, render state 41 setter: table 0x82892018 record 31 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246D3F0, render state 41 setter, Gold state table record 41
BANJO_RENUT_HOOK(sub_824858A8, SetRenderStateHook<42>);  // D3DDevice_SetRenderState_CCWStencilWriteMask  // katamari-nx: N&B sub_82635A78, render state 42 setter (state tables, this game index 42)  // mua-nx: Katamari sub_824DC658, render state 42 setter: table 0x82892018 record 32 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246D410, render state 42 setter, Gold state table record 42
BANJO_RENUT_HOOK(sub_824858C8, SetRenderStateHook<43>);  // D3DDevice_SetRenderState_ClipPlaneEnable  // katamari-nx: N&B sub_8225D188, render state 43 setter (state tables, this game index 43)  // mua-nx: Katamari sub_824DC678, render state 43 setter: table 0x82892018 record 33 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246D430, render state 43 setter, Gold state table record 43
BANJO_RENUT_HOOK(sub_82485BF0, SetRenderStateHook<44>);  // D3DDevice_SetRenderState_PointSize  // katamari-nx: N&B sub_82635CC0, render state 44 setter (state tables, this game index 44)  // mua-nx: Katamari sub_824DC9A0, render state 44 setter: table 0x82892018 record 34 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246D738, render state 44 setter, Gold state table record 44
BANJO_RENUT_HOOK(sub_82485C50, SetRenderStateHook<45>);  // D3DDevice_SetRenderState_PointSizeMin  // katamari-nx: N&B sub_82635D20, render state 45 setter (state tables, this game index 45)  // mua-nx: Katamari sub_824DCA00, render state 45 setter: table 0x82892018 record 35 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246D798, render state 45 setter, Gold state table record 45
BANJO_RENUT_HOOK(sub_82485BE0, SetRenderStateHook<46>);  // D3DDevice_SetRenderState_PointSpriteEnable  // katamari-nx: N&B sub_82635CB0, render state 46 setter (state tables, this game index 46)  // mua-nx: Katamari sub_824DC990, render state 46 setter: table 0x82892018 record 36 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246D728, render state 46 setter, Gold state table record 46
BANJO_RENUT_HOOK(sub_82485CA8, SetRenderStateHook<47>);  // D3DDevice_SetRenderState_PointSizeMax  // katamari-nx: N&B sub_822371C0, render state 47 setter (state tables, this game index 47)  // mua-nx: Katamari sub_824DCA58, render state 47 setter: table 0x82892018 record 37 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246D7F0, render state 47 setter, Gold state table record 47
BANJO_RENUT_HOOK(sub_82485A90, SetRenderStateHook<48>);  // D3DDevice_SetRenderState_MultiSampleAntiAlias  // katamari-nx: N&B sub_82635B98, render state 48 setter (state tables, this game index 48)  // mua-nx: Katamari sub_824DC840, render state 48 setter: table 0x82892018 record 38 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246D5F8, render state 48 setter, Gold state table record 48
BANJO_RENUT_HOOK(sub_82485AC0, SetRenderStateHook<49>);  // D3DDevice_SetRenderState_MultiSampleMask  // katamari-nx: N&B sub_82635BC8, render state 49 setter (state tables, this game index 49)  // mua-nx: Katamari sub_824DC870, render state 49 setter: table 0x82892018 record 39 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246D628, render state 49 setter, Gold state table record 49
BANJO_RENUT_HOOK(sub_82487960, SetRenderStateHook<50>);  // D3DDevice_SetRenderState_ScissorTestEnable  // katamari-nx: N&B sub_82635AA8, render state 50 setter (state tables, this game index 50)  // mua-nx: Katamari sub_824DE720, render state 50 setter: table 0x82892018 record 40 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246F408, render state 50 setter, Gold state table record 50
BANJO_RENUT_HOOK(sub_82485920, SetRenderStateHook<51>);  // D3DDevice_SetRenderState_SlopeScaleDepthBias  // katamari-nx: N&B sub_82635AC0, render state 51 setter (state tables, this game index 51)  // mua-nx: Katamari sub_824DC6D0, render state 51 setter: table 0x82892018 record 41 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246D488, render state 51 setter, Gold state table record 51
BANJO_RENUT_HOOK(sub_824859E8, SetRenderStateHook<52>);  // D3DDevice_SetRenderState_DepthBias  // katamari-nx: N&B sub_821CAFA8, render state 52 setter (state tables, this game index 52)  // mua-nx: Katamari sub_824DC798, render state 52 setter: table 0x82892018 record 42 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246D550, render state 52 setter, Gold state table record 52
BANJO_RENUT_HOOK(sub_82485AE0, SetRenderStateHook<53>);  // D3DDevice_SetRenderState_ColorWriteEnable  // katamari-nx: N&B sub_821CAF70, render state 53 setter (state tables, this game index 53)  // mua-nx: Katamari sub_824DC890, render state 53 setter: table 0x82892018 record 43 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246D648, render state 53 setter, Gold state table record 53
BANJO_RENUT_HOOK(sub_82485B20, SetRenderStateHook<54>);  // D3DDevice_SetRenderState_ColorWriteEnable1  // katamari-nx: N&B sub_82635BF0, render state 54 setter (state tables, this game index 54)  // mua-nx: Katamari sub_824DC8D0, render state 54 setter: table 0x82892018 record 44 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246D680, render state 54 setter, Gold state table record 54
BANJO_RENUT_HOOK(sub_82485B60, SetRenderStateHook<55>);  // D3DDevice_SetRenderState_ColorWriteEnable2  // katamari-nx: N&B sub_82635C30, render state 55 setter (state tables, this game index 55)  // mua-nx: Katamari sub_824DC910, render state 55 setter: table 0x82892018 record 45 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246D6B8, render state 55 setter, Gold state table record 55
BANJO_RENUT_HOOK(sub_82485BA0, SetRenderStateHook<56>);  // D3DDevice_SetRenderState_ColorWriteEnable3  // katamari-nx: N&B sub_82635C70, render state 56 setter (state tables, this game index 56)  // mua-nx: Katamari sub_824DC950, render state 56 setter: table 0x82892018 record 46 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246D6F0, render state 56 setter, Gold state table record 56
BANJO_RENUT_HOOK(sub_824863E0, SetRenderStateHook<57>);  // D3DDevice_SetRenderState_TessellationMode  // katamari-nx: N&B sub_826363C8, render state 57 setter (state tables, this game index 57)  // mua-nx: Katamari sub_824DD190, render state 57 setter: table 0x82892018 record 47 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246DF48, render state 57 setter, Gold state table record 57
BANJO_RENUT_HOOK(sub_82486370, SetRenderStateHook<58>);  // D3DDevice_SetRenderState_MinTessellationLevel  // katamari-nx: N&B sub_82636358, render state 58 setter (state tables, this game index 58)  // mua-nx: Katamari sub_824DD120, render state 58 setter: table 0x82892018 record 48 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246DED8, render state 58 setter, Gold state table record 58
BANJO_RENUT_HOOK(sub_824863A8, SetRenderStateHook<59>);  // D3DDevice_SetRenderState_MaxTessellationLevel  // katamari-nx: N&B sub_82636390, render state 59 setter (state tables, this game index 59)  // mua-nx: Katamari sub_824DD158, render state 59 setter: table 0x82892018 record 49 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246DF10, render state 59 setter, Gold state table record 59
BANJO_RENUT_HOOK(sub_82485D00, SetRenderStateHook<60>);  // D3DDevice_SetRenderState_Wrap0  // katamari-nx: N&B sub_82635D88, render state 60 setter (state tables, this game index 60)  // mua-nx: Katamari sub_824DCAB0, render state 60 setter: table 0x82892018 record 50 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246D848, render state 60 setter, Gold state table record 60
BANJO_RENUT_HOOK(sub_82485D20, SetRenderStateHook<61>);  // D3DDevice_SetRenderState_Wrap1  // katamari-nx: N&B sub_82635DA8, render state 61 setter (state tables, this game index 61)  // mua-nx: Katamari sub_824DCAD0, render state 61 setter: table 0x82892018 record 51 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246D870, render state 61 setter, Gold state table record 61
BANJO_RENUT_HOOK(sub_82485D48, SetRenderStateHook<62>);  // D3DDevice_SetRenderState_Wrap2  // katamari-nx: N&B sub_82635DD0, render state 62 setter (state tables, this game index 62)  // mua-nx: Katamari sub_824DCAF8, render state 62 setter: table 0x82892018 record 52 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246D8A0, render state 62 setter, Gold state table record 62
BANJO_RENUT_HOOK(sub_82485D70, SetRenderStateHook<63>);  // D3DDevice_SetRenderState_Wrap3  // katamari-nx: N&B sub_82635DF8, render state 63 setter (state tables, this game index 63)  // mua-nx: Katamari sub_824DCB20, render state 63 setter: table 0x82892018 record 53 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246D8D0, render state 63 setter, Gold state table record 63
BANJO_RENUT_HOOK(sub_82485D98, SetRenderStateHook<64>);  // D3DDevice_SetRenderState_Wrap4  // katamari-nx: N&B sub_82635E20, render state 64 setter (state tables, this game index 64)  // mua-nx: Katamari sub_824DCB48, render state 64 setter: table 0x82892018 record 54 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246D900, render state 64 setter, Gold state table record 64
BANJO_RENUT_HOOK(sub_82485DC0, SetRenderStateHook<65>);  // D3DDevice_SetRenderState_Wrap5  // katamari-nx: N&B sub_82635E48, render state 65 setter (state tables, this game index 65)  // mua-nx: Katamari sub_824DCB70, render state 65 setter: table 0x82892018 record 55 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246D930, render state 65 setter, Gold state table record 65
BANJO_RENUT_HOOK(sub_82485DE8, SetRenderStateHook<66>);  // D3DDevice_SetRenderState_Wrap6  // katamari-nx: N&B sub_82635E70, render state 66 setter (state tables, this game index 66)  // mua-nx: Katamari sub_824DCB98, render state 66 setter: table 0x82892018 record 56 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246D960, render state 66 setter, Gold state table record 66
BANJO_RENUT_HOOK(sub_82485E10, SetRenderStateHook<67>);  // D3DDevice_SetRenderState_Wrap7  // katamari-nx: N&B sub_82635E98, render state 67 setter (state tables, this game index 67)  // mua-nx: Katamari sub_824DCBC0, render state 67 setter: table 0x82892018 record 57 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246D990, render state 67 setter, Gold state table record 67
BANJO_RENUT_HOOK(sub_82485E30, SetRenderStateHook<68>);  // D3DDevice_SetRenderState_Wrap8  // katamari-nx: N&B sub_82635EB8, render state 68 setter (state tables, this game index 68)  // mua-nx: Katamari sub_824DCBE0, render state 68 setter: table 0x82892018 record 58 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246D9B8, render state 68 setter, Gold state table record 68
BANJO_RENUT_HOOK(sub_82485E50, SetRenderStateHook<69>);  // D3DDevice_SetRenderState_Wrap9  // katamari-nx: N&B sub_82635ED8, render state 69 setter (state tables, this game index 69)  // mua-nx: Katamari sub_824DCC00, render state 69 setter: table 0x82892018 record 59 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246D9E0, render state 69 setter, Gold state table record 69
BANJO_RENUT_HOOK(sub_82485E78, SetRenderStateHook<70>);  // D3DDevice_SetRenderState_Wrap10  // katamari-nx: N&B sub_82635F00, render state 70 setter (state tables, this game index 70)  // mua-nx: Katamari sub_824DCC28, render state 70 setter: table 0x82892018 record 60 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246DA10, render state 70 setter, Gold state table record 70
BANJO_RENUT_HOOK(sub_82485EA0, SetRenderStateHook<71>);  // D3DDevice_SetRenderState_Wrap11  // katamari-nx: N&B sub_82635F28, render state 71 setter (state tables, this game index 71)  // mua-nx: Katamari sub_824DCC50, render state 71 setter: table 0x82892018 record 61 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246DA40, render state 71 setter, Gold state table record 71
BANJO_RENUT_HOOK(sub_82485EC8, SetRenderStateHook<72>);  // D3DDevice_SetRenderState_Wrap12  // katamari-nx: N&B sub_82635F50, render state 72 setter (state tables, this game index 72)  // mua-nx: Katamari sub_824DCC78, render state 72 setter: table 0x82892018 record 62 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246DA70, render state 72 setter, Gold state table record 72
BANJO_RENUT_HOOK(sub_82485EF0, SetRenderStateHook<73>);  // D3DDevice_SetRenderState_Wrap13  // katamari-nx: N&B sub_82635F78, render state 73 setter (state tables, this game index 73)  // mua-nx: Katamari sub_824DCCA0, render state 73 setter: table 0x82892018 record 63 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246DAA0, render state 73 setter, Gold state table record 73
BANJO_RENUT_HOOK(sub_82485F18, SetRenderStateHook<74>);  // D3DDevice_SetRenderState_Wrap14  // katamari-nx: N&B sub_82635FA0, render state 74 setter (state tables, this game index 74)  // mua-nx: Katamari sub_824DCCC8, render state 74 setter: table 0x82892018 record 64 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246DAD0, render state 74 setter, Gold state table record 74
BANJO_RENUT_HOOK(sub_82485F40, SetRenderStateHook<75>);  // D3DDevice_SetRenderState_Wrap15  // katamari-nx: N&B sub_82635FC8, render state 75 setter (state tables, this game index 75)  // mua-nx: Katamari sub_824DCCF0, render state 75 setter: table 0x82892018 record 65 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246DB00, render state 75 setter, Gold state table record 75
BANJO_RENUT_HOOK(sub_82486060, SetRenderStateHook<76>);  // D3DDevice_SetRenderState_ViewportEnable  // katamari-nx: N&B sub_821D53E8, render state 76 setter (state tables, this game index 76)  // mua-nx: Katamari sub_824DCE10, render state 76 setter: table 0x82892018 record 66 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246DBC8, render state 76 setter, Gold state table record 76
BANJO_RENUT_HOOK(sub_824860B0, SetRenderStateHook<77>);  // D3DDevice_SetRenderState_HighPrecisionBlendEnable  // katamari-nx: N&B sub_826360F8, render state 77 setter (state tables, this game index 77)  // mua-nx: Katamari sub_824DCE60, render state 77 setter: table 0x82892018 record 67 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246DC18, render state 77 setter, Gold state table record 77
BANJO_RENUT_HOOK(sub_82486160, SetRenderStateHook<78>);  // D3DDevice_SetRenderState_HighPrecisionBlendEnable1  // katamari-nx: N&B sub_82636190, render state 78 setter (state tables, this game index 78)  // mua-nx: Katamari sub_824DCF10, render state 78 setter: table 0x82892018 record 68 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246DCC8, render state 78 setter, Gold state table record 78
BANJO_RENUT_HOOK(sub_82486210, SetRenderStateHook<79>);  // D3DDevice_SetRenderState_HighPrecisionBlendEnable2  // katamari-nx: N&B sub_82636228, render state 79 setter (state tables, this game index 79)  // mua-nx: Katamari sub_824DCFC0, render state 79 setter: table 0x82892018 record 69 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246DD78, render state 79 setter, Gold state table record 79
BANJO_RENUT_HOOK(sub_824862C0, SetRenderStateHook<80>);  // D3DDevice_SetRenderState_HighPrecisionBlendEnable3  // katamari-nx: N&B sub_826362C0, render state 80 setter (state tables, this game index 80)  // mua-nx: Katamari sub_824DD070, render state 80 setter: table 0x82892018 record 70 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246DE28, render state 80 setter, Gold state table record 80
BANJO_RENUT_HOOK(sub_82486418, SetRenderStateHook<81>);  // D3DDevice_SetRenderState_HalfPixelOffset  // katamari-nx: N&B sub_82636400, render state 81 setter (state tables, this game index 81)  // mua-nx: Katamari sub_824DD1C8, render state 81 setter: table 0x82892018 record 71 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246DF80, render state 81 setter, Gold state table record 81
BANJO_RENUT_HOOK(sub_82486450, SetRenderStateHook<82>);  // D3DDevice_SetRenderState_PrimitiveResetEnable  // katamari-nx: N&B sub_82636438, render state 82 setter (state tables, this game index 82)  // mua-nx: Katamari sub_824DD200, render state 82 setter: table 0x82892018 record 72 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246DFB8, render state 82 setter, Gold state table record 82
BANJO_RENUT_HOOK(sub_82486480, SetRenderStateHook<83>);  // D3DDevice_SetRenderState_PrimitiveResetIndex  // katamari-nx: N&B sub_82636468, render state 83 setter (state tables, this game index 83)  // mua-nx: Katamari sub_824DD230, render state 83 setter: table 0x82892018 record 73 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246DFE8, render state 83 setter, Gold state table record 83
BANJO_RENUT_HOOK(sub_824864A8, SetRenderStateHook<84>);  // D3DDevice_SetRenderState_AlphaToMaskEnable  // katamari-nx: N&B sub_82636490, render state 84 setter (state tables, this game index 84)  // mua-nx: Katamari sub_824DD258, render state 84 setter: table 0x82892018 record 74 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246E008, render state 84 setter, Gold state table record 84
BANJO_RENUT_HOOK(sub_824864D8, SetRenderStateHook<85>);  // D3DDevice_SetRenderState_AlphaToMaskOffsets  // katamari-nx: N&B sub_826364C0, render state 85 setter (state tables, this game index 85)  // mua-nx: Katamari sub_824DD288, render state 85 setter: table 0x82892018 record 75 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246E038, render state 85 setter, Gold state table record 85
BANJO_RENUT_HOOK(sub_82486510, SetRenderStateHook<86>);  // D3DDevice_SetRenderState_GuardBand_X  // katamari-nx: N&B sub_826364E8, render state 86 setter (state tables, this game index 86)  // mua-nx: Katamari sub_824DD2C0, render state 86 setter: table 0x82892018 record 76 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246E070, render state 86 setter, Gold state table record 86
BANJO_RENUT_HOOK(sub_82486540, SetRenderStateHook<87>);  // D3DDevice_SetRenderState_GuardBand_Y  // katamari-nx: N&B sub_82636518, render state 87 setter (state tables, this game index 87)  // mua-nx: Katamari sub_824DD2F0, render state 87 setter: table 0x82892018 record 77 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246E0A0, render state 87 setter, Gold state table record 87
BANJO_RENUT_HOOK(sub_82486570, SetRenderStateHook<88>);  // D3DDevice_SetRenderState_DiscardBand_X  // katamari-nx: N&B sub_82636548, render state 88 setter (state tables, this game index 88)  // mua-nx: Katamari sub_824DD320, render state 88 setter: table 0x82892018 record 78 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246E0D0, render state 88 setter, Gold state table record 88
BANJO_RENUT_HOOK(sub_82486598, SetRenderStateHook<89>);  // D3DDevice_SetRenderState_DiscardBand_Y  // katamari-nx: N&B sub_82636570, render state 89 setter (state tables, this game index 89)  // mua-nx: Katamari sub_824DD348, render state 89 setter: table 0x82892018 record 79 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246E0F8, render state 89 setter, Gold state table record 89
BANJO_RENUT_HOOK(sub_82486660, SetRenderStateHook<90>);  // D3DDevice_SetRenderState_HiStencilEnable  // katamari-nx: N&B sub_826365E0, render state 90 setter (state tables, this game index 90)  // mua-nx: Katamari sub_824DD410, render state 90 setter: table 0x82892018 record 80 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246E160, render state 90 setter, Gold state table record 90
BANJO_RENUT_HOOK(sub_82486690, SetRenderStateHook<91>);  // D3DDevice_SetRenderState_HiStencilWriteEnable  // katamari-nx: N&B sub_82636610, render state 91 setter (state tables, this game index 91)  // mua-nx: Katamari sub_824DD440, render state 91 setter: table 0x82892018 record 81 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246E190, render state 91 setter, Gold state table record 91
BANJO_RENUT_HOOK(sub_824866C0, SetRenderStateHook<92>);  // D3DDevice_SetRenderState_HiStencilFunc  // katamari-nx: N&B sub_82636640, render state 92 setter (state tables, this game index 92)  // mua-nx: Katamari sub_824DD470, render state 92 setter: table 0x82892018 record 82 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246E1C0, render state 92 setter, Gold state table record 92
BANJO_RENUT_HOOK(sub_824866F0, SetRenderStateHook<93>);  // D3DDevice_SetRenderState_HiStencilRef  // katamari-nx: N&B sub_82636670, render state 93 setter (state tables, this game index 93)  // mua-nx: Katamari sub_824DD4A0, render state 93 setter: table 0x82892018 record 83 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246E1F0, render state 93 setter, Gold state table record 93
BANJO_RENUT_HOOK(sub_82486710, SetRenderStateHook<94>);  // D3DDevice_SetRenderState_PresentInterval  // katamari-nx: N&B sub_82636690, render state 94 setter (state tables, this game index 94)  // mua-nx: Katamari sub_824DD4C0, render state 94 setter: table 0x82892018 record 84 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246E210, render state 94 setter, Gold state table record 94
BANJO_RENUT_HOOK(sub_82486720, SetRenderStateHook<95>);  // D3DDevice_SetRenderState_PresentImmediateThreshold  // katamari-nx: N&B sub_826366A0, render state 95 setter (state tables, this game index 95)  // mua-nx: Katamari sub_824DD4D0, render state 95 setter: table 0x82892018 record 85 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246E220, render state 95 setter, Gold state table record 95
BANJO_RENUT_HOOK(sub_824865C8, SetRenderStateHook<96>);  // D3DDevice_SetRenderState_HiZEnable  // katamari-nx: N&B sub_826365A0, render state 96 setter (state tables, this game index 96)  // mua-nx: Katamari sub_824DD378, render state 96 setter: table 0x82892018 record 86 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246E128, render state 96 setter, Gold state table record 96
BANJO_RENUT_HOOK(sub_824865F8, SetRenderStateHook<97>);  // D3DDevice_SetRenderState_HiZWriteEnable  // katamari-nx: N&B sub_82257938, render state 97 setter (state tables, this game index 97)  // mua-nx: not hooked (render state 97 setter: table record 87 of TFU-nx-ult (the base's state N is record N-10) has no counterpar...)  // gold: render state 97 setter, Gold state table record 97 (none at XDK 2.0.3424)
BANJO_RENUT_HOOK(sub_824854A0, SetRenderStateHook<98>);  // D3DDevice_SetRenderState_LastPixel  // katamari-nx: N&B sub_82635660, render state 98 setter (state tables, this game index 98)  // mua-nx: not hooked (render state 98 setter: table record 88 of TFU-nx-ult (the base's state N is record N-10) has no counterpar...)  // gold: render state 98 setter, Gold state table record 98 (none at XDK 2.0.3424)
BANJO_RENUT_HOOK(sub_824854D8, SetRenderStateHook<99>);  // D3DDevice_SetRenderState_LineWidth  // katamari-nx: N&B sub_82635698, render state 99 setter (state tables, this game index 99)  // mua-nx: not hooked (render state 99 setter: table record 89 of TFU-nx-ult (the base's state N is record N-10) has no counterpar...)  // gold: render state 99 setter, Gold state table record 99 (none at XDK 2.0.3424)
BANJO_RENUT_UNHOOKED_HOOK(sub_824DC2C8, SetRenderStateHook<100>);  // D3DDevice_SetRenderState_Buffer2Frames  // katamari-nx: N&B sub_82635710, render state 100 setter (state tables, this game index 100)  // mua-nx: not hooked (render state 100 setter: table record 90 of TFU-nx-ult (the base's state N is record N-10) has no counterpa...)

// Sampler states, by their index in N&B's table (off_82E50BD0).
BANJO_RENUT_HOOK(sub_82486E70, SetSamplerStateHook<0>);  // D3DDevice_SetSamplerState_AddressU  // katamari-nx: N&B sub_8224B2C0, sampler state 0 setter (state tables, this game index 0)  // mua-nx: Katamari sub_824DDC30, sampler state 0 setter: table 0x82892430 record 0 (default 0x00000000; paired with TFU 6534 by defaults, 87...  // gold: base sub_8246E970, sampler state 0 setter, Gold sampler table record 0
BANJO_RENUT_HOOK(sub_82486EC0, SetSamplerStateHook<1>);  // D3DDevice_SetSamplerState_AddressV  // katamari-nx: N&B sub_821DB8C8, sampler state 1 setter (state tables, this game index 1)  // mua-nx: Katamari sub_824DDC80, sampler state 1 setter: table 0x82892430 record 1 (default 0x00000000; paired with TFU 6534 by defaults, 87...  // gold: base sub_8246E9C0, sampler state 1 setter, Gold sampler table record 1
BANJO_RENUT_HOOK(sub_82486F10, SetSamplerStateHook<2>);  // D3DDevice_SetSamplerState_AddressW  // katamari-nx: N&B sub_82636C30, sampler state 2 setter (state tables, this game index 2)  // mua-nx: Katamari sub_824DDCD0, sampler state 2 setter: table 0x82892430 record 2 (default 0x00000000; paired with TFU 6534 by defaults, 87...  // gold: base sub_8246EA10, sampler state 2 setter, Gold sampler table record 2
BANJO_RENUT_HOOK(sub_82486E00, SetSamplerStateHook<3>);  // D3DDevice_SetSamplerState_BorderColor  // katamari-nx: N&B sub_82636B90, sampler state 3 setter (state tables, this game index 3)  // mua-nx: Katamari sub_824DDBC0, sampler state 3 setter: table 0x82892430 record 3 (default 0x00000000; paired with TFU 6534 by defaults, 87...  // gold: base sub_8246E900, sampler state 3 setter, Gold sampler table record 3
BANJO_RENUT_HOOK(sub_824868C8, SetSamplerStateHook<4>);  // D3DDevice_SetSamplerState_MagFilter  // katamari-nx: N&B sub_821FE308, sampler state 4 setter (state tables, this game index 4)  // mua-nx: Katamari sub_824DD680, sampler state 4 setter: table 0x82892430 record 4 (default 0x00000000; paired with TFU 6534 by defaults, 87...  // gold: base sub_8246E3C8, sampler state 4 setter, Gold sampler table record 4
BANJO_RENUT_HOOK(sub_82486740, SetSamplerStateHook<5>);  // D3DDevice_SetSamplerState_MinFilter  // katamari-nx: N&B sub_821FE3D0, sampler state 5 setter (state tables, this game index 5)  // mua-nx: Katamari sub_824DD4F0, sampler state 5 setter: table 0x82892430 record 5 (default 0x00000000; paired with TFU 6534 by defaults, 87...  // gold: base sub_8246E240, sampler state 5 setter, Gold sampler table record 5
BANJO_RENUT_HOOK(sub_82486A50, SetSamplerStateHook<6>);  // D3DDevice_SetSamplerState_MipFilter  // katamari-nx: N&B sub_8225D108, sampler state 6 setter (state tables, this game index 6)  // mua-nx: Katamari sub_824DD810, sampler state 6 setter: table 0x82892430 record 6 (default 0x00000002; paired with TFU 6534 by defaults, 87...  // gold: base sub_8246E550, sampler state 6 setter, Gold sampler table record 6
BANJO_RENUT_HOOK(sub_82486C60, SetSamplerStateHook<7>);  // D3DDevice_SetSamplerState_MipMapLodBias  // katamari-nx: N&B sub_82636A58, sampler state 7 setter (state tables, this game index 7)  // mua-nx: Katamari sub_824DDA20, sampler state 7 setter: table 0x82892430 record 7 (default 0x00000000; paired with TFU 6534 by defaults, 87...  // gold: base sub_8246E760, sampler state 7 setter, Gold sampler table record 7
BANJO_RENUT_HOOK(sub_82486D00, SetSamplerStateHook<8>);  // D3DDevice_SetSamplerState_MaxMipLevel  // katamari-nx: N&B sub_821FE6D8, sampler state 8 setter (state tables, this game index 8)  // mua-nx: Katamari sub_824DDAC0, sampler state 8 setter: table 0x82892430 record 8 (default 0x00000000; paired with TFU 6534 by defaults, 87...  // gold: base sub_8246E800, sampler state 8 setter, Gold sampler table record 8
BANJO_RENUT_HOOK(sub_82486B40, SetSamplerStateHook<9>);  // D3DDevice_SetSamplerState_MaxAnisotropy  // katamari-nx: N&B sub_82636938, sampler state 9 setter (state tables, this game index 9)  // mua-nx: Katamari sub_824DD900, sampler state 9 setter: table 0x82892430 record 9 (default 0x00000001; paired with TFU 6534 by defaults, 87...  // gold: base sub_8246E640, sampler state 9 setter, Gold sampler table record 9
BANJO_RENUT_HOOK(sub_824869B8, SetSamplerStateHook<10>);  // D3DDevice_SetSamplerState_MagFilterZ  // katamari-nx: N&B sub_826367D8, sampler state 10 setter (state tables, this game index 10)  // mua-nx: Katamari sub_824DD778, sampler state 10 setter: table 0x82892430 record 10 (default 0x00000000; paired with TFU 6534 by defaults, ...  // gold: base sub_8246E4B8, sampler state 10 setter, Gold sampler table record 10
BANJO_RENUT_HOOK(sub_82486830, SetSamplerStateHook<11>);  // D3DDevice_SetSamplerState_MinFilterZ  // katamari-nx: N&B sub_826366F8, sampler state 11 setter (state tables, this game index 11)  // mua-nx: Katamari sub_824DD5E8, sampler state 11 setter: table 0x82892430 record 11 (default 0x00000000; paired with TFU 6534 by defaults, ...  // gold: base sub_8246E330, sampler state 11 setter, Gold sampler table record 11
BANJO_RENUT_HOOK(sub_82486AA8, SetSamplerStateHook<12>);  // D3DDevice_SetSamplerState_SeparateZFilterEnable  // katamari-nx: N&B sub_82636890, sampler state 12 setter (state tables, this game index 12)  // mua-nx: Katamari sub_824DD868, sampler state 12 setter: table 0x82892430 record 12 (default 0x00000000; paired with TFU 6534 by defaults, ...  // gold: base sub_8246E5A8, sampler state 12 setter, Gold sampler table record 12
BANJO_RENUT_HOOK(sub_82486D80, SetSamplerStateHook<13>);  // D3DDevice_SetSamplerState_MinMipLevel  // katamari-nx: N&B sub_82636B10, sampler state 13 setter (state tables, this game index 13)  // mua-nx: Katamari sub_824DDB40, sampler state 13 setter: table 0x82892430 record 13 (default 0x0000000D; paired with TFU 6534 by defaults, ...  // gold: base sub_8246E880, sampler state 13 setter, Gold sampler table record 13
BANJO_RENUT_HOOK(sub_82486F60, SetSamplerStateHook<14>);  // D3DDevice_SetSamplerState_TrilinearThreshold  // katamari-nx: N&B sub_82636C80, sampler state 14 setter (state tables, this game index 14)  // mua-nx: Katamari sub_824DDD20, sampler state 14 setter: table 0x82892430 record 14 (default 0x00000000; paired with TFU 6534 by defaults, ...  // gold: base sub_8246EA60, sampler state 14 setter, Gold sampler table record 14
BANJO_RENUT_HOOK(sub_82486BB8, SetSamplerStateHook<15>);  // D3DDevice_SetSamplerState_AnisotropyBias  // katamari-nx: N&B sub_826369B0, sampler state 15 setter (state tables, this game index 15)  // mua-nx: Katamari sub_824DD978, sampler state 15 setter: table 0x82892430 record 15 (default 0x00000000; paired with TFU 6534 by defaults, ...  // gold: base sub_8246E6B8, sampler state 15 setter, Gold sampler table record 15
BANJO_RENUT_HOOK(sub_82486FB8, SetSamplerStateHook<16>);  // D3DDevice_SetSamplerState_HGradientExpBias  // katamari-nx: N&B sub_82636CD8, sampler state 16 setter (state tables, this game index 16)  // mua-nx: Katamari sub_824DDD78, sampler state 16 setter: table 0x82892430 record 16 (default 0x00000000; paired with TFU 6534 by defaults, ...  // gold: base sub_8246EAB8, sampler state 16 setter, Gold sampler table record 16
BANJO_RENUT_HOOK(sub_82487010, SetSamplerStateHook<17>);  // D3DDevice_SetSamplerState_VGradientExpBias  // katamari-nx: N&B sub_82636D30, sampler state 17 setter (state tables, this game index 17)  // mua-nx: Katamari sub_824DDDD0, sampler state 17 setter: table 0x82892430 record 17 (default 0x00000000; paired with TFU 6534 by defaults, ...  // gold: base sub_8246EB10, sampler state 17 setter, Gold sampler table record 17
BANJO_RENUT_HOOK(sub_82487068, SetSamplerStateHook<18>);  // D3DDevice_SetSamplerState_WhiteBorderColorW  // katamari-nx: N&B sub_82636D88, sampler state 18 setter (state tables, this game index 18)  // mua-nx: Katamari sub_824DDE28, sampler state 18 setter: table 0x82892430 record 18 (default 0x00000000; paired with TFU 6534 by defaults, ...  // gold: base sub_8246EB68, sampler state 18 setter, Gold sampler table record 18
BANJO_RENUT_HOOK(sub_824870C0, SetSamplerStateHook<19>);  // D3DDevice_SetSamplerState_PointBorderEnable  // katamari-nx: N&B sub_82636DE0, sampler state 19 setter (state tables, this game index 19)  // mua-nx: Katamari sub_824DDE80, sampler state 19 setter: table 0x82892430 record 19 (default 0x00000001; paired with TFU 6534 by defaults, ...  // gold: base sub_8246EBC0, sampler state 19 setter, Gold sampler table record 19

BANJO_RENUT_HOOK(sub_8248A0A0, D3DDevice_SetTexture_hook);  // D3DDevice_SetTexture  // katamari-nx: N&B sub_821FE558, signature 0.82 (next 0.39)  // mua-nx: Katamari sub_824D2640, D3DDevice_SetTexture: shape 0.79 to TFU-nx-ult's D3DDevice_SetTexture_hook 822DC378 (next 8246EF10 0.58). C...  // gold: base sub_824719D0, map skeleton; fields 1.00, addi r11,r4,3102 by hand
BANJO_RENUT_UNHOOKED_HOOK(sub_824A3D40, D3DDevice_SetTexture_hook);  // D3DDevice_SetTexture_Inline  // katamari-nx: N&B sub_82BF2578, signature 1.00 (next 0.71)  // mua-nx: not hooked (D3DDevice_SetTexture_Inline: Katamari's inline copy of SetTexture in its game code (sub_824A3D40); this gam...)
BANJO_RENUT_HOOK(sub_82487220, D3DDevice_SetStreamSource_hook);  // D3DDevice_SetStreamSource  // katamari-nx: N&B sub_821F9438, signature 0.83 (next 0.38)  // mua-nx: Katamari sub_824DDFE0, D3DDevice_SetStreamSource: shape 0.97 to TFU-nx-ult's D3DDevice_SetStreamSource_hook 822D72B0 (next 8246F0C...  // gold: base sub_8246EF10, map changed; fields 1.00, (n+3081)*4 by hand
BANJO_RENUT_HOOK(sub_824873C8, D3DDevice_SetIndices_hook);  // D3DDevice_SetIndices  // katamari-nx: N&B sub_821DE438, signature 0.76 (next 0.34)  // mua-nx: Katamari sub_824DE188, D3DDevice_SetIndices: shape 1.00 to TFU-nx-ult's D3DDevice_SetIndices_hook 822D7458 (next 8248E5B8 0.64)  // gold: base sub_8246F0C0, map shape, fields 1.00 (D3DDevice_SetIndices_hook)
BANJO_RENUT_HOOK(sub_8248F378, D3DDevice_SetVertexDeclaration_hook);  // D3DDevice_SetVertexDeclaration  // katamari-nx: N&B sub_821D5060, D3DDevice_SetVertexDeclaration: 5 instructions, VertexDeclaration +11812 (N&B +11824); sig 0.67/0.43  // mua-nx: Katamari sub_824D4B48, D3DDevice_SetVertexDeclaration: by link order between SetVertexShader's AddRef stub 82476690 and the declar...  // gold: base sub_824766D8, map changed; stw r4,11684 by hand
BANJO_RENUT_HOOK(sub_824876F8, D3DDevice_SetViewport_hook);  // D3DDevice_SetViewport  // katamari-nx: N&B sub_821F2090, D3DDevice_SetViewport: sig 0.63/0.30  // mua-nx: Katamari sub_824DE730, D3DDevice_SetViewport: reads r4 as a D3DVIEWPORT9 pointer (lwz 0/4/8/12 for X, Y, Width, Height, lfs 16/20 ...  // gold: base sub_8246ECE8, SetViewport: stores x, y, w, h, z at 0x30E0-0x30F4 and 0 at 0x30F8 (fields 0.95)
BANJO_RENUT_UNHOOKED_HOOK(sub_824DE4B8, D3D_SetViewport_hook);  // D3D_SetViewport  // katamari-nx: N&B sub_821F2110, D3D_SetViewport: sig 0.64/0.27  // mua-nx: not hooked (D3D_SetViewport: the float form is inline in D3DDevice_SetViewport 8246ECE8 at this XDK (the 0.68 shape mat...)
BANJO_RENUT_HOOK(sub_82487120, D3DDevice_SetScissorRect_hook);  // D3DDevice_SetScissorRect  // katamari-nx: N&B sub_821F2368, D3DDevice_SetScissorRect: Present's tail calls it; sig 0.49/0.24  // mua-nx: Katamari sub_824DDEE0, D3DDevice_SetScissorRect: shape 0.75 to TFU-nx-ult's D3DDevice_SetScissorRect_hook 822D71B0 (next 8248D5A0 ...  // gold: base sub_8246EC20, map changed; scissor 0x30FC-0x3108 by hand
BANJO_RENUT_HOOK(sub_82484B48, D3D_SetSurfaceClip_hook);  // D3D_SetSurfaceClip  // katamari-nx: N&B sub_821F2460, signature 0.83 (next 0.37)  // mua-nx: Katamari sub_824DB8C8, D3D_SetSurfaceClip: shape 1.00 to TFU-nx-ult's D3D_SetSurfaceClip_hook 822D4B98 (next 824862A8 0.72)  // gold: base sub_8246C718, map shape, fields 1.00 (D3D_SetSurfaceClip_hook)
BANJO_RENUT_HOOK(sub_82487AA8, D3DDevice_SetRenderTarget_hook);  // D3DDevice_SetRenderTarget  // katamari-nx: N&B sub_82248BD0, D3DDevice_SetRenderTarget: InitializePresentationParameters calls it after CreateSurface, as N&B's; sig 0.62/0.31  // mua-nx: Katamari sub_824DE868, D3DDevice_SetRenderTarget: shape 0.89 to TFU-nx-ult's D3DDevice_SetRenderTarget_hook 822D7C00 (next 82473C6...  // gold: base sub_8246F418, map doubtful; fields 0.93
BANJO_RENUT_HOOK(sub_82487DD0, D3DDevice_SetDepthStencilSurface_hook);  // D3DDevice_SetDepthStencilSurface  // katamari-nx: N&B sub_82248FB0, D3DDevice_SetDepthStencilSurface: likewise after the depth surface; sig 0.71/0.30  // mua-nx: Katamari sub_824DEBD0, D3DDevice_SetDepthStencilSurface: shape 0.87 to TFU-nx-ult's D3DDevice_SetDepthStencilSurface_hook 822D7F68...  // gold: base sub_8246F748, map doubtful; fields 0.93
BANJO_RENUT_HOOK(sub_82487A10, D3D_SetSurfaceInfo_hook);  // D3D_SetSurfaceInfo  // katamari-nx: N&B sub_82248F20, D3D_SetSurfaceInfo: sig 0.57/0.19; full viewport 0x820FAEB4  // mua-nx: Katamari sub_824DE7D0, D3D_SetSurfaceInfo: shape 1.00 to TFU-nx-ult's D3D_SetSurfaceInfo_hook 822D7B68 (next 8247A830 0.41)  // gold: base sub_8246F370, SetSurfaceInfo (unpaired): callers 2/2
BANJO_RENUT_HOOK(sub_824A1478, D3DDevice_SetPredication_hook);  // D3DDevice_SetPredication  // katamari-nx: N&B sub_821F9A48, D3DDevice_SetPredication: sig 0.69 (SetCommandBufferPredication's best is the same function at 0.63: XDK 2.0.5632 has one)  // mua-nx: Katamari sub_824EFA58, D3DDevice_SetPredication: calls KickOff sub_82472E98 only, as TFU's SetPredication 822F3570 calls its KickO...  // gold: base sub_8248A878, SetPredication (the map's 824A5A80 is ClearF): callers include the three tiling functions; fields 0x3098->0...
BANJO_RENUT_UNHOOKED_HOOK_SHARED(sub_826411C0, D3DDevice_SetCommandBufferPredication_hook);  // D3DDevice_SetCommandBufferPredication  // katamari-nx: not hooked (D3DDevice_SetCommandBufferPredication: see SetPredication)
BANJO_RENUT_HOOK(sub_8248F470, D3DDevice_SetShaderGPRAllocation_hook);  // D3DDevice_SetShaderGPRAllocation  // katamari-nx: N&B sub_821EFD38, signature 0.78 (next 0.30)  // mua-nx: Katamari sub_824D4CD8, D3DDevice_SetShaderGPRAllocation: packs r5 / r6 (vertex and pixel counts) into device+0x2A28, writes the 0x...  // gold: base sub_824767D8, map changed; callers 4/4, 0x2A28 read in both
BANJO_RENUT_UNHOOKED_HOOK(sub_824D3FE0, D3D_CleanupGprAllocationSetup_hook);  // D3D_CleanupGprAllocationSetup  // katamari-nx: N&B sub_82637208, signature 0.98 (next 0.13)  // mua-nx: not hooked (D3D_CleanupGprAllocationSetup: not a separate small function here; SetShaderGPRAllocation's callee sub_8248...)
BANJO_RENUT_HOOK(sub_82495898, D3DDevice_SetScreenExtentQueryMode_hook);  // D3DDevice_SetScreenExtentQueryMode  // katamari-nx: N&B sub_826414C0, signature 1.00 (next 0.75)  // mua-nx: Katamari sub_824E67C8, D3DDevice_SetScreenExtentQueryMode: shape 1.00 to TFU-nx-ult's D3DDevice_SetScreenExtentQueryMode_hook 822D...  // gold: base sub_8247CB38, map shape, fields 1.00 (D3DDevice_SetScreenExtentQueryMode_hook)
BANJO_RENUT_HOOK(sub_82484980, D3DDevice_UnsetAll_hook);  // D3DDevice_UnsetAll  // katamari-nx: N&B sub_82634C10, signature 0.81 (next 0.34)  // mua-nx: Katamari sub_824D0488, D3DDevice_UnsetAll: shape 1.00 to TFU-nx-ult's D3DDevice_UnsetAll_hook 822D85F8 (next 8248D3E0 0.52)  // gold: base sub_8246C550, map shape, fields 1.00 (D3DDevice_UnsetAll_hook)
BANJO_RENUT_HOOK(sub_82487600, D3D_ResetAllState_hook);  // D3D_ResetAllState  // katamari-nx: N&B sub_82255C98, D3D_ResetAllState: sig 0.73/0.33; the device init sub_824E18D0 calls it last  // mua-nx: Katamari sub_824DE3C0, D3D_ResetAllState: shape 0.94 to TFU-nx-ult's D3D_ResetAllState_hook 822D7758 (next 82473100 0.57)  // gold: base sub_8246F278, map changed; fields 1.00
BANJO_RENUT_UNHOOKED_HOOK_SHARED(sub_82634B90, D3D_InvalidateConstants_hook);  // D3D_InvalidateConstants  // katamari-nx: not hooked (D3D_InvalidateConstants: ambiguous (0.65 / 0.61))
BANJO_RENUT_HOOK(sub_8248B7E0, D3DDevice_BlockUntilIdle_hook);  // D3DDevice_BlockUntilIdle  // katamari-nx: N&B sub_82640010, signature 0.87 (next 0.63)  // mua-nx: Katamari sub_824E0518, D3DDevice_BlockUntilIdle: shape 1.00 to TFU-nx-ult's D3DDevice_BlockUntilIdle_hook 822D9E70 (next 82473030 ...  // gold: base sub_82473100, map shape, fields 1.00 (D3DDevice_BlockUntilIdle_hook)
// Through a thunk (j_D3DDevice_SetRenderTarget 0x82636EC8).
BANJO_RENUT_UNHOOKED_HOOK(sub_82636EC8, D3DDevice_SetRenderTarget_hook);  // D3DDevice_SetRenderTarget_Thunk  // katamari-nx: not hooked (signature too weak or ambiguous (sub_8257F318 1.00, next 1.00))
BANJO_RENUT_UNHOOKED_HOOK(sub_82636ED0, D3DDevice_GetRenderTarget_hook);  // D3DDevice_GetRenderTarget  // katamari-nx: not hooked (signature too weak or ambiguous (sub_824B12B8 0.63, next 0.63))
BANJO_RENUT_UNHOOKED_HOOK(sub_82636F10, D3DDevice_GetDepthStencilSurface_hook);  // D3DDevice_GetDepthStencilSurface  // katamari-nx: not hooked (signature too weak or ambiguous (sub_824B12B8 0.69, next 0.69))
BANJO_RENUT_UNHOOKED_HOOK(sub_82636E40, D3DDevice_GetStreamSource_hook);  // D3DDevice_GetStreamSource  // katamari-nx: not hooked (signature too weak or ambiguous (sub_824DE100 0.56, next 0.42))
BANJO_RENUT_UNHOOKED_HOOK(sub_82244B18, D3DDevice_GetViewport_hook);  // D3DDevice_GetViewport  // katamari-nx: not hooked (signature too weak or ambiguous (sub_824DC1A0 0.20, next 0.11))
BANJO_RENUT_UNHOOKED_HOOK(sub_826370E8, D3DDevice_SetClipPlane_hook);  // D3DDevice_SetClipPlane  // katamari-nx: not hooked (signature too weak or ambiguous (sub_824D5048 0.34, next 0.33))
BANJO_RENUT_UNHOOKED_HOOK(sub_82637138, D3DDevice_SetVertexFetchConstant_hook);  // D3DDevice_SetVertexFetchConstant  // katamari-nx: not hooked (signature too weak or ambiguous (sub_824DE100 0.38, next 0.29))
BANJO_RENUT_HOOK(sub_8248ECA0, D3DDevice_SetVertexShaderConstantB_hook);  // D3DDevice_SetVertexShaderConstantB  // katamari-nx: N&B sub_821F0B40, signature 0.84 (next 0.77)  // mua-nx: Katamari sub_824D4470, D3DDevice_SetVertexShaderConstantB: shape 0.91 with its twin sub_82476078; the first by link order, as in TFU  // gold: base sub_82476020, map changed; callers 5/5
BANJO_RENUT_HOOK(sub_8248ED00, D3DDevice_SetPixelShaderConstantB_hook);  // D3DDevice_SetPixelShaderConstantB  // katamari-nx: N&B sub_82237208, signature 0.84 (next 0.77)  // mua-nx: Katamari sub_824D44D0, D3DDevice_SetPixelShaderConstantB: shape 0.91; the second of the twin pair, as in TFU  // gold: base sub_82476078, map changed; callers 5/5
BANJO_RENUT_UNHOOKED_HOOK(sub_826374B0, D3DDevice_SetVertexShaderConstantI_hook);  // D3DDevice_SetVertexShaderConstantI  // katamari-nx: not hooked (signature too weak or ambiguous (sub_824D4588 0.33, next 0.33))
BANJO_RENUT_UNHOOKED_HOOK(sub_82637500, D3DDevice_SetPixelShaderConstantI_hook);  // D3DDevice_SetPixelShaderConstantI  // katamari-nx: not hooked (signature too weak or ambiguous (sub_824D4588 0.33, next 0.33))
BANJO_RENUT_HOOK(sub_82674B28, D3DDevice_EndIndexedVertices_hook);  // mua-nx: this game's address (2026-12-04): XDK 2.0.3424 ends both Begin*Vertices forms with a called EndVertices (8265A168: m_pRing +0x28 = [+0x3314]; callers sub_824E6350 / sub_824E6500), as dmc_devil-nx's XDK does  // gold: base sub_8265A168, map shape, fields 1.00 (D3DDevice_EndIndexedVertices_hook)

// Render state getters, by their index in N&B's table (off_82E506F0, field 0).
BANJO_RENUT_HOOK(sub_82485580, GetRenderStateHook<10>);  // D3DDevice_GetRenderState_ZEnable  // katamari-nx: N&B sub_82635778, render state 10 getter (state tables, this game index 10)  // mua-nx: Katamari sub_824DC330, render state 10 getter: table 0x82892018 record 0 (the base's state N is table record N-10, as TFU-nx-ult's...  // gold: base sub_8246D0B0, render state 10 getter, Gold state table record 10
BANJO_RENUT_HOOK(sub_824855E0, GetRenderStateHook<11>);  // D3DDevice_GetRenderState_ZFunc  // katamari-nx: N&B sub_826357B0, render state 11 getter (state tables, this game index 11)  // mua-nx: Katamari sub_824DC390, render state 11 getter: table 0x82892018 record 1 (the base's state N is table record N-10, as TFU-nx-ult's...  // gold: base sub_8246D118, render state 11 getter, Gold state table record 11
BANJO_RENUT_HOOK(sub_824855A8, GetRenderStateHook<12>);  // D3DDevice_GetRenderState_ZWriteEnable  // katamari-nx: N&B sub_826357A0, render state 12 getter (state tables, this game index 12)  // mua-nx: Katamari sub_824DC358, render state 12 getter: table 0x82892018 record 2 (the base's state N is table record N-10, as TFU-nx-ult's...  // gold: base sub_8246D0D8, render state 12 getter, Gold state table record 12
BANJO_RENUT_HOOK(sub_82484E78, GetRenderStateHook<13>);  // D3DDevice_GetRenderState_FillMode  // katamari-nx: N&B sub_82635488, render state 13 getter (state tables, this game index 13)  // mua-nx: Katamari sub_824DBBF8, render state 13 getter: table 0x82892018 record 3 (the base's state N is table record N-10, as TFU-nx-ult's...  // gold: base sub_8246CA48, render state 13 getter, Gold state table record 13
BANJO_RENUT_HOOK(sub_82484E48, GetRenderStateHook<14>);  // D3DDevice_GetRenderState_CullMode  // katamari-nx: N&B sub_82635478, render state 14 getter (state tables, this game index 14)  // mua-nx: Katamari sub_824DBBC8, render state 14 getter: table 0x82892018 record 4 (the base's state N is table record N-10, as TFU-nx-ult's...  // gold: base sub_8246CA18, render state 14 getter, Gold state table record 14
BANJO_RENUT_HOOK(sub_82484F40, GetRenderStateHook<15>);  // D3DDevice_GetRenderState_AlphaBlendEnable  // katamari-nx: N&B sub_826354D0, render state 15 getter (state tables, this game index 15)  // mua-nx: Katamari sub_824DBCC0, render state 15 getter: table 0x82892018 record 5 (the base's state N is table record N-10, as TFU-nx-ult's...  // gold: base sub_8246CB18, render state 15 getter, Gold state table record 15
BANJO_RENUT_HOOK(sub_824852D8, GetRenderStateHook<16>);  // D3DDevice_GetRenderState_SeparateAlphaBlendEnable  // katamari-nx: N&B sub_82635540, render state 16 getter (state tables, this game index 16)  // mua-nx: Katamari sub_824DC058, render state 16 getter: table 0x82892018 record 6 (the base's state N is table record N-10, as TFU-nx-ult's...  // gold: base sub_8246CEB0, render state 16 getter, Gold state table record 16
BANJO_RENUT_HOOK(sub_82485420, GetRenderStateHook<17>);  // D3DDevice_GetRenderState_BlendFactor  // katamari-nx: N&B sub_826355E8, render state 17 getter (state tables, this game index 17)  // mua-nx: Katamari sub_824DC1A0, render state 17 getter: table 0x82892018 record 7 (the base's state N is table record N-10, as TFU-nx-ult's...  // gold: base sub_8246CFF0, render state 17 getter, Gold state table record 17
BANJO_RENUT_HOOK(sub_82485060, GetRenderStateHook<18>);  // D3DDevice_GetRenderState_SrcBlend  // katamari-nx: N&B sub_826354F0, render state 18 getter (state tables, this game index 18)  // mua-nx: Katamari sub_824DBDE0, render state 18 getter: table 0x82892018 record 8 (the base's state N is table record N-10, as TFU-nx-ult's...  // gold: base sub_8246CC38, render state 18 getter, Gold state table record 18
BANJO_RENUT_HOOK(sub_824850F0, GetRenderStateHook<19>);  // D3DDevice_GetRenderState_DestBlend  // katamari-nx: N&B sub_82635500, render state 19 getter (state tables, this game index 19)  // mua-nx: Katamari sub_824DBE70, render state 19 getter: table 0x82892018 record 9 (the base's state N is table record N-10, as TFU-nx-ult's...  // gold: base sub_8246CCC8, render state 19 getter, Gold state table record 19
BANJO_RENUT_HOOK(sub_82484FD0, GetRenderStateHook<20>);  // D3DDevice_GetRenderState_BlendOp  // katamari-nx: N&B sub_826354E0, render state 20 getter (state tables, this game index 20)  // mua-nx: Katamari sub_824DBD50, render state 20 getter: table 0x82892018 record 10 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246CBA8, render state 20 getter, Gold state table record 20
BANJO_RENUT_HOOK(sub_824851D0, GetRenderStateHook<21>);  // D3DDevice_GetRenderState_SrcBlendAlpha  // katamari-nx: N&B sub_82635520, render state 21 getter (state tables, this game index 21)  // mua-nx: Katamari sub_824DBF50, render state 21 getter: table 0x82892018 record 11 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246CDA8, render state 21 getter, Gold state table record 21
BANJO_RENUT_HOOK(sub_82485240, GetRenderStateHook<22>);  // D3DDevice_GetRenderState_DestBlendAlpha  // katamari-nx: N&B sub_82635530, render state 22 getter (state tables, this game index 22)  // mua-nx: Katamari sub_824DBFC0, render state 22 getter: table 0x82892018 record 12 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246CE18, render state 22 getter, Gold state table record 22
BANJO_RENUT_HOOK(sub_82485160, GetRenderStateHook<23>);  // D3DDevice_GetRenderState_BlendOpAlpha  // katamari-nx: N&B sub_82635510, render state 23 getter (state tables, this game index 23)  // mua-nx: Katamari sub_824DBEE0, render state 23 getter: table 0x82892018 record 13 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246CD38, render state 23 getter, Gold state table record 23
BANJO_RENUT_HOOK(sub_82484EB0, GetRenderStateHook<24>);  // D3DDevice_GetRenderState_AlphaTestEnable  // katamari-nx: N&B sub_826354C0, render state 24 getter (state tables, this game index 24)  // mua-nx: Katamari sub_824DBC30, render state 24 getter: table 0x82892018 record 14 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246CA88, render state 24 getter, Gold state table record 24
BANJO_RENUT_HOOK(sub_82485320, GetRenderStateHook<25>);  // D3DDevice_GetRenderState_AlphaRef  // katamari-nx: N&B sub_82635588, render state 25 getter (state tables, this game index 25)  // mua-nx: Katamari sub_824DC0A0, render state 25 getter: table 0x82892018 record 15 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246CEF8, render state 25 getter, Gold state table record 25
BANJO_RENUT_HOOK(sub_82485370, GetRenderStateHook<26>);  // D3DDevice_GetRenderState_AlphaFunc  // katamari-nx: N&B sub_826355D8, render state 26 getter (state tables, this game index 26)  // mua-nx: Katamari sub_824DC0F0, render state 26 getter: table 0x82892018 record 16 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246CF48, render state 26 getter, Gold state table record 26
BANJO_RENUT_HOOK(sub_82485628, GetRenderStateHook<27>);  // D3DDevice_GetRenderState_StencilEnable  // katamari-nx: N&B sub_826357F8, render state 27 getter (state tables, this game index 27)  // mua-nx: Katamari sub_824DC3D8, render state 27 getter: table 0x82892018 record 17 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246D168, render state 27 getter, Gold state table record 27
BANJO_RENUT_HOOK(sub_82485658, GetRenderStateHook<28>);  // D3DDevice_GetRenderState_TwoSidedStencilMode  // katamari-nx: N&B sub_82635828, render state 28 getter (state tables, this game index 28)  // mua-nx: Katamari sub_824DC408, render state 28 getter: table 0x82892018 record 18 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246D1A0, render state 28 getter, Gold state table record 28
BANJO_RENUT_HOOK(sub_824856C0, GetRenderStateHook<29>);  // D3DDevice_GetRenderState_StencilFail  // katamari-nx: N&B sub_82635890, render state 29 getter (state tables, this game index 29)  // mua-nx: Katamari sub_824DC470, render state 29 getter: table 0x82892018 record 19 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246D210, render state 29 getter, Gold state table record 29
BANJO_RENUT_HOOK(sub_824856F8, GetRenderStateHook<30>);  // D3DDevice_GetRenderState_StencilZFail  // katamari-nx: N&B sub_826358C8, render state 30 getter (state tables, this game index 30)  // mua-nx: Katamari sub_824DC4A8, render state 30 getter: table 0x82892018 record 20 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246D250, render state 30 getter, Gold state table record 30
BANJO_RENUT_HOOK(sub_82485728, GetRenderStateHook<31>);  // D3DDevice_GetRenderState_StencilPass  // katamari-nx: N&B sub_826358F8, render state 31 getter (state tables, this game index 31)  // mua-nx: Katamari sub_824DC4D8, render state 31 getter: table 0x82892018 record 21 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246D280, render state 31 getter, Gold state table record 31
BANJO_RENUT_HOOK(sub_82485688, GetRenderStateHook<32>);  // D3DDevice_GetRenderState_StencilFunc  // katamari-nx: N&B sub_82635858, render state 32 getter (state tables, this game index 32)  // mua-nx: Katamari sub_824DC438, render state 32 getter: table 0x82892018 record 22 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246D1D0, render state 32 getter, Gold state table record 32
BANJO_RENUT_HOOK(sub_82485820, GetRenderStateHook<33>);  // D3DDevice_GetRenderState_StencilRef  // katamari-nx: N&B sub_826359F0, render state 33 getter (state tables, this game index 33)  // mua-nx: Katamari sub_824DC5D0, render state 33 getter: table 0x82892018 record 23 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246D388, render state 33 getter, Gold state table record 33
BANJO_RENUT_HOOK(sub_82485840, GetRenderStateHook<34>);  // D3DDevice_GetRenderState_StencilMask  // katamari-nx: N&B sub_82635A10, render state 34 getter (state tables, this game index 34)  // mua-nx: Katamari sub_824DC5F0, render state 34 getter: table 0x82892018 record 24 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246D3A8, render state 34 getter, Gold state table record 34
BANJO_RENUT_HOOK(sub_82485860, GetRenderStateHook<35>);  // D3DDevice_GetRenderState_StencilWriteMask  // katamari-nx: N&B sub_82635A30, render state 35 getter (state tables, this game index 35)  // mua-nx: Katamari sub_824DC610, render state 35 getter: table 0x82892018 record 25 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246D3C8, render state 35 getter, Gold state table record 35
BANJO_RENUT_HOOK(sub_82485790, GetRenderStateHook<36>);  // D3DDevice_GetRenderState_CCWStencilFail  // katamari-nx: N&B sub_82635960, render state 36 getter (state tables, this game index 36)  // mua-nx: Katamari sub_824DC540, render state 36 getter: table 0x82892018 record 26 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246D2F0, render state 36 getter, Gold state table record 36
BANJO_RENUT_HOOK(sub_824857C8, GetRenderStateHook<37>);  // D3DDevice_GetRenderState_CCWStencilZFail  // katamari-nx: N&B sub_82635998, render state 37 getter (state tables, this game index 37)  // mua-nx: Katamari sub_824DC578, render state 37 getter: table 0x82892018 record 27 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246D330, render state 37 getter, Gold state table record 37
BANJO_RENUT_HOOK(sub_824857F8, GetRenderStateHook<38>);  // D3DDevice_GetRenderState_CCWStencilPass  // katamari-nx: N&B sub_826359C8, render state 38 getter (state tables, this game index 38)  // mua-nx: Katamari sub_824DC5A8, render state 38 getter: table 0x82892018 record 28 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246D360, render state 38 getter, Gold state table record 38
BANJO_RENUT_HOOK(sub_82485758, GetRenderStateHook<39>);  // D3DDevice_GetRenderState_CCWStencilFunc  // katamari-nx: N&B sub_82635928, render state 39 getter (state tables, this game index 39)  // mua-nx: Katamari sub_824DC508, render state 39 getter: table 0x82892018 record 29 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246D2B0, render state 39 getter, Gold state table record 39
BANJO_RENUT_HOOK(sub_82485880, GetRenderStateHook<40>);  // D3DDevice_GetRenderState_CCWStencilRef  // katamari-nx: N&B sub_82635A50, render state 40 getter (state tables, this game index 40)  // mua-nx: Katamari sub_824DC630, render state 40 getter: table 0x82892018 record 30 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246D3E8, render state 40 getter, Gold state table record 40
BANJO_RENUT_HOOK(sub_824858A0, GetRenderStateHook<41>);  // D3DDevice_GetRenderState_CCWStencilMask  // katamari-nx: N&B sub_82635A70, render state 41 getter (state tables, this game index 41)  // mua-nx: Katamari sub_824DC650, render state 41 getter: table 0x82892018 record 31 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246D408, render state 41 getter, Gold state table record 41
BANJO_RENUT_HOOK(sub_824858C0, GetRenderStateHook<42>);  // D3DDevice_GetRenderState_CCWStencilWriteMask  // katamari-nx: N&B sub_82635A90, render state 42 getter (state tables, this game index 42)  // mua-nx: Katamari sub_824DC670, render state 42 getter: table 0x82892018 record 32 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246D428, render state 42 getter, Gold state table record 42
BANJO_RENUT_HOOK(sub_82485908, GetRenderStateHook<43>);  // D3DDevice_GetRenderState_ClipPlaneEnable  // katamari-nx: N&B sub_82635A98, render state 43 getter (state tables, this game index 43)  // mua-nx: Katamari sub_824DC6B8, render state 43 getter: table 0x82892018 record 33 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246D470, render state 43 getter, Gold state table record 43
BANJO_RENUT_HOOK(sub_82485C40, GetRenderStateHook<44>);  // D3DDevice_GetRenderState_PointSize  // katamari-nx: N&B sub_82635D10, render state 44 getter (state tables, this game index 44)  // mua-nx: Katamari sub_824DC9F0, render state 44 getter: table 0x82892018 record 34 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246D788, render state 44 getter, Gold state table record 44
BANJO_RENUT_HOOK(sub_82485C98, GetRenderStateHook<45>);  // D3DDevice_GetRenderState_PointSizeMin  // katamari-nx: N&B sub_82635D68, render state 45 getter (state tables, this game index 45)  // mua-nx: Katamari sub_824DCA48, render state 45 getter: table 0x82892018 record 35 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246D7E0, render state 45 getter, Gold state table record 45
BANJO_RENUT_HOOK(sub_82485BE8, GetRenderStateHook<46>);  // D3DDevice_GetRenderState_PointSpriteEnable  // katamari-nx: N&B sub_82635CB8, render state 46 getter (state tables, this game index 46)  // mua-nx: Katamari sub_824DC998, render state 46 getter: table 0x82892018 record 36 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246D730, render state 46 getter, Gold state table record 46
BANJO_RENUT_HOOK(sub_82485CF0, GetRenderStateHook<47>);  // D3DDevice_GetRenderState_PointSizeMax  // katamari-nx: N&B sub_82635D78, render state 47 getter (state tables, this game index 47)  // mua-nx: Katamari sub_824DCAA0, render state 47 getter: table 0x82892018 record 37 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246D838, render state 47 getter, Gold state table record 47
BANJO_RENUT_HOOK(sub_82485AB0, GetRenderStateHook<48>);  // D3DDevice_GetRenderState_MultiSampleAntiAlias  // katamari-nx: N&B sub_82635BB8, render state 48 getter (state tables, this game index 48)  // mua-nx: Katamari sub_824DC860, render state 48 getter: table 0x82892018 record 38 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246D618, render state 48 getter, Gold state table record 48
BANJO_RENUT_HOOK(sub_82485AD8, GetRenderStateHook<49>);  // D3DDevice_GetRenderState_MultiSampleMask  // katamari-nx: N&B sub_82635BE0, render state 49 getter (state tables, this game index 49)  // mua-nx: Katamari sub_824DC888, render state 49 getter: table 0x82892018 record 39 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246D640, render state 49 getter, Gold state table record 49
BANJO_RENUT_HOOK(sub_82485918, GetRenderStateHook<50>);  // D3DDevice_GetRenderState_ScissorTestEnable  // katamari-nx: N&B sub_82635AB8, render state 50 getter (state tables, this game index 50)  // mua-nx: Katamari sub_824DC6C8, render state 50 getter: table 0x82892018 record 40 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246D480, render state 50 getter, Gold state table record 50
BANJO_RENUT_HOOK(sub_824859C8, GetRenderStateHook<51>);  // D3DDevice_GetRenderState_SlopeScaleDepthBias  // katamari-nx: N&B sub_82635B68, render state 51 getter (state tables, this game index 51)  // mua-nx: Katamari sub_824DC778, render state 51 getter: table 0x82892018 record 41 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246D530, render state 51 getter, Gold state table record 51
BANJO_RENUT_HOOK(sub_82485A80, GetRenderStateHook<52>);  // D3DDevice_GetRenderState_DepthBias  // katamari-nx: N&B sub_82635B88, render state 52 getter (state tables, this game index 52)  // mua-nx: Katamari sub_824DC830, render state 52 getter: table 0x82892018 record 42 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246D5E8, render state 52 getter, Gold state table record 52
BANJO_RENUT_HOOK(sub_82485B18, GetRenderStateHook<53>);  // D3DDevice_GetRenderState_ColorWriteEnable  // katamari-nx: N&B sub_82635BE8, render state 53 getter (state tables, this game index 53)  // mua-nx: Katamari sub_824DC8C8, render state 53 getter: table 0x82892018 record 43 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246D678, render state 53 getter, Gold state table record 53
BANJO_RENUT_HOOK(sub_82485B58, GetRenderStateHook<54>);  // D3DDevice_GetRenderState_ColorWriteEnable1  // katamari-nx: N&B sub_82635C28, render state 54 getter (state tables, this game index 54)  // mua-nx: Katamari sub_824DC908, render state 54 getter: table 0x82892018 record 44 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246D6B0, render state 54 getter, Gold state table record 54
BANJO_RENUT_HOOK(sub_82485B98, GetRenderStateHook<55>);  // D3DDevice_GetRenderState_ColorWriteEnable2  // katamari-nx: N&B sub_82635C68, render state 55 getter (state tables, this game index 55)  // mua-nx: Katamari sub_824DC948, render state 55 getter: table 0x82892018 record 45 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246D6E8, render state 55 getter, Gold state table record 55
BANJO_RENUT_HOOK(sub_82485BD8, GetRenderStateHook<56>);  // D3DDevice_GetRenderState_ColorWriteEnable3  // katamari-nx: N&B sub_82635CA8, render state 56 getter (state tables, this game index 56)  // mua-nx: Katamari sub_824DC988, render state 56 getter: table 0x82892018 record 46 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246D720, render state 56 getter, Gold state table record 56
BANJO_RENUT_HOOK(sub_82486408, GetRenderStateHook<57>);  // D3DDevice_GetRenderState_TessellationMode  // katamari-nx: N&B sub_826363F0, render state 57 getter (state tables, this game index 57)  // mua-nx: Katamari sub_824DD1B8, render state 57 getter: table 0x82892018 record 47 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246DF70, render state 57 getter, Gold state table record 57
BANJO_RENUT_HOOK(sub_82486398, GetRenderStateHook<58>);  // D3DDevice_GetRenderState_MinTessellationLevel  // katamari-nx: N&B sub_82636380, render state 58 getter (state tables, this game index 58)  // mua-nx: Katamari sub_824DD148, render state 58 getter: table 0x82892018 record 48 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246DF00, render state 58 getter, Gold state table record 58
BANJO_RENUT_HOOK(sub_824863D0, GetRenderStateHook<59>);  // D3DDevice_GetRenderState_MaxTessellationLevel  // katamari-nx: N&B sub_826363B8, render state 59 getter (state tables, this game index 59)  // mua-nx: Katamari sub_824DD180, render state 59 getter: table 0x82892018 record 49 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246DF38, render state 59 getter, Gold state table record 59
BANJO_RENUT_HOOK(sub_82485F60, GetRenderStateHook<60>);  // D3DDevice_GetRenderState_Wrap0  // katamari-nx: N&B sub_82635FE8, render state 60 getter (state tables, this game index 60)  // mua-nx: Katamari sub_824DCD10, render state 60 getter: table 0x82892018 record 50 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246DB28, render state 60 getter, Gold state table record 60
BANJO_RENUT_HOOK(sub_82485F70, GetRenderStateHook<61>);  // D3DDevice_GetRenderState_Wrap1  // katamari-nx: N&B sub_82635FF8, render state 61 getter (state tables, this game index 61)  // mua-nx: Katamari sub_824DCD20, render state 61 getter: table 0x82892018 record 51 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246DB38, render state 61 getter, Gold state table record 61
BANJO_RENUT_HOOK(sub_82485F80, GetRenderStateHook<62>);  // D3DDevice_GetRenderState_Wrap2  // katamari-nx: N&B sub_82636008, render state 62 getter (state tables, this game index 62)  // mua-nx: Katamari sub_824DCD30, render state 62 getter: table 0x82892018 record 52 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246DB48, render state 62 getter, Gold state table record 62
BANJO_RENUT_HOOK(sub_82485F90, GetRenderStateHook<63>);  // D3DDevice_GetRenderState_Wrap3  // katamari-nx: N&B sub_82636018, render state 63 getter (state tables, this game index 63)  // mua-nx: Katamari sub_824DCD40, render state 63 getter: table 0x82892018 record 53 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246DB58, render state 63 getter, Gold state table record 63
BANJO_RENUT_HOOK(sub_82485FA0, GetRenderStateHook<64>);  // D3DDevice_GetRenderState_Wrap4  // katamari-nx: N&B sub_82636028, render state 64 getter (state tables, this game index 64)  // mua-nx: Katamari sub_824DCD50, render state 64 getter: table 0x82892018 record 54 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246DB68, render state 64 getter, Gold state table record 64
BANJO_RENUT_HOOK(sub_82485FB0, GetRenderStateHook<65>);  // D3DDevice_GetRenderState_Wrap5  // katamari-nx: N&B sub_82636038, render state 65 getter (state tables, this game index 65)  // mua-nx: Katamari sub_824DCD60, render state 65 getter: table 0x82892018 record 55 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246DB78, render state 65 getter, Gold state table record 65
BANJO_RENUT_HOOK(sub_82485FC0, GetRenderStateHook<66>);  // D3DDevice_GetRenderState_Wrap6  // katamari-nx: N&B sub_82636048, render state 66 getter (state tables, this game index 66)  // mua-nx: Katamari sub_824DCD70, render state 66 getter: table 0x82892018 record 56 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246DB88, render state 66 getter, Gold state table record 66
BANJO_RENUT_HOOK(sub_82485FD0, GetRenderStateHook<67>);  // D3DDevice_GetRenderState_Wrap7  // katamari-nx: N&B sub_82636058, render state 67 getter (state tables, this game index 67)  // mua-nx: Katamari sub_824DCD80, render state 67 getter: table 0x82892018 record 57 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246DB98, render state 67 getter, Gold state table record 67
BANJO_RENUT_HOOK(sub_82485FE0, GetRenderStateHook<68>);  // D3DDevice_GetRenderState_Wrap8  // katamari-nx: N&B sub_82636068, render state 68 getter (state tables, this game index 68)  // mua-nx: Katamari sub_824DCD90, render state 68 getter: table 0x82892018 record 58 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246DBA8, render state 68 getter, Gold state table record 68
BANJO_RENUT_HOOK(sub_82485FF0, GetRenderStateHook<69>);  // D3DDevice_GetRenderState_Wrap9  // katamari-nx: N&B sub_82636078, render state 69 getter (state tables, this game index 69)  // mua-nx: Katamari sub_824DCDA0, render state 69 getter: table 0x82892018 record 59 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246DBB8, render state 69 getter, Gold state table record 69
BANJO_RENUT_HOOK(sub_82486000, GetRenderStateHook<70>);  // D3DDevice_GetRenderState_Wrap10  // katamari-nx: N&B sub_82636088, render state 70 getter (state tables, this game index 70)  // mua-nx: not hooked (render state 70 getter: the base's state N is table record N-10 (TFU-nx-ult hooks its record 0 as state 10)...)  // gold: render state 70 getter, Gold state table record 70 (none at XDK 2.0.3424)
BANJO_RENUT_HOOK(sub_82486010, GetRenderStateHook<71>);  // D3DDevice_GetRenderState_Wrap11  // katamari-nx: N&B sub_82636098, render state 71 getter (state tables, this game index 71)  // mua-nx: not hooked (render state 71 getter: the base's state N is table record N-10 (TFU-nx-ult hooks its record 0 as state 10)...)  // gold: render state 71 getter, Gold state table record 71 (none at XDK 2.0.3424)
BANJO_RENUT_HOOK(sub_82486020, GetRenderStateHook<72>);  // D3DDevice_GetRenderState_Wrap12  // katamari-nx: N&B sub_826360A8, render state 72 getter (state tables, this game index 72)  // mua-nx: not hooked (render state 72 getter: the base's state N is table record N-10 (TFU-nx-ult hooks its record 0 as state 10)...)  // gold: render state 72 getter, Gold state table record 72 (none at XDK 2.0.3424)
BANJO_RENUT_HOOK(sub_82486030, GetRenderStateHook<73>);  // D3DDevice_GetRenderState_Wrap13  // katamari-nx: N&B sub_826360B8, render state 73 getter (state tables, this game index 73)  // mua-nx: not hooked (render state 73 getter: the base's state N is table record N-10 (TFU-nx-ult hooks its record 0 as state 10)...)  // gold: render state 73 getter, Gold state table record 73 (none at XDK 2.0.3424)
BANJO_RENUT_HOOK(sub_82486040, GetRenderStateHook<74>);  // D3DDevice_GetRenderState_Wrap14  // katamari-nx: N&B sub_826360C8, render state 74 getter (state tables, this game index 74)  // mua-nx: not hooked (render state 74 getter: the base's state N is table record N-10 (TFU-nx-ult hooks its record 0 as state 10)...)  // gold: render state 74 getter, Gold state table record 74 (none at XDK 2.0.3424)
BANJO_RENUT_HOOK(sub_82486050, GetRenderStateHook<75>);  // D3DDevice_GetRenderState_Wrap15  // katamari-nx: N&B sub_826360D8, render state 75 getter (state tables, this game index 75)  // mua-nx: not hooked (render state 75 getter: the base's state N is table record N-10 (TFU-nx-ult hooks its record 0 as state 10)...)  // gold: render state 75 getter, Gold state table record 75 (none at XDK 2.0.3424)
BANJO_RENUT_HOOK(sub_824860A0, GetRenderStateHook<76>);  // D3DDevice_GetRenderState_ViewportEnable  // katamari-nx: N&B sub_826360E8, render state 76 getter (state tables, this game index 76)  // mua-nx: Katamari sub_824DCE50, render state 76 getter: table 0x82892018 record 66 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246DC08, render state 76 getter, Gold state table record 76
BANJO_RENUT_HOOK(sub_82486158, GetRenderStateHook<77>);  // D3DDevice_GetRenderState_HighPrecisionBlendEnable  // katamari-nx: N&B sub_82636188, render state 77 getter (state tables, this game index 77)  // mua-nx: Katamari sub_824DCF08, render state 77 getter: table 0x82892018 record 67 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246DCC0, render state 77 getter, Gold state table record 77
BANJO_RENUT_HOOK(sub_82486208, GetRenderStateHook<78>);  // D3DDevice_GetRenderState_HighPrecisionBlendEnable1  // katamari-nx: N&B sub_82636220, render state 78 getter (state tables, this game index 78)  // mua-nx: Katamari sub_824DCFB8, render state 78 getter: table 0x82892018 record 68 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246DD70, render state 78 getter, Gold state table record 78
BANJO_RENUT_HOOK(sub_824862B8, GetRenderStateHook<79>);  // D3DDevice_GetRenderState_HighPrecisionBlendEnable2  // katamari-nx: N&B sub_826362B8, render state 79 getter (state tables, this game index 79)  // mua-nx: Katamari sub_824DD068, render state 79 getter: table 0x82892018 record 69 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246DE20, render state 79 getter, Gold state table record 79
BANJO_RENUT_HOOK(sub_82486368, GetRenderStateHook<80>);  // D3DDevice_GetRenderState_HighPrecisionBlendEnable3  // katamari-nx: N&B sub_82636350, render state 80 getter (state tables, this game index 80)  // mua-nx: Katamari sub_824DD118, render state 80 getter: table 0x82892018 record 70 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246DED0, render state 80 getter, Gold state table record 80
BANJO_RENUT_HOOK(sub_82486440, GetRenderStateHook<81>);  // D3DDevice_GetRenderState_HalfPixelOffset  // katamari-nx: N&B sub_82636428, render state 81 getter (state tables, this game index 81)  // mua-nx: Katamari sub_824DD1F0, render state 81 getter: table 0x82892018 record 71 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246DFA8, render state 81 getter, Gold state table record 81
BANJO_RENUT_HOOK(sub_82486470, GetRenderStateHook<82>);  // D3DDevice_GetRenderState_PrimitiveResetEnable  // katamari-nx: N&B sub_82636458, render state 82 getter (state tables, this game index 82)  // mua-nx: Katamari sub_824DD220, render state 82 getter: table 0x82892018 record 72 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246DFD8, render state 82 getter, Gold state table record 82
BANJO_RENUT_HOOK(sub_824864A0, GetRenderStateHook<83>);  // D3DDevice_GetRenderState_PrimitiveResetIndex  // katamari-nx: N&B sub_82636488, render state 83 getter (state tables, this game index 83)  // mua-nx: Katamari sub_824DD250, render state 83 getter: table 0x82892018 record 73 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246E000, render state 83 getter, Gold state table record 83
BANJO_RENUT_HOOK(sub_824864C8, GetRenderStateHook<84>);  // D3DDevice_GetRenderState_AlphaToMaskEnable  // katamari-nx: N&B sub_826364B0, render state 84 getter (state tables, this game index 84)  // mua-nx: Katamari sub_824DD278, render state 84 getter: table 0x82892018 record 74 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246E028, render state 84 getter, Gold state table record 84
BANJO_RENUT_HOOK(sub_824864F8, GetRenderStateHook<85>);  // D3DDevice_GetRenderState_AlphaToMaskOffsets  // katamari-nx: N&B sub_826364E0, render state 85 getter (state tables, this game index 85)  // mua-nx: Katamari sub_824DD2A8, render state 85 getter: table 0x82892018 record 75 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246E058, render state 85 getter, Gold state table record 85
BANJO_RENUT_HOOK(sub_82486538, GetRenderStateHook<86>);  // D3DDevice_GetRenderState_GuardBand_X  // katamari-nx: N&B sub_82636510, render state 86 getter (state tables, this game index 86)  // mua-nx: Katamari sub_824DD2E8, render state 86 getter: table 0x82892018 record 76 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246E098, render state 86 getter, Gold state table record 86
BANJO_RENUT_HOOK(sub_82486568, GetRenderStateHook<87>);  // D3DDevice_GetRenderState_GuardBand_Y  // katamari-nx: N&B sub_82636540, render state 87 getter (state tables, this game index 87)  // mua-nx: Katamari sub_824DD318, render state 87 getter: table 0x82892018 record 77 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246E0C8, render state 87 getter, Gold state table record 87
BANJO_RENUT_HOOK(sub_82486590, GetRenderStateHook<88>);  // D3DDevice_GetRenderState_DiscardBand_X  // katamari-nx: N&B sub_82636568, render state 88 getter (state tables, this game index 88)  // mua-nx: Katamari sub_824DD340, render state 88 getter: table 0x82892018 record 78 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246E0F0, render state 88 getter, Gold state table record 88
BANJO_RENUT_HOOK(sub_824865C0, GetRenderStateHook<89>);  // D3DDevice_GetRenderState_DiscardBand_Y  // katamari-nx: N&B sub_82636598, render state 89 getter (state tables, this game index 89)  // mua-nx: Katamari sub_824DD370, render state 89 getter: table 0x82892018 record 79 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246E120, render state 89 getter, Gold state table record 89
BANJO_RENUT_HOOK(sub_82486680, GetRenderStateHook<90>);  // D3DDevice_GetRenderState_HiStencilEnable  // katamari-nx: N&B sub_82636600, render state 90 getter (state tables, this game index 90)  // mua-nx: Katamari sub_824DD430, render state 90 getter: table 0x82892018 record 80 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246E180, render state 90 getter, Gold state table record 90
BANJO_RENUT_HOOK(sub_824866B0, GetRenderStateHook<91>);  // D3DDevice_GetRenderState_HiStencilWriteEnable  // katamari-nx: N&B sub_82636630, render state 91 getter (state tables, this game index 91)  // mua-nx: Katamari sub_824DD460, render state 91 getter: table 0x82892018 record 81 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246E1B0, render state 91 getter, Gold state table record 91
BANJO_RENUT_HOOK(sub_824866E0, GetRenderStateHook<92>);  // D3DDevice_GetRenderState_HiStencilFunc  // katamari-nx: N&B sub_82636660, render state 92 getter (state tables, this game index 92)  // mua-nx: Katamari sub_824DD490, render state 92 getter: table 0x82892018 record 82 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246E1E0, render state 92 getter, Gold state table record 92
BANJO_RENUT_HOOK(sub_82486708, GetRenderStateHook<93>);  // D3DDevice_GetRenderState_HiStencilRef  // katamari-nx: N&B sub_82636688, render state 93 getter (state tables, this game index 93)  // mua-nx: Katamari sub_824DD4B8, render state 93 getter: table 0x82892018 record 83 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246E208, render state 93 getter, Gold state table record 93
BANJO_RENUT_HOOK(sub_82486718, GetRenderStateHook<94>);  // D3DDevice_GetRenderState_PresentInterval  // katamari-nx: N&B sub_82636698, render state 94 getter (state tables, this game index 94)  // mua-nx: Katamari sub_824DD4C8, render state 94 getter: table 0x82892018 record 84 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246E218, render state 94 getter, Gold state table record 94
BANJO_RENUT_HOOK(sub_82486730, GetRenderStateHook<95>);  // D3DDevice_GetRenderState_PresentImmediateThreshold  // katamari-nx: N&B sub_826366B0, render state 95 getter (state tables, this game index 95)  // mua-nx: Katamari sub_824DD4E0, render state 95 getter: table 0x82892018 record 85 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246E230, render state 95 getter, Gold state table record 95
BANJO_RENUT_HOOK(sub_824865E8, GetRenderStateHook<96>);  // D3DDevice_GetRenderState_HiZEnable  // katamari-nx: N&B sub_826365C0, render state 96 getter (state tables, this game index 96)  // mua-nx: Katamari sub_824DD398, render state 96 getter: table 0x82892018 record 86 (the base's state N is table record N-10, as TFU-nx-ult'...  // gold: base sub_8246E150, render state 96 getter, Gold state table record 96
BANJO_RENUT_HOOK(sub_82486650, GetRenderStateHook<97>);  // D3DDevice_GetRenderState_HiZWriteEnable  // katamari-nx: N&B sub_826365D0, render state 97 getter (state tables, this game index 97)  // mua-nx: not hooked (render state 97 getter: table record 87 of TFU-nx-ult (the base's state N is record N-10) has no counterpar...)  // gold: render state 97 getter, Gold state table record 97 (none at XDK 2.0.3424)
BANJO_RENUT_HOOK(sub_824854C8, GetRenderStateHook<98>);  // D3DDevice_GetRenderState_LastPixel  // katamari-nx: N&B sub_82635688, render state 98 getter (state tables, this game index 98)  // mua-nx: not hooked (render state 98 getter: table record 88 of TFU-nx-ult (the base's state N is record N-10) has no counterpar...)  // gold: render state 98 getter, Gold state table record 98 (none at XDK 2.0.3424)
BANJO_RENUT_HOOK(sub_82485518, GetRenderStateHook<99>);  // D3DDevice_GetRenderState_LineWidth  // katamari-nx: N&B sub_826356D8, render state 99 getter (state tables, this game index 99)  // mua-nx: not hooked (render state 99 getter: table record 89 of TFU-nx-ult (the base's state N is record N-10) has no counterpar...)  // gold: render state 99 getter, Gold state table record 99 (none at XDK 2.0.3424)
BANJO_RENUT_UNHOOKED_HOOK(sub_824DC2E8, GetRenderStateHook<100>);  // D3DDevice_GetRenderState_Buffer2Frames  // katamari-nx: N&B sub_82635730, render state 100 getter (state tables, this game index 100)  // mua-nx: not hooked (render state 100 getter: table record 90 of TFU-nx-ult (the base's state N is record N-10) has no counterpa...)

// Sampler state getters (off_82E50BD0, field 0).
BANJO_RENUT_HOOK(sub_82486EA8, GetSamplerStateHook<0>);  // D3DDevice_GetSamplerState_AddressU  // katamari-nx: N&B sub_82636C00, sampler state 0 getter (state tables, this game index 0)  // mua-nx: Katamari sub_824DDC68, sampler state 0 getter: table 0x82892430 record 0 (default 0x00000000; paired with TFU 6534 by defaults, 87...  // gold: base sub_8246E9A8, sampler state 0 getter, Gold sampler table record 0
BANJO_RENUT_HOOK(sub_82486EF8, GetSamplerStateHook<1>);  // D3DDevice_GetSamplerState_AddressV  // katamari-nx: N&B sub_82636C18, sampler state 1 getter (state tables, this game index 1)  // mua-nx: Katamari sub_824DDCB8, sampler state 1 getter: table 0x82892430 record 1 (default 0x00000000; paired with TFU 6534 by defaults, 87...  // gold: base sub_8246E9F8, sampler state 1 getter, Gold sampler table record 1
BANJO_RENUT_HOOK(sub_82486F48, GetSamplerStateHook<2>);  // D3DDevice_GetSamplerState_AddressW  // katamari-nx: N&B sub_82636C68, sampler state 2 getter (state tables, this game index 2)  // mua-nx: Katamari sub_824DDD08, sampler state 2 getter: table 0x82892430 record 2 (default 0x00000000; paired with TFU 6534 by defaults, 87...  // gold: base sub_8246EA48, sampler state 2 getter, Gold sampler table record 2
BANJO_RENUT_HOOK(sub_82486E50, GetSamplerStateHook<3>);  // D3DDevice_GetSamplerState_BorderColor  // katamari-nx: N&B sub_82636BD8, sampler state 3 getter (state tables, this game index 3)  // mua-nx: Katamari sub_824DDC10, sampler state 3 getter: table 0x82892430 record 3 (default 0x00000000; paired with TFU 6534 by defaults, 87...  // gold: base sub_8246E950, sampler state 3 getter, Gold sampler table record 3
BANJO_RENUT_HOOK(sub_82486988, GetSamplerStateHook<4>);  // D3DDevice_GetSamplerState_MagFilter  // katamari-nx: N&B sub_826367A0, sampler state 4 getter (state tables, this game index 4)  // mua-nx: Katamari sub_824DD740, sampler state 4 getter: table 0x82892430 record 4 (default 0x00000000; paired with TFU 6534 by defaults, 87...  // gold: base sub_8246E488, sampler state 4 getter, Gold sampler table record 4
BANJO_RENUT_HOOK(sub_82486800, GetSamplerStateHook<5>);  // D3DDevice_GetSamplerState_MinFilter  // katamari-nx: N&B sub_826366C0, sampler state 5 getter (state tables, this game index 5)  // mua-nx: Katamari sub_824DD5B0, sampler state 5 getter: table 0x82892430 record 5 (default 0x00000000; paired with TFU 6534 by defaults, 87...  // gold: base sub_8246E300, sampler state 5 getter, Gold sampler table record 5
BANJO_RENUT_HOOK(sub_82486A90, GetSamplerStateHook<6>);  // D3DDevice_GetSamplerState_MipFilter  // katamari-nx: N&B sub_82636878, sampler state 6 getter (state tables, this game index 6)  // mua-nx: Katamari sub_824DD850, sampler state 6 getter: table 0x82892430 record 6 (default 0x00000002; paired with TFU 6534 by defaults, 87...  // gold: base sub_8246E590, sampler state 6 getter, Gold sampler table record 6
BANJO_RENUT_HOOK(sub_82486CC0, GetSamplerStateHook<7>);  // D3DDevice_GetSamplerState_MipMapLodBias  // katamari-nx: N&B sub_82636AB8, sampler state 7 getter (state tables, this game index 7)  // mua-nx: Katamari sub_824DDA80, sampler state 7 getter: table 0x82892430 record 7 (default 0x00000000; paired with TFU 6534 by defaults, 87...  // gold: base sub_8246E7C0, sampler state 7 getter, Gold sampler table record 7
BANJO_RENUT_HOOK(sub_82486D70, GetSamplerStateHook<8>);  // D3DDevice_GetSamplerState_MaxMipLevel  // katamari-nx: N&B sub_82636B00, sampler state 8 getter (state tables, this game index 8)  // mua-nx: Katamari sub_824DDB30, sampler state 8 getter: table 0x82892430 record 8 (default 0x00000000; paired with TFU 6534 by defaults, 87...  // gold: base sub_8246E870, sampler state 8 getter, Gold sampler table record 8
BANJO_RENUT_HOOK(sub_82486BA8, GetSamplerStateHook<9>);  // D3DDevice_GetSamplerState_MaxAnisotropy  // katamari-nx: N&B sub_826369A0, sampler state 9 getter (state tables, this game index 9)  // mua-nx: Katamari sub_824DD968, sampler state 9 getter: table 0x82892430 record 9 (default 0x00000001; paired with TFU 6534 by defaults, 87...  // gold: base sub_8246E6A8, sampler state 9 getter, Gold sampler table record 9
BANJO_RENUT_HOOK(sub_82486A40, GetSamplerStateHook<10>);  // D3DDevice_GetSamplerState_MagFilterZ  // katamari-nx: N&B sub_82636868, sampler state 10 getter (state tables, this game index 10)  // mua-nx: Katamari sub_824DD800, sampler state 10 getter: table 0x82892430 record 10 (default 0x00000000; paired with TFU 6534 by defaults, ...  // gold: base sub_8246E540, sampler state 10 getter, Gold sampler table record 10
BANJO_RENUT_HOOK(sub_824868B8, GetSamplerStateHook<11>);  // D3DDevice_GetSamplerState_MinFilterZ  // katamari-nx: N&B sub_82636790, sampler state 11 getter (state tables, this game index 11)  // mua-nx: Katamari sub_824DD670, sampler state 11 getter: table 0x82892430 record 11 (default 0x00000000; paired with TFU 6534 by defaults, ...  // gold: base sub_8246E3B8, sampler state 11 getter, Gold sampler table record 11
BANJO_RENUT_HOOK(sub_82486B30, GetSamplerStateHook<12>);  // D3DDevice_GetSamplerState_SeparateZFilterEnable  // katamari-nx: N&B sub_82636928, sampler state 12 getter (state tables, this game index 12)  // mua-nx: Katamari sub_824DD8F0, sampler state 12 getter: table 0x82892430 record 12 (default 0x00000000; paired with TFU 6534 by defaults, ...  // gold: base sub_8246E630, sampler state 12 getter, Gold sampler table record 12
BANJO_RENUT_HOOK(sub_82486DF0, GetSamplerStateHook<13>);  // D3DDevice_GetSamplerState_MinMipLevel  // katamari-nx: N&B sub_82636B80, sampler state 13 getter (state tables, this game index 13)  // mua-nx: Katamari sub_824DDBB0, sampler state 13 getter: table 0x82892430 record 13 (default 0x0000000D; paired with TFU 6534 by defaults, ...  // gold: base sub_8246E8F0, sampler state 13 getter, Gold sampler table record 13
BANJO_RENUT_HOOK(sub_82486FA0, GetSamplerStateHook<14>);  // D3DDevice_GetSamplerState_TrilinearThreshold  // katamari-nx: N&B sub_82636CC0, sampler state 14 getter (state tables, this game index 14)  // mua-nx: Katamari sub_824DDD60, sampler state 14 getter: table 0x82892430 record 14 (default 0x00000000; paired with TFU 6534 by defaults, ...  // gold: base sub_8246EAA0, sampler state 14 getter, Gold sampler table record 14
BANJO_RENUT_HOOK(sub_82486C18, GetSamplerStateHook<15>);  // D3DDevice_GetSamplerState_AnisotropyBias  // katamari-nx: N&B sub_82636A10, sampler state 15 getter (state tables, this game index 15)  // mua-nx: Katamari sub_824DD9D8, sampler state 15 getter: table 0x82892430 record 15 (default 0x00000000; paired with TFU 6534 by defaults, ...  // gold: base sub_8246E718, sampler state 15 getter, Gold sampler table record 15
BANJO_RENUT_HOOK(sub_82486FF8, GetSamplerStateHook<16>);  // D3DDevice_GetSamplerState_HGradientExpBias  // katamari-nx: N&B sub_82636D18, sampler state 16 getter (state tables, this game index 16)  // mua-nx: Katamari sub_824DDDB8, sampler state 16 getter: table 0x82892430 record 16 (default 0x00000000; paired with TFU 6534 by defaults, ...  // gold: base sub_8246EAF8, sampler state 16 getter, Gold sampler table record 16
BANJO_RENUT_HOOK(sub_82487050, GetSamplerStateHook<17>);  // D3DDevice_GetSamplerState_VGradientExpBias  // katamari-nx: N&B sub_82636D70, sampler state 17 getter (state tables, this game index 17)  // mua-nx: Katamari sub_824DDE10, sampler state 17 getter: table 0x82892430 record 17 (default 0x00000000; paired with TFU 6534 by defaults, ...  // gold: base sub_8246EB50, sampler state 17 getter, Gold sampler table record 17
BANJO_RENUT_HOOK(sub_824870A8, GetSamplerStateHook<18>);  // D3DDevice_GetSamplerState_WhiteBorderColorW  // katamari-nx: N&B sub_82636DC8, sampler state 18 getter (state tables, this game index 18)  // mua-nx: Katamari sub_824DDE68, sampler state 18 getter: table 0x82892430 record 18 (default 0x00000000; paired with TFU 6534 by defaults, ...  // gold: base sub_8246EBA8, sampler state 18 getter, Gold sampler table record 18
BANJO_RENUT_HOOK(sub_82487108, GetSamplerStateHook<19>);  // D3DDevice_GetSamplerState_PointBorderEnable  // katamari-nx: N&B sub_82636E28, sampler state 19 getter (state tables, this game index 19)  // mua-nx: Katamari sub_824DDEC8, sampler state 19 getter: table 0x82892430 record 19 (default 0x00000001; paired with TFU 6534 by defaults, ...  // gold: base sub_8246EC08, sampler state 19 getter, Gold sampler table record 19
