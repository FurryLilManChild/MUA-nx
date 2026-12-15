// mua-nx (2026-12-04, the music's sync loss): who queues the game's stream reads, and with what.
//
// The game's stream thread (sub_823A8E58, a 64-entry request ring at +2092 / +2094 of its object) reads a stream
// file into a staging area at 0x82B10C60 and copies the bytes into the request's destination: for the level music,
// the two XMA input buffers. On the PC it re-reads two 128 KB chunks of the level's .zss alternately hundreds of
// times a second (out/pc_runs/xma_reads1), rewriting the music buffers while the decoder reads them. Every request
// is processed once (the ring head always advances), so the repeats come from whoever queues them: the four
// functions that store the ring's tail (sub_823A89E8, sub_823A8C08, sub_823A8728, sub_823A8C98). mua_stream_trace
// logs their calls (the caller's return address and the argument registers) to find the producer and the condition
// that makes it queue again. Diagnostic only: each hook calls the game's own function unchanged.
#include <atomic>
#include <chrono>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc.h>

REXCVAR_DEFINE_INT32(mua_stream_trace, 0, "Audio",
                     "Diagnostic: log the first N calls that queue the game's stream reads (the caller and the "
                     "argument registers); 0 = off");

namespace {
std::atomic<int32_t> g_stream_trace_lines{0};

void TraceQueue(const char* name, PPCContext& ctx) {
  const int32_t limit = REXCVAR_GET(mua_stream_trace);
  if (limit <= 0 || g_stream_trace_lines.fetch_add(1, std::memory_order_relaxed) >= limit) {
    return;
  }
  const int64_t ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                         std::chrono::steady_clock::now().time_since_epoch())
                         .count() % 1000000;
  REXLOG_WARN("[mua stream] {} from lr {:08X}: r3 {:08X} r4 {:08X} r5 {:08X} r6 {:08X} r7 {:08X} r8 {:08X} "
              "r9 {:08X} r10 {:08X} (t {} ms)",
              name, uint32_t(ctx.lr), ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32, ctx.r7.u32, ctx.r8.u32,
              ctx.r9.u32, ctx.r10.u32, ms);
}
}  // namespace
// gold (2026-12-08): the four queue functions moved by the function map (base 823A89E8, 823A8C08, 823A8728,
// 823A8C98 -> 823BE0E8 same, 823BE308 same, 823BDE28 shape, 823BE398 same; the ring at +2092 in both). The thread
// is sub_823BE558 (base 823A8E58), the staging area 0x82B43E08 (base 0x82B10C60).

REX_EXTERN(__imp__sub_823BE0E8);
REX_HOOK_RAW(sub_823BE0E8) {
  TraceQueue("queue A (823BE0E8)", ctx);
  __imp__sub_823BE0E8(ctx, base);
}

REX_EXTERN(__imp__sub_823BE308);
REX_HOOK_RAW(sub_823BE308) {
  TraceQueue("queue B (823BE308)", ctx);
  __imp__sub_823BE308(ctx, base);
}

REX_EXTERN(__imp__sub_823BDE28);
REX_HOOK_RAW(sub_823BDE28) {
  TraceQueue("queue C (823BDE28)", ctx);
  __imp__sub_823BDE28(ctx, base);
}

REX_EXTERN(__imp__sub_823BE398);
REX_HOOK_RAW(sub_823BE398) {
  TraceQueue("queue D (823BE398)", ctx);
  __imp__sub_823BE398(ctx, base);
}
