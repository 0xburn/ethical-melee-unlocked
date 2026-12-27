// The launcher's saved Slippi accounts: a copy of every sign-in it has seen, and the chosen one.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "slippi_account.h"
#include <iterator>
#include <utility>

namespace slippi::account {
// Saved sign-ins are <local user folder>/Accounts/<uid>/user.json; the chosen one is copied to
// <local user folder>/user.json, which resolve() reads first.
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
  partial += ".tmp";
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
// Copies file to target unless the bytes already match. True when target changed.
inline bool copy_if_different(const std::filesystem::path& file, const std::filesystem::path& target) {
  std::string fresh, current;
  if (!detail::read_bytes(file, fresh)) return false;
  if (detail::read_bytes(target, current) && current == fresh) return false;
  return detail::write_bytes(target, fresh);
}
}  // namespace detail

inline std::filesystem::path saved_file(const std::filesystem::path& local_user_dir, const std::string& uid) {
  return accounts_dir(local_user_dir) / uid / "user.json";
}
// Keeps a copy of this sign-in. True when the saved copy was added or changed (a new play key or name).
inline bool remember(const std::filesystem::path& local_user_dir, const Profile& profile) {
  const std::string uid = uid_of(profile);
  return uid_is_safe(uid) && detail::copy_if_different(profile.file, saved_file(local_user_dir, uid));
}
// The account chosen in the picker: the local sign-in file, or nothing when none was chosen.
inline Profile pinned(const std::filesystem::path& local_user_dir) { return read(local_user_dir / "user.json"); }

// Saves the sign-ins at the Slippi Launcher's known places (no folder search), and a chosen file put
// there by hand. The chosen file itself is written only by pin(). Returns how many saved copies changed.
inline int capture(const std::filesystem::path& local_user_dir,
                   const std::vector<std::filesystem::path>& roots = launcher_roots()) {
  if (host::test_env::agent_copy()) return 0;
  const auto local = local_user_dir / "user.json";
  int changed = 0;
  for (const auto& file : sign_in_files(local_user_dir, roots))
    if (file != local)
      if (auto profile = read(file)) changed += remember(local_user_dir, profile) ? 1 : 0;
  if (const auto chosen = pinned(local_user_dir); chosen && uid_is_safe(uid_of(chosen)))
    if (!read(saved_file(local_user_dir, uid_of(chosen)))) changed += remember(local_user_dir, chosen) ? 1 : 0;
  return changed;
}
// The saved accounts, by connect code. A folder whose file is not that account's is skipped.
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
  std::sort(accounts.begin(), accounts.end(), [](const Profile& a, const Profile& b) {
    return text(a.data, "connectCode") < text(b.data, "connectCode");
  });
  return accounts;
}
// Plays on a saved account from the next Log In or game start.
inline bool pin(const std::filesystem::path& local_user_dir, const std::string& uid) {
  if (!uid_is_safe(uid)) return false;
  const auto copy = saved_file(local_user_dir, uid);
  const auto profile = read(copy);
  std::string bytes;
  if (!profile || uid_of(profile) != uid || !detail::read_bytes(copy, bytes)) return false;
  return detail::write_bytes(local_user_dir / "user.json", bytes);
}
}  // namespace slippi::account
