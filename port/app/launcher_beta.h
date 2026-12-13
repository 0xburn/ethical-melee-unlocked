// "Beta: new lobby system" (owner 12-04): one switch in the same release package, so the game files and
// their hashes (what YouGame's listing checks) are the same with it on or off. On: the launcher starts again in
// its beta mode and passes MELEE_LOBBY_BETA=1 to each game it starts (that start only, never a saved game
// setting). Off: everything exactly as before. Reports sent with it on say so (the note and X-MU-Beta), so the
// bug loop can tell beta reports from stable ones. Shared by the Windows and Linux launchers.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <string>

namespace launcher::beta {
// 1.0.65 offers the beta again (owner 12-07): a regular patch whose launcher can switch to the beta launcher and game.
// It stays off until the player turns it on. Set false to ship without it (no menu item, the saved line kept).
constexpr bool kShips = true;
constexpr const char* kIniLine = "lobbybeta=1";              // launcher.ini (older builds: no line = off)
constexpr const char* kIniOff = "lobbybeta=0";               // owner 12-13: the Beta is on by default; this line = the player left it
constexpr const char* kGameEnv = "MELEE_LOBBY_BETA";         // host/lobby_beta.h reads it in the game
constexpr const char* kLabel = "Beta: new lobby system (restarts the launcher)";
constexpr const char* kReportHeader = "X-MU-Beta: lobby";    // tools/crash_relay reads it
constexpr const char* kNoteMark = "[Beta: new lobby system]";
// The note a report carries: marked first when the beta is on. The relay posts the note as visible text, so the
// mark reaches every report even before the relay knows the header.
inline std::string mark_note(bool on, const std::string& note) {
  if (!on) return note;
  return note.empty() ? std::string(kNoteMark) : std::string(kNoteMark) + " " + note;
}
}  // namespace launcher::beta
