// Linux build: XInput's four slots over SDL2's game controllers (port/linux/compat/xinput.h).
// The GameCube adapter is left out: the game reads it directly over libusb (gc_adapter.cpp), and
// SDL's own GameCube driver would otherwise report the same controllers a second time.
// SPDX-License-Identifier: GPL-2.0-or-later
#include "xinput.h"
#include <SDL.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace host { void log(const char* fmt, ...); } // melee.log (--log-file)

namespace {
struct Slot { SDL_GameController* pad = nullptr; SDL_JoystickID id = -1; DWORD packet = 0; std::string name; uint16_t vendor = 0, product = 0; };
std::mutex g_mutex;
Slot g_slots[XUSER_MAX_COUNT];
bool g_ready = false;

bool skipped(uint16_t vendor, uint16_t product, bool steam_virtual) {
  // A Steam Controller's own receiver and cable (Valve 28DE: 1102, 1142, 1302, 1304): without Steam it is a mouse and
  // keyboard, and its gamepad side kept dropping out and being opened again, each time holding up the game (player
  // reports 1.0.67 and 1.0.69, "frame drops when Steam isn't open"). With Steam, the pad comes through Steam's own
  // virtual controller (28DE:11FF), which is kept. The Steam Deck's controls (28DE:1205) are kept too.
  // Only while Steam's own virtual controller is there to read instead (party 12-13, the newest Steam Controller on
  // SteamOS: "no input at all when opening on Steam"; Steam gave the game no virtual pad, and the raw one was skipped).
  // Without it the raw pad is read; the drop-out guard below still holds one that keeps reconnecting.
  if (vendor == 0x28DE && (product == 0x1102 || product == 0x1142 || product == 0x1302 || product == 0x1304)) return steam_virtual;
  return (vendor == 0x057E && product == 0x0337) ||   // Nintendo's Wii U / Switch GameCube adapter
         (vendor == 0x2E8A && product == 0x102B);     // the Lossless adapter in its lag-test mode
}

}  // namespace

// The Switch wired layout (owner 12-15, ZETETIK's PDP Wired Fight Pad Pro, 0E6F:0185: "A, R, -, + and HOME do not work").
// Such a pad sends HID buttons Y B A X L R ZL ZR - + LS RS HOME Capture, which the kernel names BTN_SOUTH, BTN_EAST,
// BTN_C, BTN_NORTH, BTN_WEST, BTN_Z, BTN_TL, BTN_TR, BTN_TL2, BTN_TR2, BTN_SELECT, BTN_START, BTN_MODE, BTN_THUMBL (SDL
// numbers them b0..b13 in that order), with its sticks on ABS_X, ABS_Y, ABS_Z, ABS_RZ (a0..a3) and the D-pad on hat 0.
// With no mapping of its own SDL guesses one from those names (SDL 2.30, LINUX_JoystickGetGamepadMapping): BTN_C and
// BTN_Z (A and R) are left out, ABS_Z and ABS_RZ (the C-stick) become the triggers, so - and + are left out and a
// C-stick at rest reads as half a trigger, and the C-stick itself is lost.
const char* linux_compat::kSwitchWiredLayout =
    "a:b2,b:b1,x:b3,y:b0,leftshoulder:b4,rightshoulder:b5,lefttrigger:b6,righttrigger:b7,back:b8,start:b9,"
    "leftstick:b10,rightstick:b11,guide:b12,misc1:b13,leftx:a0,lefty:a1,rightx:a2,righty:a3,"
    "dpup:h0.1,dpright:h0.2,dpdown:h0.4,dpleft:h0.8";

// True for the mapping SDL guesses from the button names for that layout: it never uses b2 or b5.
bool linux_compat::switch_guess_mapping(const char* mapping) {
  if (!mapping) return true;
  for (const char* b : {":b2,", ":b5,"}) if (std::strstr(mapping, b)) return false;
  const size_t n = std::strlen(mapping);
  for (const char* b : {":b2", ":b5"}) if (n >= 3 && std::strcmp(mapping + n - 3, b) == 0) return false;
  return true;
}

namespace {
// A Switch-type pad that is not Nintendo's, read through Linux's event devices (not SDL's own HID driver, which knows
// the layout) and given only SDL's guess: it gets the Switch wired layout before it is opened. A mapping from SDL's
// list, the player's SDL_GAMECONTROLLERCONFIG or SDL's HID driver names b2 or b5 and is left alone.
void switch_wired_layout(int i, uint16_t vendor, uint16_t product) {
  if (vendor == 0x057E || SDL_GameControllerTypeForIndex(i) != SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_PRO) return;
  const SDL_JoystickGUID guid = SDL_JoystickGetDeviceGUID(i);
  if (guid.data[14] != 0) return;   // 'h' SDL's HID driver, 'v' virtual, and the other drivers that map it themselves
  char* mapping = SDL_GameControllerMappingForDeviceIndex(i);
  const bool guess = linux_compat::switch_guess_mapping(mapping);
  SDL_free(mapping);
  if (!guess) return;
  char id[64];
  SDL_JoystickGetGUIDString(guid, id, sizeof id);
  const std::string line = std::string(id) + ",Switch wired controller," + linux_compat::kSwitchWiredLayout + ",platform:Linux";
  if (SDL_GameControllerAddMapping(line.c_str()) >= 0)
    host::log("pads: %04X:%04X uses the Switch wired layout (SDL's guess left out A, R, - and +)", unsigned(vendor), unsigned(product));
}

void rescan();
void ensure_init() {
  if (g_ready) return;
  // Joystick events are read from any thread; the window thread also pumps them.
  SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
  SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_GAMECUBE, "0");
  if (!(SDL_WasInit(SDL_INIT_GAMECONTROLLER) & SDL_INIT_GAMECONTROLLER)) SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER);
  g_ready = true;
}

// Pads that keep dropping out and coming back (a player's 1.0.67 log: a 28DE:1304 pad closed and reopened 179
// times, each reopen holding the game thread 50 to 65 ms): after three drops in a minute it waits 30 s.
struct Flap { uint16_t vendor, product; std::chrono::steady_clock::time_point at[3]; int n = 0;
              std::chrono::steady_clock::time_point hold_until{}; };
std::vector<Flap> g_flaps;
Flap& flap_of(uint16_t vendor, uint16_t product) {
  for (auto& f : g_flaps) if (f.vendor == vendor && f.product == product) return f;
  g_flaps.push_back({vendor, product});
  return g_flaps.back();
}

// Closes slots whose pad went away and fills free slots with newly attached pads, in SDL's order. On its own
// thread every half second: opening a pad can take tens of milliseconds, so it never runs on the game thread
// and never under g_mutex (the reads only wait for a slot to be filled or emptied).
void rescan() {
  std::vector<SDL_GameController*> gone;
  {
    std::lock_guard<std::mutex> lock(g_mutex);
    SDL_GameControllerUpdate();
    for (auto& s : g_slots)
      if (s.pad && !SDL_GameControllerGetAttached(s.pad)) {
        host::log("pads: slot %d closed", int(&s - g_slots));
        Flap& f = flap_of(s.vendor, s.product);
        const auto now = std::chrono::steady_clock::now();
        f.at[f.n++ % 3] = now;
        if (f.n >= 3 && now - f.at[f.n % 3] < std::chrono::seconds(60) && now >= f.hold_until) {
          f.hold_until = now + std::chrono::seconds(30);
          host::log("pads: %04X:%04X keeps dropping out: opened again in 30 s", unsigned(s.vendor), unsigned(s.product));
        }
        gone.push_back(s.pad); s = Slot{};
      }
  }
  for (auto* pad : gone) SDL_GameControllerClose(pad);
  const int count = SDL_NumJoysticks();
  bool steam_virtual = false;   // Steam Input's virtual controller (28DE:11FF) is attached
  for (int i = 0; i < count; ++i)
    if (SDL_JoystickGetDeviceVendor(i) == 0x28DE && SDL_JoystickGetDeviceProduct(i) == 0x11FF) steam_virtual = true;
  for (int i = 0; i < count; ++i) {
    const uint16_t vendor = SDL_JoystickGetDeviceVendor(i), product = SDL_JoystickGetDeviceProduct(i);
    if (skipped(vendor, product, steam_virtual)) continue;
    switch_wired_layout(i, vendor, product);   // before SDL_IsGameController: the guess must not be what opens it
    if (!SDL_IsGameController(i)) continue;
    const SDL_JoystickID id = SDL_JoystickGetDeviceInstanceID(i);
    if (vendor == 0x28DE && product != 0x11FF && product != 0x1205) {
      static bool said = false;
      if (!said) { said = true; host::log("pads: Steam Controller %04X read directly (Steam gave no virtual controller)", unsigned(product)); }
    }
    {
      std::lock_guard<std::mutex> lock(g_mutex);
      if (std::any_of(std::begin(g_slots), std::end(g_slots), [&](const Slot& s) { return s.pad && s.id == id; })) continue;
      if (std::none_of(std::begin(g_slots), std::end(g_slots), [](const Slot& s) { return !s.pad; })) break;
      if (std::chrono::steady_clock::now() < flap_of(vendor, product).hold_until) continue;
    }
    SDL_GameController* pad = SDL_GameControllerOpen(i);   // slow: outside the lock
    if (!pad) continue;
    std::lock_guard<std::mutex> lock(g_mutex);
    auto free_slot = std::find_if(std::begin(g_slots), std::end(g_slots), [](const Slot& s) { return !s.pad; });
    if (free_slot == std::end(g_slots)) { SDL_GameControllerClose(pad); break; }
    free_slot->pad = pad; free_slot->id = id; free_slot->vendor = vendor; free_slot->product = product;
    const char* name = SDL_GameControllerName(pad);
    free_slot->name = name ? name : "Controller";
    // The pad's id and SDL type only, never its name (names can be user-set).
    host::log("pads: slot %d <- vid:pid %04X:%04X type %d", int(free_slot - g_slots), unsigned(vendor), unsigned(product),
              int(SDL_GameControllerGetType(pad)));
  }
}

// The first call scans at once (pads ready for the first read), then a thread keeps scanning.
void start_scanner() {
  static std::once_flag once;
  std::call_once(once, [] {
    { std::lock_guard<std::mutex> lock(g_mutex); ensure_init(); }
    rescan();
    std::thread([] { for (;;) { std::this_thread::sleep_for(std::chrono::milliseconds(500)); rescan(); } }).detach();
  });
}

short axis(SDL_GameController* pad, SDL_GameControllerAxis a, bool invert) {
  int v = SDL_GameControllerGetAxis(pad, a);
  if (invert) v = -v - 1;
  return (short)std::clamp(v, -32768, 32767);
}
BYTE trigger(SDL_GameController* pad, SDL_GameControllerAxis a) {
  return (BYTE)std::clamp(SDL_GameControllerGetAxis(pad, a) * 255 / 32767, 0, 255);
}
}  // namespace

DWORD XInputGetState(DWORD index, XINPUT_STATE* state) {
  if (index >= XUSER_MAX_COUNT || !state) return ERROR_DEVICE_NOT_CONNECTED;
  start_scanner();
  std::lock_guard<std::mutex> lock(g_mutex);
  Slot& s = g_slots[index];
  if (!s.pad) return ERROR_DEVICE_NOT_CONNECTED;
  SDL_GameController* p = s.pad;
  XINPUT_GAMEPAD g{};
  auto bit = [&](SDL_GameControllerButton b, WORD mask) { if (SDL_GameControllerGetButton(p, b)) g.wButtons |= mask; };
  bit(SDL_CONTROLLER_BUTTON_DPAD_UP, XINPUT_GAMEPAD_DPAD_UP);
  bit(SDL_CONTROLLER_BUTTON_DPAD_DOWN, XINPUT_GAMEPAD_DPAD_DOWN);
  bit(SDL_CONTROLLER_BUTTON_DPAD_LEFT, XINPUT_GAMEPAD_DPAD_LEFT);
  bit(SDL_CONTROLLER_BUTTON_DPAD_RIGHT, XINPUT_GAMEPAD_DPAD_RIGHT);
  bit(SDL_CONTROLLER_BUTTON_START, XINPUT_GAMEPAD_START);
  bit(SDL_CONTROLLER_BUTTON_BACK, XINPUT_GAMEPAD_BACK);
  bit(SDL_CONTROLLER_BUTTON_LEFTSTICK, XINPUT_GAMEPAD_LEFT_THUMB);
  bit(SDL_CONTROLLER_BUTTON_RIGHTSTICK, XINPUT_GAMEPAD_RIGHT_THUMB);
  bit(SDL_CONTROLLER_BUTTON_LEFTSHOULDER, XINPUT_GAMEPAD_LEFT_SHOULDER);
  bit(SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, XINPUT_GAMEPAD_RIGHT_SHOULDER);
  bit(SDL_CONTROLLER_BUTTON_A, XINPUT_GAMEPAD_A);
  bit(SDL_CONTROLLER_BUTTON_B, XINPUT_GAMEPAD_B);
  bit(SDL_CONTROLLER_BUTTON_X, XINPUT_GAMEPAD_X);
  bit(SDL_CONTROLLER_BUTTON_Y, XINPUT_GAMEPAD_Y);
  g.bLeftTrigger = trigger(p, SDL_CONTROLLER_AXIS_TRIGGERLEFT);
  g.bRightTrigger = trigger(p, SDL_CONTROLLER_AXIS_TRIGGERRIGHT);
  // SDL's Y axes grow downward; XInput's grow upward.
  g.sThumbLX = axis(p, SDL_CONTROLLER_AXIS_LEFTX, false);
  g.sThumbLY = axis(p, SDL_CONTROLLER_AXIS_LEFTY, true);
  g.sThumbRX = axis(p, SDL_CONTROLLER_AXIS_RIGHTX, false);
  g.sThumbRY = axis(p, SDL_CONTROLLER_AXIS_RIGHTY, true);
  if (std::memcmp(&g, &state->Gamepad, sizeof g) != 0) ++s.packet;
  state->dwPacketNumber = s.packet;
  state->Gamepad = g;
  return ERROR_SUCCESS;
}

DWORD XInputSetState(DWORD index, XINPUT_VIBRATION* vibration) {
  if (index >= XUSER_MAX_COUNT || !vibration) return ERROR_DEVICE_NOT_CONNECTED;
  std::lock_guard<std::mutex> lock(g_mutex);
  ensure_init();
  Slot& s = g_slots[index];
  if (!s.pad) return ERROR_DEVICE_NOT_CONNECTED;
  // XInput holds a level until told otherwise; SDL needs a duration, so a long one is renewed by
  // each call and a zero level stops it.
  SDL_GameControllerRumble(s.pad, vibration->wLeftMotorSpeed, vibration->wRightMotorSpeed,
                           (vibration->wLeftMotorSpeed || vibration->wRightMotorSpeed) ? 10000 : 0);
  return ERROR_SUCCESS;
}

DWORD XInputGetCapabilities(DWORD index, DWORD, XINPUT_CAPABILITIES* caps) {
  if (index >= XUSER_MAX_COUNT || !caps) return ERROR_DEVICE_NOT_CONNECTED;
  start_scanner();
  std::lock_guard<std::mutex> lock(g_mutex);
  if (!g_slots[index].pad) return ERROR_DEVICE_NOT_CONNECTED;
  std::memset(caps, 0, sizeof *caps);
  caps->Type = 1; caps->SubType = 1;
  caps->Vibration.wLeftMotorSpeed = caps->Vibration.wRightMotorSpeed = SDL_GameControllerHasRumble(g_slots[index].pad) ? 0xFFFF : 0;
  return ERROR_SUCCESS;
}

const char* linux_compat::xinput_name(DWORD index) {
  if (index >= XUSER_MAX_COUNT) return "";
  std::lock_guard<std::mutex> lock(g_mutex);
  return g_slots[index].pad ? g_slots[index].name.c_str() : "";
}

bool linux_compat::xinput_is_gamecube_family(DWORD index) {
  if (index >= XUSER_MAX_COUNT) return false;
  std::lock_guard<std::mutex> lock(g_mutex);
  const Slot& s = g_slots[index];
  return s.pad && s.vendor == 0x057E;
}
