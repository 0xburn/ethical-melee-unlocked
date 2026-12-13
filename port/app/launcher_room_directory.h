// Public YouGame room summaries used by the launcher.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <nlohmann/json.hpp>
#include "../runtime/hle/yougame_friends_room_contract.h"
#include "../runtime/hle/lobby_code.h"
#include <cctype>
#include <string>
#include <vector>

namespace launcher::room_directory {
using json = nlohmann::json;

enum class Kind { Singles, Teams, FreeForAll, Other };

struct Listing {
  std::string code, mode, name, host, rules;
  int players = 0, size = 0;
  Kind kind = Kind::Other;
  bool supported = false;
  bool joinable() const { return supported && players < size; }
};

inline bool valid_code(const std::string& code) {
  return ::yougame::friends_room_contract::valid_code(code);
}

// Resolve input without fetching a URL. The Friends service always receives only a room code.
enum class JoinError { None, Invalid, OwnCode, Ambiguous, Full, Unsupported };
struct JoinTarget {
  std::string code;
  int seats = 0;
  JoinError error = JoinError::Invalid;
};

inline std::string room_fold(std::string key) {
  for (char& c : key) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
  return key;
}

inline JoinTarget select_join(const std::string& input, const std::vector<Listing>& rooms,
                              const std::string& own_code, int fallback_seats) {
  const std::string typed = lobby_code::typed_text(input);
  if (typed.empty()) return {};
  const std::string folded = room_fold(typed);
  std::string code = folded;
  int seats = fallback_seats;
  const bool link = folded.compare(0, 8, "https://") == 0 || folded.compare(0, 7, "http://") == 0;
  if (link) {
    const size_t host = folded.find("://") + 3;
    const size_t path = folded.find('/', host);
    const size_t suffix = folded.find_first_of("?#");
    if (path == std::string::npos || path == host || (suffix != std::string::npos && path >= suffix)) return {};
    std::string url_path = folded.substr(path, suffix == std::string::npos ? suffix : suffix - path);
    while (!url_path.empty() && url_path.back() == '/') url_path.pop_back();
    if (url_path.empty() || url_path == "/invite" || url_path == "/join" ||
        url_path == "/rooms" || url_path == "/lobbies") return {};
    code = url_path.substr(url_path.find_last_of('/') + 1);
  } else if (lobby_code::is_connect_code(typed)) {
    if (folded == room_fold(lobby_code::typed_text(own_code))) return {{}, 0, JoinError::OwnCode};
    code = ::yougame::friends_room_contract::home_room(typed);
    seats = 6;
  }
  const Listing* found = nullptr;
  for (const Listing& room : rooms) {
    if (room_fold(room.code) == code) { found = &room; break; }
  }
  if (!found && !link && !lobby_code::is_connect_code(typed)) {
    for (const Listing& room : rooms) {
      if (room.name.empty() || room_fold(lobby_code::typed_text(room.name)) != folded) continue;
      if (found && found->code != room.code) return {{}, 0, JoinError::Ambiguous};
      found = &room;
    }
  }
  if (found) {
    if (!found->supported) return {{}, 0, JoinError::Unsupported};
    if (!found->joinable()) return {{}, 0, JoinError::Full};
    code = room_fold(found->code);
    seats = ::yougame::friends_room_contract::launcher_join_seats(found->mode, found->size);
  }
  return ::yougame::friends_room_contract::valid_join(code, seats) ?
      JoinTarget{std::move(code), seats, JoinError::None} : JoinTarget{};
}

inline std::string field(const json& value, const char* key, size_t limit) {
  if (!value.is_object()) return {};
  const auto it = value.find(key);
  if (it == value.end() || !it->is_string()) return {};
  const auto& s = it->get_ref<const std::string&>();
  if (s.size() > limit) return {};
  for (unsigned char c : s) if (c < 0x20 || c == 0x7f) return {};
  return s;
}

inline Kind kind_of(const std::string& mode) {
  if (mode == "singles" || mode == "single") return Kind::Singles;
  if (mode == "squad" || mode == "teams" || mode.find("team") != std::string::npos) return Kind::Teams;
  if (mode == "ffa" || mode == "free-for-all") return Kind::FreeForAll;
  return Kind::Other;
}

inline std::vector<Listing> parse(const json& rooms) {
  std::vector<Listing> out;
  if (!rooms.is_array()) return out;
  out.reserve(rooms.size() < 50 ? rooms.size() : 50);
  for (const auto& value : rooms) {
    if (!value.is_object()) continue;
    Listing room;
    room.code = field(value, "code", 12);
    room.mode = field(value, "mode", 32);
    if (!valid_code(room.code) || room.mode.empty()) continue;
    // A launcher-held room (owner 12-13: Create room holds the room in the launcher, no game open): listed and joined in
    // the launcher; its Start opens everyone's game into one Friends room.
    const bool launcher_room = room.mode == "mu-launcher";
    bool valid_mode = true;
    for (unsigned char c : room.mode)
      if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_')) valid_mode = false;
    if (!valid_mode || !value.count("players") || !value["players"].is_number_integer() ||
        !value.count("size") || !value["size"].is_number_integer()) continue;
    room.players = value["players"].get<int>();
    room.size = value["size"].get<int>();
    if (room.size < 2 || room.size > 10 || room.players < 0 || room.players > room.size) continue;
    room.name = field(value, "name", 32);
    room.host = field(value, "host", 80);  // null on the public, signed-out response
    room.rules = field(value, "rules", 32);
    room.kind = kind_of(room.mode);
    // Friends v2 declares "ffa" as its first mode and uses it for the admission ticket. Keep
    // accepting legacy "singles" listings during rollout, but don't classify the current native
    // room mode as unsupported just because its ticket no longer says "singles".
    room.supported = launcher_room || ((room.mode == "singles" || room.mode == "ffa" || room.mode == "squad") &&
                     ::yougame::friends_room_contract::valid_seats(room.size));
    if (launcher_room) room.kind = Kind::FreeForAll;
    out.push_back(std::move(room));
    if (out.size() == 50) break;
  }
  return out;
}
}  // namespace launcher::room_directory
