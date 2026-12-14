// Send logs from inside the game (owner 12-06): the same report the launcher's Send logs makes (its zip,
// its privacy scrub, its relay, the beta mark: app/launcher_crash_zip.h, app/crash_relay_post.h), plus what
// only the running game knows at that moment. Opening it freezes a snapshot: the live log flushed up to that
// instant, the last minute of log lines and controller presses (a ring kept all the time), the online state
// (scene, the last 12 s of netplay frames: ping, rollbacks, waits, inputs), the settings file and a picture
// of the frame on screen. Typing the note afterwards never pushes the relevant lines out.
//
// Open it from Settings (Game, Help: Send logs), with Shift+F12, or with a controller: hold L + R + Z + D-pad Left
// for one second. The note is typed on the PC keyboard or with the controller's keyboard (A on the note).
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>

namespace host::send_logs {

// Every log line goes through here (host.cpp log_enqueue): kept with its time for the last 90 seconds.
void ring_text(const char* data, size_t len);
// One controller's buttons this frame (window.cpp, every polled frame): presses and releases go into the ring.
void note_pad(int port, uint16_t buttons, bool connected);
// A short event of our own ("menu: Send logs opened", "scene 2.1 -> 0xD.0"): into the ring, not the log file.
void note(const char* text);
// The controller that last pressed A (0 to 3): its keyboard types the note.
int last_a_port();

// Shift+F12 or the controller chord: open the dialog (and the settings panel under it) on the next frame.
void request();
bool take_request();

// The settings file the game saves (pc_settings.cpp tells it once it is known).
void set_settings_path(const std::string& path);

// Freeze the snapshot now: asks the renderer for a picture of the next presented frame too. The dialog
// waits for that picture (a few frames) before it draws, so the picture is the game, not the dialog.
void freeze();
bool frozen();
bool picture_ready();     // the frozen frame's picture is in (or gave up after a second)
void discard();           // Cancel: the snapshot is dropped, nothing sent

// Send the frozen snapshot with the player's note, on a thread. state(): 0 idle, 1 sending, 2 sent, 3 failed.
void send(const std::string& note);
int state();
std::string result();     // "Sent. Report r:..." or why it did not go out

// Tests: the report as it would be sent (the files in the zip), without posting it.
std::string snapshot_text_for_tests();

}  // namespace host::send_logs
