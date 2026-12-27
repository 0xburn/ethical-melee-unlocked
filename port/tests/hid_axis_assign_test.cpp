// A generic pad's stick pushed while one of its direction boxes waits (Aj.Ptm 12-25, a GameCube adapter in PC mode: the
// C-stick's box waited for a button for good). The axis takes the role, and each of the four directions, pushed for
// its own box, comes out as that direction whichever way round the pad reports it.
// SPDX-License-Identifier: GPL-2.0-or-later
#include "../runtime/host/hid_pad.cpp"
#include <cstdio>

namespace host { void log(const char*, ...) {} }   // hid_pad.cpp logs each choice

using namespace host;
static int failures = 0;
#define CHECK(x) do { if (!(x)) { std::printf("FAIL line %d: %s\n", __LINE__, #x); ++failures; } } while (0)

// The pad's report as the reader keeps it: 8-bit axes, 0..255, centred on 128.
static void push(int axis, int raw) {
  Slot& s = g_slots[0];
  s.raw[axis] = s.val[axis] = raw;
  s.dec[axis] = hid_stick_value(0, 255, 8, (unsigned long)raw, kStickDeclared, false);
}
// What the game then reads on that role, the reader's own steps: the value, HID's Y turned, then the Invert switch.
static int read(int role, int axis) {
  const bool y = role == HID_ROLE_STICK_Y || role == HID_ROLE_CSTICK_Y;
  const int v = hid_stick_value(0, 255, 8, (unsigned long)g_slots[0].val[axis], kStickDeclared, y);
  return g_hid_stick_invert[0] & (1u << role) ? -v : v;
}

int main() {
  Slot& s = g_slots[0];
  s.ready = true;
  for (int i = 0; i < 6; ++i) { s.axes[i].usage = kAxisOrder[i]; s.axes[i].logical_max = 255; s.axes[i].bits = 8; s.axes[i].present = true; push(i, 128); }
  struct { int role, axis; } sticks[] = {{HID_ROLE_CSTICK_X, 5}, {HID_ROLE_CSTICK_Y, 2}, {HID_ROLE_STICK_X, 0}, {HID_ROLE_STICK_Y, 1}};
  for (const auto& st : sticks)
    for (int raw : {0, 255})
      for (bool negative : {false, true}) {
        g_hid_stick_invert[0] = 0;
        hidpad_axis_capture_begin(0);
        CHECK(hidpad_axis_capture_poll(0) == -1);   // nothing moved: the box keeps waiting
        push(st.axis, raw);
        CHECK(hidpad_axis_capture_poll(0) == st.axis);
        hidpad_assign_axis(0, st.role, st.axis, negative);
        CHECK(g_hid_axis_role[0][st.role] == st.axis);
        CHECK(negative ? read(st.role, st.axis) < -100 : read(st.role, st.axis) > 100);
        push(st.axis, 255 - raw);                     // the other way is the other direction
        CHECK(negative ? read(st.role, st.axis) > 100 : read(st.role, st.axis) < -100);
        push(st.axis, 128);
      }
  if (!failures) std::printf("hid axis assign: ok\n");
  return failures != 0;
}
