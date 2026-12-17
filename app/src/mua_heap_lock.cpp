// mua-nx (2026-12-16): the loading-screen freezes (Murderworld 2026-12-14, Mephisto's Realm 2026-12-16): two threads
// inside the game's heap at once.
//
// THE EVIDENCE (switchlogs-cam, renut_003.log and rex/banjo_profiler.log, build 3c02472875)
//   The stall watchdog caught the Mephisto freeze: the main thread and the loading thread XT@82548990 were both inside
//   the game's free-list code (n_82564408, the size-class bitmap and block headers of the game's heap), both at 100 %
//   CPU, the loading thread at a different pc in each of five dumps: a free list made cyclic by two writers. The
//   Murderworld crash before it ("call to function 0" in sub_82561018 after a reference count reached zero) is the same
//   corruption seen from the other side.
//
// THE GAME
//   Every heap operation goes through the heap object's own methods, and each brackets its work with the heap's Lock
//   and Unlock (vtable slots 272 and 280): sub_82565FD0 (slot 760, allocate / reallocate / free; the only way into the
//   free lists, sub_82564408, sub_82565B30, sub_82565388), sub_825619D0 (slot 512), sub_8255B648 (380), sub_825ABB80
//   (668), sub_82543568 (680), sub_8255B0C8 (684), and sub_8255BD80, sub_8255C510, sub_82560008 in the derived heaps.
//   In every heap class of this executable (vtables 0x82066280 ... 0x82066770) Lock is `li r3,1; blr` and Unlock is
//   `blr`: the shipped game asks for a lock and gets none. The heap in use is picked from a "current heap" stack
//   (sub_82559540): a per-thread one when the thread has a context, else one global stack shared by every thread
//   (pushed and popped by sub_825775A8 and sub_82577688 with plain loads and stores, no lock either).
//
// THE FIX (the whole class, not one level)
//   The game's own lock points get a real lock: each of the methods above runs under one host recursive mutex, and so
//   do the current-heap push and pop. Every allocation of every level goes through them, so no level transition can
//   put two threads in one heap again. Same guest code, same order: only two threads can no longer interleave inside
//   one heap. Lock order: this mutex, then any game critical section heap code may reach (the system heap's, the
//   logger's); no code holding one of those calls back into a game heap. One mutex for all heaps, so a heap that grows
//   from another heap cannot deadlock against a second thread doing the reverse.
//   Cost: one uncontended lock and unlock per heap call, and sub_82565FD0's localized copy is left out by post_codegen
//   (a hooked function gets no copy; it had 5 console samples).
//   A contended entry (another thread was inside a game heap) is counted and the first ones logged with both threads:
//   the log then says how often the freeze's race would have happened. Off with mua_heap_lock = false (A/B only).

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc.h>
#include <rex/system/xthread.h>

#include <atomic>
#include <mutex>
#include <string>

REXCVAR_DEFINE_BOOL(mua_heap_lock, true, "MUA",
                    "The game's heap methods and current-heap push/pop run under a real lock (the game's own Lock and "
                    "Unlock are empty stubs): fixes the loading-screen freezes (two threads in one heap). A/B only")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

namespace {
std::recursive_mutex& HeapMutex() {
  static std::recursive_mutex m;
  return m;
}
std::atomic<uint32_t> g_holder_id{0};      // guest thread id of the thread inside (0: none), for the log only
std::atomic<uint32_t> g_contended{0};

uint32_t CurrentId() {
  const auto* t = rex::system::XThread::GetCurrentThread();
  return t ? t->thread_id() : 0;
}

const char* CurrentName() {
  const auto* t = rex::system::XThread::GetCurrentThread();
  return t ? t->name().c_str() : "host";
}

template <void (*Original)(PPCContext&, uint8_t*)>
inline void RunLocked(PPCContext& ctx, uint8_t* base, uint32_t fn) {
  static const bool on = REXCVAR_GET(mua_heap_lock);
  if (!on) {
    Original(ctx, base);
    return;
  }
  auto& m = HeapMutex();
  if (!m.try_lock()) {
    const uint32_t n = g_contended.fetch_add(1, std::memory_order_relaxed) + 1;
    if (n <= 20 || (n & (n - 1)) == 0) {
      REXLOG_INFO("[mua_heap_lock] #{}: {} (id {}) waited to enter heap method {:08X} (heap {:08X}, lr {:08X}): thread "
                  "id {} was inside a game heap",
                  n, CurrentName(), CurrentId(), fn, ctx.r3.u32, uint32_t(ctx.lr),
                  g_holder_id.load(std::memory_order_relaxed));
    }
    m.lock();
  }
  const uint32_t prev = g_holder_id.exchange(CurrentId(), std::memory_order_relaxed);
  Original(ctx, base);
  g_holder_id.store(prev, std::memory_order_relaxed);
  m.unlock();
}
}  // namespace

// Written out one by one (no macro): tools/hook_bypass_check.py and localize_native.py find hooks by the literal
// `REX_HOOK_RAW(sub_X)`, and a hook they cannot see keeps its function's copy (a duplicate symbol) or its direct calls.

// slot 760: allocate / reallocate / free, the only way into the free lists
REX_EXTERN(__imp__sub_82565FD0);
REX_HOOK_RAW(sub_82565FD0) { RunLocked<&__imp__sub_82565FD0>(ctx, base, 0x82565FD0u); }

// slot 512
REX_EXTERN(__imp__sub_825619D0);
REX_HOOK_RAW(sub_825619D0) { RunLocked<&__imp__sub_825619D0>(ctx, base, 0x825619D0u); }

// slot 380
REX_EXTERN(__imp__sub_8255B648);
REX_HOOK_RAW(sub_8255B648) { RunLocked<&__imp__sub_8255B648>(ctx, base, 0x8255B648u); }

// slot 668
REX_EXTERN(__imp__sub_825ABB80);
REX_HOOK_RAW(sub_825ABB80) { RunLocked<&__imp__sub_825ABB80>(ctx, base, 0x825ABB80u); }

// slot 680
REX_EXTERN(__imp__sub_82543568);
REX_HOOK_RAW(sub_82543568) { RunLocked<&__imp__sub_82543568>(ctx, base, 0x82543568u); }

// slot 684
REX_EXTERN(__imp__sub_8255B0C8);
REX_HOOK_RAW(sub_8255B0C8) { RunLocked<&__imp__sub_8255B0C8>(ctx, base, 0x8255B0C8u); }

// derived heaps
REX_EXTERN(__imp__sub_8255BD80);
REX_HOOK_RAW(sub_8255BD80) { RunLocked<&__imp__sub_8255BD80>(ctx, base, 0x8255BD80u); }

// derived heaps
REX_EXTERN(__imp__sub_8255C510);
REX_HOOK_RAW(sub_8255C510) { RunLocked<&__imp__sub_8255C510>(ctx, base, 0x8255C510u); }

// derived heaps
REX_EXTERN(__imp__sub_82560008);
REX_HOOK_RAW(sub_82560008) { RunLocked<&__imp__sub_82560008>(ctx, base, 0x82560008u); }

// current-heap stack: global push
REX_EXTERN(__imp__sub_825775A8);
REX_HOOK_RAW(sub_825775A8) { RunLocked<&__imp__sub_825775A8>(ctx, base, 0x825775A8u); }

// current-heap stack: global pop
REX_EXTERN(__imp__sub_82577688);
REX_HOOK_RAW(sub_82577688) { RunLocked<&__imp__sub_82577688>(ctx, base, 0x82577688u); }

// current-heap stack: per-context push
REX_EXTERN(__imp__sub_825723E0);
REX_HOOK_RAW(sub_825723E0) { RunLocked<&__imp__sub_825723E0>(ctx, base, 0x825723E0u); }

// current-heap stack: per-context pop
REX_EXTERN(__imp__sub_82572460);
REX_HOOK_RAW(sub_82572460) { RunLocked<&__imp__sub_82572460>(ctx, base, 0x82572460u); }
