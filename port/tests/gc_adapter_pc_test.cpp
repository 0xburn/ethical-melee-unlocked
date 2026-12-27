// A GameCube adapter with its switch on PC (Aj.Ptm 12-25: "my right stick isn't pairing"), through the real reader:
// the device answers here are the adapter's own as players' logs hold them (0079:1844, six 8-bit axes, a hat, buttons 1-16),
// the reports the values those logs show. SPDX-License-Identifier: GPL-2.0-or-later
#define NOMINMAX
#include <windows.h>
#include <hidsdi.h>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace host { void log(const char*, ...) {} }

struct AdapterReport { uint8_t x = 128, y = 128, z = 128, rx = 0, ry = 0, rz = 128; uint8_t hat = 8, pad = 0; uint16_t buttons = 0; };
static unsigned g_product = 0x1844;

static UINT fake_device_info(HANDLE, UINT what, LPVOID out, UINT* size) {
  if (what == RIDI_DEVICEINFO) {
    auto* i = (RID_DEVICE_INFO*)out;
    i->dwType = RIM_TYPEHID; i->hid.dwVendorId = 0x0079; i->hid.dwProductId = g_product; i->hid.usUsagePage = 1; i->hid.usUsage = 4;
    return sizeof *i;
  }
  const UINT want = what == RIDI_DEVICENAME ? 8 : 4;   // characters of a path, bytes of parsed data
  if (!out) { *size = want; return 0; }
  std::memset(out, 0, want); return want;
}
static HANDLE fake_open() { return INVALID_HANDLE_VALUE; }
static const USAGE kUsages[7] = {0x35, 0x32, 0x31, 0x30, 0x34, 0x33, 0x39};   // the order the logs list them in
static NTSTATUS fake_caps(PHIDP_PREPARSED_DATA, HIDP_CAPS* c) {
  *c = {}; c->NumberInputValueCaps = 7; c->NumberInputButtonCaps = 1; c->NumberLinkCollectionNodes = 2; c->InputReportByteLength = 10;
  return HIDP_STATUS_SUCCESS;
}
static NTSTATUS fake_values(HIDP_VALUE_CAPS* v, USHORT* n) {
  *n = 7;
  for (int i = 0; i < 7; ++i) {
    v[i] = {}; v[i].UsagePage = 1; v[i].NotRange.Usage = kUsages[i]; v[i].NotRange.DataIndex = (USHORT)i;
    v[i].LogicalMax = kUsages[i] == 0x39 ? 7 : 255; v[i].BitSize = kUsages[i] == 0x39 ? 4 : 8;
  }
  return HIDP_STATUS_SUCCESS;
}
static NTSTATUS fake_buttons(HIDP_BUTTON_CAPS* b, USHORT* n) {
  *n = 1; b[0] = {}; b[0].UsagePage = 9; b[0].IsRange = TRUE; b[0].Range.UsageMin = 1; b[0].Range.UsageMax = 16; return HIDP_STATUS_SUCCESS;
}
static NTSTATUS fake_value(USAGE usage, ULONG* out, PCHAR report) {
  const AdapterReport& r = *(const AdapterReport*)report;
  switch (usage) {
    case 0x30: *out = r.x; break; case 0x31: *out = r.y; break; case 0x32: *out = r.z; break;
    case 0x33: *out = r.rx; break; case 0x34: *out = r.ry; break; case 0x35: *out = r.rz; break;
    case 0x39: *out = r.hat; break; default: return HIDP_STATUS_USAGE_NOT_FOUND;
  }
  return HIDP_STATUS_SUCCESS;
}
static NTSTATUS fake_pressed(USAGE_AND_PAGE* list, ULONG* n, PCHAR report) {
  ULONG k = 0;
  for (int b = 0; b < 16; ++b) if (((const AdapterReport*)report)->buttons >> b & 1) list[k++] = {(USAGE)(b + 1), 9};
  *n = k; return HIDP_STATUS_SUCCESS;
}
#undef GetRawInputDeviceInfo
#define GetRawInputDeviceInfoW fake_device_info
#define CreateFileA(...) fake_open()
#define HidP_GetCaps fake_caps
#define HidP_GetValueCaps(type, v, n, data) fake_values(v, n)
#define HidP_GetButtonCaps(type, b, n, data) fake_buttons(b, n)
#define HidP_GetUsageValue(type, page, coll, usage, out, data, report, size) fake_value(usage, out, report)
#define HidP_MaxUsageListLength(type, page, data) 16
#define HidP_GetUsagesEx(type, coll, list, n, data, report, size) fake_pressed(list, n, report)
#include "../runtime/host/hid_pad.cpp"

using namespace host;
static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++failures; } } while (0)

static HANDLE g_dev = (HANDLE)1;
static const PadState& send(const AdapterReport& r) { hidpad_raw_input(g_dev, (const uint8_t*)&r, sizeof r, 1); return g_slots[0].pad; }

// `rest_l`, `rest_r`: where the controller's triggers rest. `first`: what the socket sends before the controller's own data.
static void play(const AdapterReport* first, uint8_t rest_l, uint8_t rest_r) {
  g_slots[0] = {};
  if (first) send(*first);
  AdapterReport rest; rest.rx = rest_l; rest.ry = rest_r;
  const PadState& p = send(rest);
  CHECK(hidpad_gc_adapter(0));
  CHECK(p.sub_x == 0 && std::abs(p.sub_y) <= 1 && p.stick_x == 0 && std::abs(p.stick_y) <= 1 && p.trig_l == 0 && p.trig_r == 0);
  AdapterReport r = rest;
  r.rz = 228; send(r); CHECK(p.sub_x >= 98 && std::abs(p.sub_y) <= 1);     // C right
  r.rz = 28;  send(r); CHECK(p.sub_x <= -98 && std::abs(p.sub_y) <= 1);    // C left
  r = rest; r.z = 28; send(r); CHECK(p.sub_y >= 98 && p.sub_x == 0);       // C up: a HID Y grows downward
  r.z = 228; send(r); CHECK(p.sub_y <= -98 && p.sub_x == 0);               // C down
  r = rest; r.rx = 220; send(r); CHECK(p.trig_l > 180 && p.trig_r == 0 && p.sub_x == 0 && std::abs(p.sub_y) <= 1);
  r = rest; r.ry = 220; send(r); CHECK(p.trig_r > 180 && p.trig_l == 0);
  send(rest); r = rest; r.rx = 254; send(r); CHECK(p.trig_l >= 254 - rest_l - 1);   // the second pull reads as the first
  r = rest; r.x = 208; send(r); CHECK(p.stick_x == 80);
  send(rest); CHECK(p.trig_l == 0 && p.trig_r == 0 && p.sub_x == 0);
}

int main() {
  AdapterReport empty, centred; centred.rx = centred.ry = 128;
  for (unsigned id : {0x1843u, 0x1844u, 0x1846u}) {
    g_product = id;
    play(nullptr, 0, 0);
    play(nullptr, 30, 36);       // an official pad (report 10-10: past the old limit, its C-stick read up-left)
    play(&empty, 30, 36);        // the socket's empty report first
    play(&centred, 30, 36);      // report 11-29: every axis centred first
  }
  // The buttons, as Aj.Ptm had to bind them by hand (the picture's numbers count from 1).
  const HidBindings b = gc_adapter_bindings();
  const struct { BindAction a; int button; } want[] = {{BindAction::X, 1}, {BindAction::A, 2}, {BindAction::B, 3}, {BindAction::Y, 4},
      {BindAction::L, 5}, {BindAction::R, 6}, {BindAction::Z, 8}, {BindAction::Start, 10}, {BindAction::DUp, 13},
      {BindAction::DRight, 14}, {BindAction::DDown, 15}, {BindAction::DLeft, 16}};
  for (const auto& w : want) CHECK(b.mask[(size_t)w.a] == 1u << (w.button - 1));
  AdapterReport press; press.buttons = 1u << 1; send(press); CHECK(g_slots[0].buttons == b.mask[(size_t)BindAction::A]);
  g_product = 0x1832; g_slots[0] = {}; send(AdapterReport{}); CHECK(!hidpad_gc_adapter(0));   // another Mayflash device is not one
  if (!failures) std::printf("gc adapter in PC mode: ok\n");
  return failures != 0;
}
