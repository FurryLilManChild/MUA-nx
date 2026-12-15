// mua-nx (2026-12-04): the RENUT=OFF build (the SDK's emulated GPU only) links.
//
// The base is built with Renut on; with BANJO_RENUT_RENDERER=OFF, files that are always compiled (mua_keys.cpp's
// frame cap, the profiler and its overlay) still call into display_sync.cpp, perf/frame_stats.cpp and
// banjo_renut_tuning.cpp, which cmake/banjo_renut_gpu.cmake adds only with Renut. Without Renut none of those features
// exists, so each answer here is the "off" one: no display pacing, no queue drain, no per-mode MSAA or SMAA keys, empty
// frame statistics. Compiled only when BANJO_RENUT_RENDERER is OFF (app/CMakeLists.txt); the Renut build never sees it.
#include <cstdint>

#include "renut_engine/display_sync.h"
#include "renut_engine/perf/frame_stats.h"

namespace banjo::display_sync {
uint64_t WaitRefresh(uint64_t seen, uint64_t) { return seen; }
void Start() {}
uint64_t NextRelease(uint64_t, uint64_t, uint64_t, bool *anchored) {
  if (anchored) *anchored = false;
  return 0;  // "the display's refresh is not known": the limiter keeps its own timer
}
void NoteRelease(uint64_t, bool) {}
void NotePresented(uint64_t) {}
bool QueueDrainOn() { return false; }
bool FramePacingOn() { return false; }
void WaitForFrameStart() {}
bool TakeHold() { return false; }
}  // namespace banjo::display_sync

namespace banjo::renut_gpu {
bool MsaaPerMode() { return false; }
bool SmaaPerMode() { return false; }
}  // namespace banjo::renut_gpu

namespace renut::frame_stats {
void OnGameThreadWait(double, int) {}
Snapshot Get() { return {}; }
PacingSnapshot GetPacingSnapshot() { return {}; }
}  // namespace renut::frame_stats
