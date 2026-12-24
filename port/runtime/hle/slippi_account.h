// Shared, read-only account discovery for the launcher and both game engines.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <nlohmann/json.hpp>
#include "../host/test_env.h"
#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

namespace slippi::account {
struct Profile {
  std::filesystem::path file;
  nlohmann::json data;
  explicit operator bool() const { return !file.empty(); }
};

inline std::string text(const nlohmann::json& data, const char* key) {
  if (!data.is_object()) return {};
  const auto value = data.find(key);
  return value != data.end() && value->is_string() ? value->get<std::string>() : std::string();
}

inline Profile read(const std::filesystem::path& file) {
  std::ifstream input(file, std::ios::binary);
  if (!input) return {};
  try {
    auto data = nlohmann::json::parse(input, nullptr, false);
    if (text(data, "uid").empty() || text(data, "playKey").empty() ||
        text(data, "connectCode").empty()) return {};
    return {file, std::move(data)};
  } catch (const nlohmann::json::exception&) {
    return {};
  }
}

inline Profile search(const std::filesystem::path& root, int depth, size_t& remaining) {
  if (depth < 0 || remaining == 0) return {};
  --remaining;
  if (auto profile = read(root / "User" / "Slippi" / "user.json")) return profile;
  // On Linux and macOS the Slippi user folder is itself the data root.
  // Its account file has no additional User folder above it.
  if (auto profile = read(root / "Slippi" / "user.json")) return profile;
  std::error_code ec;
  std::vector<std::filesystem::path> directories;
  std::filesystem::directory_iterator it(root, std::filesystem::directory_options::skip_permission_denied, ec);
  for (std::filesystem::directory_iterator end; !ec && it != end; it.increment(ec)) {
    std::error_code kind;
    if (!it->is_symlink(kind) && !kind && it->is_directory(kind) && !kind)
      directories.push_back(it->path());
  }
  std::sort(directories.begin(), directories.end());
  for (const auto& directory : directories)
    if (auto profile = search(directory, depth - 1, remaining)) return profile;
  return {};
}

inline std::vector<std::filesystem::path> launcher_roots() {
  std::vector<std::filesystem::path> roots;
  if (host::test_env::agent_copy()) return roots;
  for (const char* name : {"APPDATA", "LOCALAPPDATA"}) {
#ifdef _WIN32
    char* value = nullptr;
    size_t length = 0;
    if (_dupenv_s(&value, &length, name) == 0 && value && *value)
      roots.emplace_back(std::filesystem::path(value) / "Slippi Launcher");
    free(value);
#else
    if (const char* value = std::getenv(name))
      if (*value) roots.emplace_back(std::filesystem::path(value) / "Slippi Launcher");
#endif
  }
#ifndef _WIN32
  // Linux: the Slippi Launcher (an Electron app) keeps its folder under the XDG config home, and
  // the Flatpak build inside its own sandbox folder.
  if (const char* config = std::getenv("XDG_CONFIG_HOME"); config && *config)
    roots.emplace_back(std::filesystem::path(config) / "Slippi Launcher");
  if (const char* home = std::getenv("HOME"); home && *home) {
    roots.emplace_back(std::filesystem::path(home) / ".config" / "Slippi Launcher");
    roots.emplace_back(std::filesystem::path(home) / ".var" / "app" / "com.project_slippi.Launcher" / "config" / "Slippi Launcher");
    // Slippi Dolphin on Linux keeps its user folder (Slippi/user.json) in its own XDG folders, not
    // under the launcher's: config and data homes, and the Flatpak's.
    roots.emplace_back(std::filesystem::path(home) / ".config" / "SlippiOnline");
    roots.emplace_back(std::filesystem::path(home) / ".local" / "share" / "SlippiOnline");
    roots.emplace_back(std::filesystem::path(home) / ".var" / "app" / "com.project_slippi.Launcher" / "data" / "SlippiOnline");
    // The newer Slippi Dolphin (the Launcher's current netplay build) names its folders SlippiDolphin.
    for (const char* kind : {".config", ".local/share"})
      roots.emplace_back(std::filesystem::path(home) / kind / "SlippiDolphin");
    roots.emplace_back(std::filesystem::path(home) / ".var" / "app" / "com.project_slippi.Launcher" / "config" / "SlippiDolphin");
    roots.emplace_back(std::filesystem::path(home) / ".var" / "app" / "com.project_slippi.Launcher" / "data" / "SlippiDolphin");
    // The Launcher's mainline netplay build on Linux: ~/.config/slippi-dolphin/netplay<beta>/Slippi/user.json
    // (slippi-launcher src/dolphin/install/mainline_installation.ts).
    roots.emplace_back(std::filesystem::path(home) / ".config" / "slippi-dolphin");
#ifdef __APPLE__
    // macOS: both builds keep the sign-in under ~/Library/Application Support/com.project-slippi.dolphin,
    // stable at Slippi/user.json, mainline at netplay<beta>/User/Slippi/user.json (slippi-launcher
    // ishiiruka_installation.ts and mainline_installation.ts; Mac has its own branch, not netplay/User).
    roots.emplace_back(std::filesystem::path(home) / "Library" / "Application Support" / "com.project-slippi.dolphin");
#endif
  }
  for (const char* name : {"XDG_DATA_HOME", "XDG_CONFIG_HOME"})
    if (const char* base = std::getenv(name); base && *base)
      for (const char* dolphin : {"SlippiOnline", "SlippiDolphin"}) roots.emplace_back(std::filesystem::path(base) / dolphin);
#endif
  return roots;
}

// The folders the Slippi Launcher's own settings file names for its Dolphin builds. They are the
// default netplay and playback folders unless the player moved them, and a moved one can be on
// another drive, outside anything searched from the launcher's folder.
inline std::vector<std::filesystem::path> settings_builds(const std::filesystem::path& root) {
  std::vector<std::filesystem::path> builds;
  std::ifstream input(root / "Settings", std::ios::binary);
  if (!input) return builds;
  const auto data = nlohmann::json::parse(input, nullptr, false);
  if (!data.is_object()) return builds;
  const auto inner = data.find("settings");
  const nlohmann::json& settings = inner != data.end() && inner->is_object() ? *inner : data;
  for (const char* key : {"netplayDolphinPath", "playbackDolphinPath"})
    if (const auto value = text(settings, key); !value.empty()) builds.push_back(std::filesystem::u8path(value));
  return builds;
}

// The account the Slippi Launcher's own files name, whatever the local folder holds.
inline Profile followed(const std::vector<std::filesystem::path>& roots = launcher_roots()) {
  if (host::test_env::agent_copy()) return {};
  for (const auto& root : roots) {
    for (const char* build : {"netplay", "playback"})
      if (auto profile = read(root / build / "User" / "Slippi" / "user.json")) return profile;
    for (const auto& build : settings_builds(root))
      if (auto profile = read(build / "User" / "Slippi" / "user.json")) return profile;
    size_t remaining = 1024;
    if (auto profile = search(root, 4, remaining)) return profile;
  }
  return {};
}
inline Profile resolve(const std::filesystem::path& local_user_dir,
                       const std::vector<std::filesystem::path>& roots = launcher_roots()) {
  if (host::test_env::agent_copy()) return {};
  if (auto profile = read(local_user_dir / "user.json")) return profile;
  return followed(roots);
}

// Why resolve() found nothing, so the launcher can say what to do instead of "log in" to a player
// who has: no Slippi Launcher folder at all, a launcher with no sign-in file, or a sign-in file
// without a connect code (an account that was created but never finished).
enum class Missing { Launcher, SignIn, ConnectCode };
// Where a sign-in file can be: the local folder, then each launcher folder that exists (`launcher`
// says whether one did).
inline std::vector<std::filesystem::path> sign_in_files(const std::filesystem::path& local_user_dir,
                                                        const std::vector<std::filesystem::path>& roots,
                                                        bool* launcher = nullptr) {
  std::error_code ec;
  std::vector<std::filesystem::path> files{local_user_dir / "user.json"};
  for (const auto& root : roots) {
    if (!std::filesystem::is_directory(root, ec)) continue;
    if (launcher) *launcher = true;
    for (const char* build : {"netplay", "netplay-beta", "playback"}) files.push_back(root / build / "User" / "Slippi" / "user.json");
    for (const auto& build : settings_builds(root)) files.push_back(build / "User" / "Slippi" / "user.json");
    files.push_back(root / "Slippi" / "user.json");
  }
  return files;
}
inline Missing why_missing(const std::filesystem::path& local_user_dir,
                           const std::vector<std::filesystem::path>& roots = launcher_roots()) {
  std::error_code ec;
  bool launcher = false;
  for (const auto& file : sign_in_files(local_user_dir, roots, &launcher))
    if (std::filesystem::is_regular_file(file, ec)) return Missing::ConnectCode;
  return launcher ? Missing::SignIn : Missing::Launcher;
}

// ---- Saved accounts: the launcher's account picker ----
// The Slippi Launcher can hold several signed-in accounts, but it writes a sign-in file only when it
// starts Slippi Dolphin, one file per Dolphin build. Signing in to a second account there, or
// switching between them, leaves that file on the earlier account, and the game kept playing on it.
// So the launcher keeps a copy of every sign-in it has seen, one folder per account under
// <local user folder>/Accounts/<uid>/user.json, and plays on the chosen one by writing it as
// <local user folder>/user.json: the file resolve() reads first, in the launcher and in both
// engines. With no such file the account is whichever one the Slippi Launcher's file names, as before.
inline std::filesystem::path accounts_dir(const std::filesystem::path& local_user_dir) {
  return local_user_dir / "Accounts";
}
// An account id is used as a folder name, so anything that is not a plain token is refused.
inline bool uid_is_safe(const std::string& uid) {
  if (uid.empty() || uid.size() > 128) return false;
  return std::all_of(uid.begin(), uid.end(), [](unsigned char c) {
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || c == '-';
  });
}
inline std::string uid_of(const Profile& profile) { return profile ? text(profile.data, "uid") : std::string(); }
// A saved account's folder name as its id, or "" for any other folder.
inline std::string folder_uid(const std::filesystem::path& folder) {
  const std::filesystem::path name = folder.filename();   // kept: native() refers into it
  std::string uid;
  for (const auto c : name.native()) {
    if (c < 0 || c > 127) return {};
    uid.push_back((char)c);
  }
  return uid_is_safe(uid) ? uid : std::string();
}
namespace detail {
inline bool read_bytes(const std::filesystem::path& file, std::string& bytes) {
  std::ifstream input(file, std::ios::binary);
  if (!input) return false;
  bytes.assign(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
  return !input.bad();
}
// Written beside the target and renamed over it, so a reader never sees half a sign-in file.
inline bool write_bytes(const std::filesystem::path& file, const std::string& bytes) {
  std::error_code ec;
  std::filesystem::create_directories(file.parent_path(), ec);
  std::filesystem::path partial = file;
  partial += ".new";
  {
    std::ofstream output(partial, std::ios::binary | std::ios::trunc);
    output.write(bytes.data(), (std::streamsize)bytes.size());
    output.flush();
    if (!output) { output.close(); std::filesystem::remove(partial, ec); return false; }
  }
  std::filesystem::rename(partial, file, ec);
  if (ec) { std::filesystem::remove(partial, ec); return false; }
  return true;
}
}  // namespace detail

// Keeps a copy of this sign-in. True when the saved copy was added or changed (a new play key or name).
inline bool remember(const std::filesystem::path& local_user_dir, const Profile& profile) {
  const std::string uid = uid_of(profile);
  if (!uid_is_safe(uid)) return false;
  const auto saved_file = accounts_dir(local_user_dir) / uid / "user.json";
  std::error_code ec;
  if (std::filesystem::equivalent(profile.file, saved_file, ec)) return false;
  std::string fresh, current;
  if (!detail::read_bytes(profile.file, fresh)) return false;
  if (detail::read_bytes(saved_file, current) && current == fresh) return false;
  return detail::write_bytes(saved_file, fresh);
}
// Saves every sign-in that can be seen now: the local file and the Slippi Launcher's builds.
// Returns how many saved copies changed.
inline int capture(const std::filesystem::path& local_user_dir,
                   const std::vector<std::filesystem::path>& roots = launcher_roots()) {
  if (host::test_env::agent_copy()) return 0;
  int changed = 0;
  for (const auto& file : sign_in_files(local_user_dir, roots))
    if (auto profile = read(file)) changed += remember(local_user_dir, profile) ? 1 : 0;
  return changed;
}
// The saved accounts, by name then connect code. A folder whose file is not that account's is skipped.
inline std::vector<Profile> saved(const std::filesystem::path& local_user_dir) {
  std::vector<Profile> accounts;
  std::error_code ec;
  std::filesystem::directory_iterator it(accounts_dir(local_user_dir), std::filesystem::directory_options::skip_permission_denied, ec);
  for (std::filesystem::directory_iterator end; !ec && it != end; it.increment(ec)) {
    const std::string folder = folder_uid(it->path());
    if (folder.empty()) continue;
    if (auto profile = read(it->path() / "user.json"); profile && uid_of(profile) == folder)
      accounts.push_back(std::move(profile));
  }
  auto key = [](const Profile& p) {
    std::string name = text(p.data, "displayName");
    std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return (char)(c >= 'A' && c <= 'Z' ? c + 32 : c); });
    return std::make_pair(name, text(p.data, "connectCode"));
  };
  std::sort(accounts.begin(), accounts.end(), [&](const Profile& a, const Profile& b) { return key(a) < key(b); });
  return accounts;
}
// The account chosen in the picker: the local sign-in file, or nothing when the Slippi Launcher's is followed.
inline Profile pinned(const std::filesystem::path& local_user_dir) { return read(local_user_dir / "user.json"); }
// Plays on a saved account from the next Log In or game start.
inline bool pin(const std::filesystem::path& local_user_dir, const std::string& uid) {
  if (!uid_is_safe(uid)) return false;
  const auto saved_file = accounts_dir(local_user_dir) / uid / "user.json";
  const auto profile = read(saved_file);
  std::string bytes;
  if (!profile || uid_of(profile) != uid || !detail::read_bytes(saved_file, bytes)) return false;
  return detail::write_bytes(local_user_dir / "user.json", bytes);
}
// Back to the Slippi Launcher's account. The local file is saved first, so it is never the only copy
// of a sign-in; a local file that is not a usable sign-in is left alone.
inline bool unpin(const std::filesystem::path& local_user_dir) {
  const auto file = local_user_dir / "user.json";
  std::error_code ec;
  if (!std::filesystem::exists(file, ec)) return true;
  const auto profile = read(file);
  if (!profile || !uid_is_safe(uid_of(profile))) return false;
  remember(local_user_dir, profile);
  if (!read(accounts_dir(local_user_dir) / uid_of(profile) / "user.json")) return false;
  return std::filesystem::remove(file, ec) && !ec;
}
// Drops a saved account. The chosen one cannot be dropped; one the Slippi Launcher still names comes
// back at the next capture().
inline bool forget(const std::filesystem::path& local_user_dir, const std::string& uid) {
  if (!uid_is_safe(uid) || uid_of(pinned(local_user_dir)) == uid) return false;
  const auto folder = accounts_dir(local_user_dir) / uid;
  std::error_code ec;
  std::filesystem::remove(folder / "user.json", ec);
  std::filesystem::remove(folder / "user.json.new", ec);
  std::filesystem::remove(folder, ec);   // only when nothing else is in it
  return !std::filesystem::exists(folder / "user.json", ec);
}

}  // namespace slippi::account
