// mua-nx (2026-12-10, Mark: "Find a draw-distance setting"): a cap on the game's shadow-casting lights, a picture
// setting (off by default: the game's own shadows).
//
// The game has no draw distance or detail setting (none in alchemy.ini, build.ini or the code's setting names). What
// it does have: a PC frame capture in the Helicarrier (out/pc_runs/shadow1, 2026-12-10) had 1,484 draws, of which
//   445  the shadow atlas (1040x1024 depth, eight 512 maps, resolved into a 1024x2048 texture)
//   688  a 512x512 float pass of the scene, then one draw combining it with the atlas into a shadow mask
//   347  the main view (depth pre-pass and colour), 136 of whose draws sample that mask
// so about three draws in four exist for the shadows, each with its game-thread cost (material setup, Direct3D calls,
// Renut's recording) on the thread that holds the heavy Helicarrier frames under 30 fps at stock clocks.
//
// The shadow renderer's object holds its shadow-light count at +0x964C (38476), read in two places:
//   sub_823AF1D0 (the lights' map layout and culling):  lwzx r11 at 0x823AF1F4, then cmpwi r11,4 at 0x823AF1F8
//   sub_823AD498 (the lights' shader values; its result gates sub_823AE970, which draws every shadow pass):
//                                                       lwzx r29 at 0x823AD4B8, then cmpwi r29,4 at 0x823AD4BC
// Each [[midasm_hook]] (app/renut_config.toml) runs before the compare and lowers the loaded count to the cap; the
// game clamps it to 4 itself right after. Nothing is written to guest memory: with the cap the game behaves as if the
// level had that many shadow lights.
//
// mua_shadow_lights: -1 the game's own count (default); 0 no shadow lights; 1-3 at most that many.
// mua_shadow_ab_s (a measuring aid): N > 0 alternates the game's own count and the cap every N seconds of the run and
// logs each switch, so one run gives both frame rates (the 10 s renderer reports carry the fps).

#include <fmt/format.h>
#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/ppc.h>
#include <rex/system/kernel_state.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <string>

REXCVAR_DEFINE_INT32(mua_shadow_lights, -1, "MUA",
                     "Shadow-casting lights at most: -1 the game's own (default), 0 none (no shadows: changes the "
                     "picture), 1-3 at most that many")
    .range(-1, 4);
REXCVAR_DEFINE_INT32(mua_shadow_ab_s, 0, "MUA",
                     "Measuring aid: N > 0 alternates the game's own shadow lights and mua_shadow_lights every N "
                     "seconds and logs each switch. 0 off")
    .range(0, 600);

namespace {
std::atomic<int64_t> g_start_ns{0};
std::atomic<int32_t> g_last_phase{-1};

int64_t NowNs() {
  return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch())
      .count();
}

// The cap in force now: -1 none.
int32_t CapNow() {
  const int32_t cap = REXCVAR_GET(mua_shadow_lights);
  if (cap < 0) return -1;
  const int32_t ab = REXCVAR_GET(mua_shadow_ab_s);
  if (ab <= 0) return cap;
  int64_t start = g_start_ns.load(std::memory_order_relaxed);
  const int64_t now = NowNs();
  if (start == 0) {
    g_start_ns.compare_exchange_strong(start, now);
    start = g_start_ns.load(std::memory_order_relaxed);
  }
  const int32_t phase = int32_t(((now - start) / (int64_t(ab) * 1000000000)) & 1);
  if (g_last_phase.exchange(phase) != phase)
    REXLOG_INFO("[mua] shadow A/B: {} from now ({} s phases; mua_shadow_lights {})",
                phase ? "capped" : "the game's own shadows", ab, cap);
  return phase ? cap : -1;
}
}  // namespace

void mua_shadow_lights(PPCRegister& count) {
  const int32_t cap = CapNow();
  if (cap >= 0 && int32_t(count.u32) > cap) count.u64 = uint32_t(cap);
}

// mua-nx (2026-12-15, Mark: "can we apply labels to these options, and have EACH of them be toggle-able?"): each of
// the up to four shadow lights on or off by itself, with a label that says what it is in the scene being played.
//
// The shadow renderer (r14 in sub_823AF1D0) keeps its lights at +0x940C, 144 bytes each, the count at +0x964C right
// after the four. A light: +0x00 four floats the shader takes first (sub_823AD498: its colour, by the look),
// +0x10 its position, +0x44 its radius; two shadow maps each (a light's two halves, the second with the plane
// turned round), eight in all, the atlas's eight 512 maps.
// sub_823AF1D0's loop over the lights (r19 the light, from loc_823AF268) first marks both of a light's maps unused
// (the per-map bytes at r31+208, set to 1), then tests the light's sphere against the view: outside (r9 = 1 at
// loc_823AF318) it goes straight to the next light (loc_823AF6C0). After the loop the map mask (+56+1520, read again
// as +1576 by sub_823AD498) is built anew from those bytes, every frame, so a light that took that branch has no
// map drawn, no slot in the shadow shader's constants, and nothing left for a later frame.
// The hook (before 0x823AF318's clrlwi r11,r9,24) sends a switched-off light down that same branch: the game's own
// path for a light out of view. Nothing is written to guest memory; switched on again it is back the next frame.
REXCVAR_DEFINE_BOOL(mua_shadow_light1, true, "MUA", "Shadow light 1 on (the game's own); false: it casts no shadow");
REXCVAR_DEFINE_BOOL(mua_shadow_light2, true, "MUA", "Shadow light 2 on (the game's own); false: it casts no shadow");
REXCVAR_DEFINE_BOOL(mua_shadow_light3, true, "MUA", "Shadow light 3 on (the game's own); false: it casts no shadow");
REXCVAR_DEFINE_BOOL(mua_shadow_light4, true, "MUA", "Shadow light 4 on (the game's own); false: it casts no shadow");

namespace {
struct LightSeen {
  std::atomic<int64_t> at_ns{0};  // the last frame the game's loop reached it
  std::atomic<bool> in_view{false};
  std::atomic<uint32_t> rgb[3]{};  // its first three floats, as bits
  std::atomic<uint32_t> pos[3]{};
  std::atomic<uint32_t> radius{0};
};
LightSeen g_seen[4];
std::atomic<int64_t> g_log_ns{0};

float AsFloat(uint32_t bits) {
  float f;
  std::memcpy(&f, &bits, 4);
  return f;
}
uint32_t LoadBE32(const uint8_t* base, uint32_t address) {
  uint32_t v;
  std::memcpy(&v, base + address, 4);
  return __builtin_bswap32(v);
}
bool LightOn(uint32_t i) {
  switch (i) {
    case 0: return REXCVAR_GET(mua_shadow_light1);
    case 1: return REXCVAR_GET(mua_shadow_light2);
    case 2: return REXCVAR_GET(mua_shadow_light3);
    case 3: return REXCVAR_GET(mua_shadow_light4);
  }
  return true;
}

// The ten-second line: every light the loop reached, with its raw numbers (for the labels' next round).
void LogLights(int64_t now) {
  int64_t last = g_log_ns.load(std::memory_order_relaxed);
  if (now - last < 10'000'000'000ll || !g_log_ns.compare_exchange_strong(last, now)) return;
  std::string line;
  for (int i = 0; i < 4; ++i) {
    const LightSeen& s = g_seen[i];
    if (now - s.at_ns.load(std::memory_order_relaxed) > 1'000'000'000ll) continue;
    line += fmt::format(" | {} {} {}: rgb {:.2f} {:.2f} {:.2f}, at {:.0f} {:.0f} {:.0f}, radius {:.0f}", i + 1,
                        s.in_view.load() ? "in view" : "out of view", LightOn(i) ? "on" : "OFF",
                        AsFloat(s.rgb[0].load()), AsFloat(s.rgb[1].load()), AsFloat(s.rgb[2].load()),
                        AsFloat(s.pos[0].load()), AsFloat(s.pos[1].load()), AsFloat(s.pos[2].load()),
                        AsFloat(s.radius.load()));
  }
  if (!line.empty()) REXLOG_INFO("[mua] shadow lights 10 s:{}", line);
}
}  // namespace

void mua_shadow_light_skip(PPCRegister& out_of_view, PPCRegister& light, PPCRegister& renderer) {
  const uint32_t i = light.u32;
  if (i >= 4) return;
  const int64_t now = NowNs();
  LightSeen& s = g_seen[i];
  s.at_ns.store(now, std::memory_order_relaxed);
  s.in_view.store((out_of_view.u32 & 0xFF) == 0, std::memory_order_relaxed);
  static const uint8_t* const base = REX_KERNEL_MEMORY()->virtual_membase();
  const uint32_t rec = renderer.u32 + 0x940C + i * 144;
  for (int k = 0; k < 3; ++k) {
    s.rgb[k].store(LoadBE32(base, rec + k * 4), std::memory_order_relaxed);
    s.pos[k].store(LoadBE32(base, rec + 0x10 + k * 4), std::memory_order_relaxed);
  }
  s.radius.store(LoadBE32(base, rec + 0x44), std::memory_order_relaxed);
  LogLights(now);
  if (!LightOn(i)) out_of_view.u64 = 1;
}

// The menu's label for light n (1-4): what it is in the scene now (game_menu.cpp, drawn each frame the menu is up).
std::string MuaShadowLightLabel(int n) {
  if (n < 1 || n > 4) return {};
  const LightSeen& s = g_seen[n - 1];
  std::string label = "Shadow light " + std::to_string(n);
  if (NowNs() - s.at_ns.load(std::memory_order_relaxed) > 1'000'000'000ll) return label + " (none here)";
  const float r = AsFloat(s.rgb[0].load()), g = AsFloat(s.rgb[1].load()), b = AsFloat(s.rgb[2].load());
  const float hi = std::max({r, g, b}), lo = std::min({r, g, b});
  const char* tone = "";
  if (hi > 0.0f && hi < 100.0f) {
    if (hi - lo < 0.12f * hi) tone = "white";
    else if (r == hi) tone = g > 0.6f * r ? "warm" : "red";
    else if (b == hi) tone = g > 0.6f * b ? "cool" : "blue";
    else tone = "green";
  }
  label += " (";
  if (*tone) label += std::string(tone) + ", ";
  label += s.in_view.load() ? "in view)" : "out of view)";
  return label;
}
