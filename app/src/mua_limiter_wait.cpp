// mua-nx (2026-12-10, Mark's go): the game's frame limiter waits instead of spinning.
//
// Gold's main loop (the function at 0x82121BD8) holds each frame to its cap by reading the time in a loop: the
// clock object's seconds getter (vtable slot 0x28) -> igTimer's elapsed (slot 0x60) -> its current time (slot 0x8C)
// -> the counter read (mftb). The console profile of 2026-12-10 (out/console_runs/2026-12-10_gold_pgo3) had that
// chain at 15-20 % of the game thread's samples, holding one of the three cores the game thread shares with its two
// worker threads. Three loops, each closed by an fcmpu this hooks (app/renut_config.toml, [[midasm_hook]]):
//   0x82121C7C  fcmpu cr6,f1,f31   while now < target           (a = f1 now,     b = f31 target)
//   0x82121DF4  fcmpu cr6,f0,f13   while elapsed < [app+24]     (a = f0 elapsed, b = f13 the 1/31 s interval)
//   0x82121E64  fcmpu cr6,f0,f30   while elapsed < constant     (a = f0 elapsed, b = f30 the interval)
// In each, b - a is the time left in seconds. When more than kMargin is left this sleeps for the rest minus kMargin,
// and the game's own loop then reads the time and compares exactly as before: the loop ends under the same condition
// at the same moment or later by at most the sleep's overshoot (kMargin covers the console's). Only the number of
// time reads changes; the getter chain writes nothing but its own stack. mua_limiter_wait = false: the original spin.
// Not on by default on the PC, where a sleep can overshoot by a whole Windows timer tick.

#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/ppc.h>

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <thread>

#if defined(__SWITCH__)
#define MUA_LIMITER_WAIT_DEFAULT true
#else
#define MUA_LIMITER_WAIT_DEFAULT false
#endif

REXCVAR_DEFINE_BOOL(mua_limiter_wait, MUA_LIMITER_WAIT_DEFAULT, "MUA",
                    "The game's frame limiter sleeps until 1 ms before its deadline instead of reading the time in a "
                    "loop (the same exit condition; fewer time reads). false = the game's own spin");

namespace {
constexpr double kMargin = 0.001;    // seconds left for the game's own loop to spin
constexpr double kLongest = 0.1;     // more than this left: not a frame wait, leave it to the loop
std::atomic<uint32_t> g_sleeps{0};
std::atomic<uint64_t> g_slept_us{0};
std::atomic<int64_t> g_next_log_ns{0};
}  // namespace

void mua_limiter_wait(PPCRegister& a, PPCRegister& b) {
  static const bool on = REXCVAR_GET(mua_limiter_wait);
  if (!on) {
    return;
  }
  const double left = b.f64 - a.f64;
  if (!(left > kMargin) || left > kLongest) {  // also false for NaN
    return;
  }
  const auto sleep = std::chrono::duration<double>(left - kMargin);
  std::this_thread::sleep_for(sleep);
  g_sleeps.fetch_add(1, std::memory_order_relaxed);
  g_slept_us.fetch_add(uint64_t((left - kMargin) * 1e6), std::memory_order_relaxed);
  const int64_t now = std::chrono::duration_cast<std::chrono::nanoseconds>(
                          std::chrono::steady_clock::now().time_since_epoch()).count();
  int64_t next = g_next_log_ns.load(std::memory_order_relaxed);
  if (now >= next && g_next_log_ns.compare_exchange_strong(next, now + 10'000'000'000ll)) {
    if (next != 0) {
      const uint32_t n = g_sleeps.exchange(0, std::memory_order_relaxed);
      const uint64_t us = g_slept_us.exchange(0, std::memory_order_relaxed);
      REXLOG_INFO("[mua] frame limiter 10 s: {} waits slept, {:.1f} ms in all (mua_limiter_wait)", n, us / 1000.0);
    }
  }
}
