// Public, short-lived room references shared by the launcher.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <nlohmann/json.hpp>
#include "../runtime/hle/lobby_code.h"
#include "../runtime/hle/room_attributes.h"
#include "../runtime/hle/yougame_friends_room_contract.h"
#include <cstdint>
#include <set>
#include <string>
#include <utility>

namespace launcher::room_sharing {
using json = nlohmann::json;

struct Room {
  std::string code, mode;
  int size = 0, attributes = -1;
  int64_t updated = 0;
};

inline bool valid_code(const std::string& code) {
  return ::yougame::friends_room_contract::valid_code(code);
}

inline bool directory_confirms_public(const std::string& code, const std::set<std::string>& public_codes,
                                      bool fresh) {
  if (!fresh || !valid_code(code)) return false;
  const std::string key = lobby_code::fold(code);
  for (const std::string& listed : public_codes)
    if (lobby_code::fold(listed) == key) return true;
  return false;
}

// Player worlds are readable by every client. Publish a room reference there only
// when its host explicitly made it public. Empty arrays clear this player's old entry.
inline json make_entry(bool active, bool public_room, const std::string& code,
                      int64_t updated, int size, const std::string& mode, int attributes = -1) {
  if (!active || !public_room || !valid_code(code) || !::yougame::friends_room_contract::valid_seats(size) ||
      !::yougame::friends_room_contract::declared_mode(mode))
    return json::array();
  json entry = json::array({code, updated, size, mode, true});
  if (room_attributes::known(attributes)) entry.push_back(attributes);
  return entry;
}

// Legacy entries did not identify visibility and may contain invite-only codes.
// Treat those as private. Public references expire after three minutes.
inline bool parse_entry(const json& value, int64_t now, Room* out) {
  if (!out || !value.is_array() || value.size() < 5 || !value[0].is_string() ||
      !value[1].is_number_integer() || !value[2].is_number_integer() ||
      !value[3].is_string() || !value[4].is_boolean() || !value[4].get<bool>()) return false;
  Room room;
  room.code = value[0].get<std::string>();
  if (value[1].is_number_unsigned()) {
    const uint64_t at = value[1].get<uint64_t>();
    if (at > static_cast<uint64_t>(INT64_MAX)) return false;
    room.updated = static_cast<int64_t>(at);
  } else room.updated = value[1].get<int64_t>();
  if (value[2].is_number_unsigned()) {
    const uint64_t size = value[2].get<uint64_t>();
    if (size != 2 && size != 4 && size != 6) return false;
    room.size = static_cast<int>(size);
  } else {
    const int64_t size = value[2].get<int64_t>();
    if (size != 2 && size != 4 && size != 6) return false;
    room.size = static_cast<int>(size);
  }
  room.mode = value[3].get<std::string>();
  if (!valid_code(room.code) || !::yougame::friends_room_contract::valid_seats(room.size) ||
      !::yougame::friends_room_contract::declared_mode(room.mode) || room.updated < 0 ||
      (room.updated <= now ? now - room.updated >= 180 : room.updated - now >= 60)) return false;
  if (value.size() >= 6 && value[5].is_number_integer()) {
    const auto& raw = value[5];
    if (raw.is_number_unsigned()) {
      const auto bits = raw.get<uint64_t>();
      if (bits <= MU_ROOM_RULE_FLAGS && room_attributes::known((int)bits)) room.attributes = (int)bits;
    } else {
      const auto bits = raw.get<int64_t>();
      if (bits >= 0 && bits <= MU_ROOM_RULE_FLAGS && room_attributes::known((int)bits)) room.attributes = (int)bits;
    }
  }
  *out = std::move(room);
  return true;
}

// Whether YouGame really lists a public room this PC hosts. The launcher used to say "listed" the moment it asked, and no
// log said otherwise, so three player reports could not be told apart. A fresh list decides; one read too early does not.
struct ListingWatch {
  static constexpr uint64_t kPatienceMs = 75000;   // the list is read every 30 s and YouGame takes a moment
  std::string code;
  uint64_t since = 0;
  bool listed = false, told = false;
  struct Event { std::string log; bool missing = false; };
  // room: the hosted public room, "" none (or full, in a match, or behind a password: YouGame lists none of those).
  // list_at: when the last good list was read, 0 never.
  Event step(const std::string& room, uint64_t now, uint64_t list_at, bool on_list, size_t list_size) {
    if (room != code) { *this = {}; code = room; since = now; }
    if (code.empty() || list_at <= since) return {};
    const std::string after = " after " + std::to_string((list_at - since) / 1000) + " s";
    if (on_list) {
      const bool first = !listed;
      listed = true;
      if (first) return {"public room " + code + " is on YouGame's list" + after, false};
      return {};
    }
    if (listed) { listed = false; told = true; return {"public room " + code + " left YouGame's list" + after, false}; }
    if (told || list_at - since < kPatienceMs) return {};
    told = true;
    return {"public room " + code + " is NOT on YouGame's list" + after + " (the list has " + std::to_string(list_size) + " rooms)", true};
  }
};
}  // namespace launcher::room_sharing
