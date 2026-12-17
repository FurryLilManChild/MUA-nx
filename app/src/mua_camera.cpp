// mua-nx 0.9 (2026-12-15, Mark: "start the third-person camera for 0.9"): a third-person camera on the right stick, a
// player option, off by default (the game's own camera and picture).
//
// What the game's camera is (read from the 360 code; addresses are default.xex's, base 0x82000000):
//   The one camera object lives at 0x82980F28 (sub_821EC668 builds it on first use; its vtable is 0x8200F164).
//   Each frame its update (vtable +0xC4, sub_821EA6E8) moves "current" values toward "desired" ones:
//     look-at   desired +0xA8  current +0xB4      eye   desired +0xC8  current +0xD4
//     distance  desired +0x17C current +0x180     pitch desired +0x308 current +0x30C  (radians; +0x304 the base)
//     yaw       desired +0x2FC current +0x300     (radians: the eye-to-look-at direction's angle about Z, Z up)
//   then calls sub_821E72E0 (at 0x821EAAF0, r4 = camera +0xD4) to build the camera matrix at +0x198 from the eye and
//   the look-at; that matrix is what the renderer's camera is copied from (0x821EAB4C on).
//   Its settings (camera_dist 350, camera_min/max 205/350, camera_pitch 45, camera_north 30, camera_freeview ...)
//   are read by name in its reset (sub_821EB3C0) from the game's settings store.
//
// What this does, while mua_cam_third_person is on:
//   0x821EAAF0 (before the matrix): keep the game's eye and look-at, then put the eye on an orbit around the game's
//     look-at raised by mua_cam_tp_height: our yaw and pitch (the right stick) at our distance (mua_cam_tp_distance).
//   0x821EA6E8 (the update's entry, mua_cam_tp_hold, the default): give the game back its own eye and look-at, so its
//     own smoothing runs on its own numbers; from the matrix to the next update everything that reads the camera
//     (the renderer, the getters at vtable +0x88 / +0x90, the heroes' movement) sees ours, as on the PC mod, which
//     blocks the game's camera writes. With the hold off, 0x821EAAF4 (right after the matrix) gives them back: the
//     2026-12-15 test showed the picture then stays the game's. The camera does not collide with walls (as on the PC
//     mod).
//   The controller filter (rex::input::SetStateFilter): the right stick is ours while it is on (the game sees it
//     centred). mua_cam_tp_stick_turn can also turn the left sticks by the difference between our view and the
//     game's (off by default: the PC mod leaves the left stick alone).
//   Script commands: a cutscene (startCutScene ... endCutScene, cinematicStart ... cinematicEnd) and, unless
//     mua_cam_tp_over_scripts, a script's own camera move (cameraMove, cameraPan, cameraFocusToEntity ... until
//     cameraReset) give the picture back to the game's camera. Each is a [[midasm_hook]] at the command's handler
//     (the script command table at 0x82014244, 370 entries of name, signature, help, handler). Some cutscenes end
//     without endCutScene (the Helicarrier's opening, 2026-12-15), so a firm push of the right stick takes the camera
//     back (mua_cam_tp_stick_resume).
//
// mua_cam_log: one line a second (the game's camera, ours, the script state) and a line at each script event.

#include <fmt/format.h>
#include <rex/cvar.h>
#include <rex/input/input.h>
#include <rex/input/input_system.h>
#include <rex/logging.h>
#include <rex/ppc.h>
#include <rex/system/kernel_state.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>

REXCVAR_DEFINE_BOOL(mua_cam_third_person, false, "MUA",
                    "Third-person camera: a camera behind the heroes on the right stick (changes the picture; the "
                    "game's own camera when off)");
REXCVAR_DEFINE_INT32(mua_cam_tp_distance, 150, "MUA",
                      "Third-person camera: its distance from the heroes, in the game's units (the game's own camera "
                      "is 205 to 350)")
    .range(60, 400);
// 2026-12-16, camera test 2 (Mark: "lower the camera's origin point some ... closer to the character and the action,
// not sitting above the character"): the game's look-at is at the heroes' feet (its height follows the floor in the
// log), so 45 above it plus 15 degrees put the eye about 73 above the feet at Near. Now 25 and 8 degrees: about 40.
REXCVAR_DEFINE_INT32(mua_cam_tp_height, 25, "MUA",
                     "Third-person camera: how far above the heroes' feet (the game's look-at point) it aims")
    .range(0, 150);
REXCVAR_DEFINE_DOUBLE(mua_cam_tp_pitch, 8.0, "MUA",
                      "Third-person camera: its starting angle above the ground, in degrees")
    .range(-10.0, 80.0);
REXCVAR_DEFINE_DOUBLE(mua_cam_tp_turn_speed, 150.0, "MUA",
                      "Third-person camera: degrees a second at full right stick, left and right")
    .range(20.0, 500.0);
REXCVAR_DEFINE_DOUBLE(mua_cam_tp_tilt_speed, 70.0, "MUA",
                      "Third-person camera: degrees a second at full right stick, up and down")
    .range(10.0, 300.0);
REXCVAR_DEFINE_BOOL(mua_cam_tp_invert_y, false, "MUA", "Third-person camera: right stick up tilts the camera down");
REXCVAR_DEFINE_BOOL(mua_cam_tp_invert_x, false, "MUA", "Third-person camera: right stick right turns the other way");
REXCVAR_DEFINE_BOOL(mua_cam_tp_over_scripts, true, "MUA",
                    "Third-person camera: keep it during a level script's own camera moves outside cutscenes (the "
                    "scripted camera locks). Cutscenes always use the game's camera");
REXCVAR_DEFINE_INT32(mua_cam_tp_stick_turn, 0, "MUA",
                     "Third-person camera: turn the left stick to follow the camera (1 or -1; 0, the default: not at "
                     "all, the game's own movement follows the camera it reads)")
    .range(-1, 1);
REXCVAR_DEFINE_BOOL(mua_cam_tp_hold, true, "MUA",
                    "Third-person camera: keep our eye in the game's camera until its next update, so the renderer "
                    "and everything else that reads the camera sees ours (off: only the camera matrix is ours)");
REXCVAR_DEFINE_BOOL(mua_cam_tp_stick_resume, true, "MUA",
                    "Third-person camera: pushing the right stick past half way takes the camera back from a "
                    "cutscene or script camera");
REXCVAR_DEFINE_BOOL(mua_cam_log, false, "MUA",
                    "Third-person camera: a log line a second with the game's camera and ours, and one at each script "
                    "camera event (for testing)");

namespace {

constexpr uint32_t kCamera = 0x82980F28;
constexpr uint32_t kLookAt = 0xB4;  // current look-at, 3 floats
constexpr uint32_t kEye = 0xD4;     // current eye, 3 floats
constexpr float kPi = 3.14159265358979f;
constexpr float kDeg = kPi / 180.0f;

uint8_t* Base() {
  static uint8_t* const base = REX_KERNEL_MEMORY()->virtual_membase();
  return base;
}
float LoadF(uint32_t a) {
  uint32_t v;
  std::memcpy(&v, Base() + a, 4);
  v = __builtin_bswap32(v);
  float f;
  std::memcpy(&f, &v, 4);
  return f;
}
void StoreF(uint32_t a, float f) {
  uint32_t v;
  std::memcpy(&v, &f, 4);
  v = __builtin_bswap32(v);
  std::memcpy(Base() + a, &v, 4);
}
int64_t NowNs() {
  return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch())
      .count();
}

// Shared between the game thread (the camera hooks, the script hooks) and whatever thread reads the controllers.
std::atomic<bool> g_cutscene{false};       // startCutScene / cinematicStart until endCutScene / cinematicEnd
std::atomic<bool> g_script_camera{false};  // a script camera command until cameraReset / endCutScene
std::atomic<int64_t> g_applied_ns{0};      // the last frame our camera drew
std::atomic<float> g_turn{0.0f};           // our yaw minus the game's, radians (the left sticks' turn)
std::atomic<float> g_stick_x{0.0f};        // player one's right stick, -1..1, after the dead zone
std::atomic<float> g_stick_y{0.0f};

// The game thread's own (only the camera hooks touch these).
bool g_have_orbit = false;
float g_yaw = 0.0f;    // the eye's direction from the look-at, radians about Z
float g_pitch = 0.0f;  // radians above the ground
int64_t g_last_ns = 0;
float g_saved[6];      // the game's eye and look-at, given back after the matrix
bool g_saved_valid = false;
int64_t g_log_ns = 0;

bool Suspended() {
  if (g_cutscene.load(std::memory_order_relaxed)) return true;
  return g_script_camera.load(std::memory_order_relaxed) && !REXCVAR_GET(mua_cam_tp_over_scripts);
}

// Our camera is in the picture now: on, not handed to a script, and the game's camera updated within the last
// quarter second (not in a menu or a load).
bool Active() {
  return REXCVAR_GET(mua_cam_third_person) && !Suspended() &&
         NowNs() - g_applied_ns.load(std::memory_order_relaxed) < 250'000'000ll;
}

float StickAxis(int16_t v) {
  constexpr float kDead = 7849.0f;  // XInput's right-stick dead zone
  const float f = static_cast<float>(v);
  if (std::fabs(f) <= kDead) return 0.0f;
  const float s = (std::fabs(f) - kDead) / (32767.0f - kDead);
  return std::copysign(std::min(s, 1.0f), f);
}

void Event(const char* what) {
  if (REXCVAR_GET(mua_cam_log))
    REXLOG_INFO("[mua cam] {} (cutscene {}, script camera {})", what, g_cutscene.load(), g_script_camera.load());
}

void FilterPad(uint32_t user_index, rex::input::X_INPUT_STATE* state) {
  auto& pad = state->gamepad;
  if (!Active()) {
    if (user_index == 0) {
      g_stick_x.store(0.0f, std::memory_order_relaxed);
      g_stick_y.store(0.0f, std::memory_order_relaxed);
      // On hold for a cutscene or a script camera: a firm push of the right stick takes the camera back (the end of
      // some cutscenes never reaches the script hooks: the 2026-12-15 test stayed on hold after the Helicarrier's
      // opening).
      if (REXCVAR_GET(mua_cam_third_person) && REXCVAR_GET(mua_cam_tp_stick_resume) && Suspended() &&
          NowNs() - g_applied_ns.load(std::memory_order_relaxed) < 250'000'000ll &&
          (std::fabs(StickAxis(pad.thumb_rx)) > 0.5f || std::fabs(StickAxis(pad.thumb_ry)) > 0.5f)) {
        g_cutscene.store(false, std::memory_order_relaxed);
        g_script_camera.store(false, std::memory_order_relaxed);
        Event("right stick takes the camera back");
      }
    }
    return;
  }
  if (user_index == 0) {
    g_stick_x.store(StickAxis(pad.thumb_rx), std::memory_order_relaxed);
    g_stick_y.store(StickAxis(pad.thumb_ry), std::memory_order_relaxed);
    pad.thumb_rx = 0;
    pad.thumb_ry = 0;
  }
  const int32_t sign = REXCVAR_GET(mua_cam_tp_stick_turn);
  if (sign == 0) return;
  const float d = sign * g_turn.load(std::memory_order_relaxed);
  const float x = pad.thumb_lx, y = pad.thumb_ly;
  const float c = std::cos(d), s = std::sin(d);
  const auto clamp16 = [](float v) {
    return static_cast<int16_t>(std::lround(std::clamp(v, -32768.0f, 32767.0f)));
  };
  pad.thumb_lx = clamp16(x * c - y * s);
  pad.thumb_ly = clamp16(x * s + y * c);
}

struct InstallFilter {
  InstallFilter() { rex::input::SetStateFilter(FilterPad); }
} g_install_filter;

}  // namespace

// 0x821EAAF0, in the camera update before `bl sub_821E72E0` (the camera matrix): r31 the camera.
void mua_cam_apply(PPCRegister& camera) {
  g_saved_valid = false;
  if (!REXCVAR_GET(mua_cam_third_person) || camera.u32 != kCamera) {
    g_have_orbit = false;
    return;
  }
  const int64_t now = NowNs();
  const float dt = g_last_ns ? std::clamp((now - g_last_ns) * 1e-9f, 0.0f, 0.1f) : 0.0f;
  g_last_ns = now;

  const uint32_t cam = camera.u32;
  float eye[3], at[3];
  for (int k = 0; k < 3; ++k) {
    eye[k] = LoadF(cam + kEye + 4 * k);
    at[k] = LoadF(cam + kLookAt + 4 * k);
  }
  const float game_yaw = std::atan2(eye[1] - at[1], eye[0] - at[0]);
  if (!g_have_orbit) {  // first frame, or back from off: start behind the game's own view, at our pitch
    g_yaw = game_yaw;
    g_pitch = static_cast<float>(REXCVAR_GET(mua_cam_tp_pitch)) * kDeg;
    g_have_orbit = true;
  }
  if (REXCVAR_GET(mua_cam_log) && now - g_log_ns >= 1'000'000'000ll) {
    // Every second, on hold or not: the game's camera, ours, and the bytes that may tell a cutscene (the game manager
    // 0x8297716C's +0x31AD, which endCutScene's bit 0x80 is in; the manager at 0x82B68A40's +0x4DE9, startCutScene
    // and the cinematic commands' bits 0x40 and 0x80; the camera's +0x530 / +0x531).
    g_log_ns = now;
    REXLOG_INFO("[mua cam] game eye ({:.0f} {:.0f} {:.0f}) at ({:.0f} {:.0f} {:.0f}) yaw {:.0f} dist {:.0f}/{:.0f} "
                "pitch {:.0f}; ours yaw {:.0f} pitch {:.0f}; stick ({:.2f} {:.2f}); turn {:.0f}; cutscene {} script {}; "
                "cam {:02X} {:02X} game {:02X} mgr {:02X}",
                eye[0], eye[1], eye[2], at[0], at[1], at[2], game_yaw / kDeg, LoadF(cam + 0x17C), LoadF(cam + 0x180),
                LoadF(cam + 0x30C) / kDeg, g_yaw / kDeg, g_pitch / kDeg, g_stick_x.load(), g_stick_y.load(),
                g_turn.load() / kDeg, g_cutscene.load(), g_script_camera.load(), Base()[cam + 0x530],
                Base()[cam + 0x531], Base()[0x8297716Cu + 0x31AD], Base()[0x82B68A40u + 0x4DE9]);
  }
  if (Suspended()) {
    g_turn.store(0.0f, std::memory_order_relaxed);
    g_applied_ns.store(now, std::memory_order_relaxed);
    return;
  }

  float sx = g_stick_x.load(std::memory_order_relaxed);
  float sy = g_stick_y.load(std::memory_order_relaxed);
  if (REXCVAR_GET(mua_cam_tp_invert_x)) sx = -sx;
  if (REXCVAR_GET(mua_cam_tp_invert_y)) sy = -sy;
  g_yaw -= sx * static_cast<float>(REXCVAR_GET(mua_cam_tp_turn_speed)) * kDeg * dt;
  g_yaw = std::remainder(g_yaw, 2.0f * kPi);
  g_pitch -= sy * static_cast<float>(REXCVAR_GET(mua_cam_tp_tilt_speed)) * kDeg * dt;
  g_pitch = std::clamp(g_pitch, -10.0f * kDeg, 80.0f * kDeg);

  const float dist = static_cast<float>(REXCVAR_GET(mua_cam_tp_distance));
  const float h = static_cast<float>(REXCVAR_GET(mua_cam_tp_height));
  const float target[3] = {at[0], at[1], at[2] + h};
  const float cp = std::cos(g_pitch);
  const float new_eye[3] = {target[0] + dist * cp * std::cos(g_yaw), target[1] + dist * cp * std::sin(g_yaw),
                            target[2] + dist * std::sin(g_pitch)};

  for (int k = 0; k < 3; ++k) {
    g_saved[k] = eye[k];
    g_saved[3 + k] = at[k];
    StoreF(cam + kEye + 4 * k, new_eye[k]);
    StoreF(cam + kLookAt + 4 * k, target[k]);
  }
  g_saved_valid = true;
  g_turn.store(std::remainder(g_yaw - game_yaw, 2.0f * kPi), std::memory_order_relaxed);
  g_applied_ns.store(now, std::memory_order_relaxed);
}

static void GiveBack(uint32_t cam) {
  if (!g_saved_valid) return;
  g_saved_valid = false;
  for (int k = 0; k < 3; ++k) {
    StoreF(cam + kEye + 4 * k, g_saved[k]);
    StoreF(cam + kLookAt + 4 * k, g_saved[3 + k]);
  }
}

// 0x821EAAF4, right after the camera matrix is built. With mua_cam_tp_hold off the game gets its own eye and look-at
// back here (the 2026-12-15 test: then the picture stayed the game's, so something reads the camera's eye and look-at
// after the update: the vtable's getters +0x88 / +0x90 return +0xB4 / +0xD4).
void mua_cam_restore(PPCRegister& camera) {
  if (camera.u32 != kCamera || REXCVAR_GET(mua_cam_tp_hold)) return;
  GiveBack(camera.u32);
}

// 0x821EA6E8, the camera update's entry (r3 the camera): the game's own eye and look-at back before it updates them,
// so its smoothing runs on its own numbers; ours were in the camera from the last matrix until now.
void mua_cam_enter(PPCRegister& camera) {
  if (camera.u32 != kCamera) return;
  GiveBack(camera.u32);
}

// The script commands' handlers (entry).
void mua_cam_cut_begin(PPCRegister&) {
  g_cutscene.store(true, std::memory_order_relaxed);
  Event("cutscene starts");
}
void mua_cam_cut_end(PPCRegister&) {
  g_cutscene.store(false, std::memory_order_relaxed);
  g_script_camera.store(false, std::memory_order_relaxed);
  Event("cutscene ends");
}
void mua_cam_script_begin(PPCRegister&) {
  if (!g_script_camera.exchange(true, std::memory_order_relaxed)) Event("script camera starts");
}
void mua_cam_script_end(PPCRegister&) {
  if (g_script_camera.exchange(false, std::memory_order_relaxed)) Event("script camera ends");
}

// sub_821EB3C0 (the camera's reset, at each level start): nothing scripted carries over, and the orbit starts again
// behind the game's view.
void mua_cam_reset(PPCRegister&) {
  g_cutscene.store(false, std::memory_order_relaxed);
  g_script_camera.store(false, std::memory_order_relaxed);
  g_have_orbit = false;
  g_saved_valid = false;  // the reset sets the camera anew: the last level's eye is not given back over it
  Event("camera reset (level start)");
}
