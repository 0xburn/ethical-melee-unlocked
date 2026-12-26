// Early inputs: the rules shared by every transport. Which controller changes are worth telling the
// other player about before the next frame, the pad form they travel in, and the small buffer the
// receiving side predicts from. Header only, no host services: the unit test includes it alone.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace host::early_input {

// The pad as it travels: Slippi's eight data bytes (buttons big-endian, main stick, C-stick, the
// two analog triggers). The four bytes the game adds (analog A/B, error, padding) are zero online.
constexpr int kPadBytes = 8;
// Entries kept per remote player. A rollback window is seven frames; more early pads than that for
// frames still to confirm would mean the confirmed pads have stopped arriving.
constexpr int kMaxEntries = 8;
// What travels, whichever network carries it: the pad frame the change will first appear in (big
// endian), the sender's in-game port, the pad.
constexpr int kMessageBytes = 4 + 1 + kPadBytes;

// Sticks cleaned as the online pad code cleans them before a pad is used and sent (mu_online.c
// clean_stick, the same float steps): the game's clamp to the radius-80 circle, then each axis inside
// Melee's deadzone (22 or less) reads as zero, so a change the game ignores never counts as one.
inline void clean_stick(uint8_t* px, uint8_t* py) {
  int8_t x = (int8_t)*px, y = (int8_t)*py;
  const float r = std::sqrt(((float)x * (float)x) + ((float)y * (float)y));
  if (r > 80.0f) {
    const float nx = ((float)x * 80.0f) / r, ny = ((float)y * 80.0f) / r;
    x = (int8_t)nx;
    y = (int8_t)ny;
  }
  if (x >= -22 && x <= 22) x = 0;
  if (y >= -22 && y <= 22) y = 0;
  *px = (uint8_t)x; *py = (uint8_t)y;
}
inline void clamp_rest(uint8_t pad[kPadBytes]) {
  clean_stick(&pad[2], &pad[3]);
  clean_stick(&pad[4], &pad[5]);
}

// The lines a stick axis crosses that the game acts on, in the controller's own units (the game
// divides by 80): walk and tilt at 0.2875 (23), dash and smash at 0.8 (64), tap jump at 0.6625
// (53), crouch at 0.7 (56). A change inside one zone is noise or a slow drift the next frame's pad
// carries anyway; a change across a line is a press the other side will mispredict without.
// Lines are sorted; a negative line is crossed at or below it, a positive one at or above it.
struct AxisLines { int8_t v[6]; int n; };
constexpr AxisLines kMainX{{-64, -23, 23, 64}, 4};
constexpr AxisLines kMainY{{-56, -23, 23, 53}, 4};
constexpr AxisLines kCStickX{{-64, -23, 23, 64}, 4};
constexpr AxisLines kCStickY{{-53, -23, 23, 53}, 4};
// Shield drop: main stick Y at -0.6625 (-53) counts while a shield input is held.
constexpr int8_t kShieldDropLine = -53;
// The analog trigger value the game reads as a light shield (the online code treats everything at
// or below 42 as released).
constexpr uint8_t kTriggerLine = 43;

// Buttons the game acts on when pressed (A B Start) and buttons held for a state (X Y, Z R L).
// The D-pad is left out.
constexpr uint16_t kPressButtons = 0x1300;
constexpr uint16_t kHeldButtons = 0x0C70;

// Two rule sets, chosen per sampler for measurement:
//   kAllEdges   every line both ways, every button both ways (the confirmed pad differs either way).
//   kPresses    only moves outward across a line and button presses (plus X Y Z R L releases);
//               fewer sends, each one the start of an action.
enum class Rules : uint8_t { kAllEdges = 0, kPresses = 1 };

inline bool crossed(int8_t now, int8_t before, int8_t line, bool outward_only) {
  const bool in_now = line < 0 ? now <= line : now >= line;
  const bool in_before = line < 0 ? before <= line : before >= line;
  return outward_only ? (in_now && !in_before) : (in_now != in_before);
}
inline bool axis_changed(int8_t now, int8_t before, const AxisLines& z, bool outward_only) {
  for (int i = 0; i < z.n; ++i)
    if (crossed(now, before, z.v[i], outward_only)) return true;
  return false;
}

// True when `now` differs from `before` in a way that changes what the game does this frame. Both
// pads must already be rest-clamped.
inline bool matters(const uint8_t now[kPadBytes], const uint8_t before[kPadBytes], Rules rules = Rules::kAllEdges) {
  const bool out = rules == Rules::kPresses;
  const uint16_t bn = (uint16_t)((now[0] << 8) | now[1]), bb = (uint16_t)((before[0] << 8) | before[1]);
  if ((bn ^ bb) & kHeldButtons) return true;
  if (out ? (bn & ~bb & kPressButtons) : ((bn ^ bb) & kPressButtons)) return true;
  if (axis_changed((int8_t)now[2], (int8_t)before[2], kMainX, out)) return true;
  if (axis_changed((int8_t)now[3], (int8_t)before[3], kMainY, out)) return true;
  if (axis_changed((int8_t)now[4], (int8_t)before[4], kCStickX, out)) return true;
  if (axis_changed((int8_t)now[5], (int8_t)before[5], kCStickY, out)) return true;
  const bool shielding = (bn & 0x0070) || now[6] >= kTriggerLine || now[7] >= kTriggerLine;
  if (shielding && crossed((int8_t)now[3], (int8_t)before[3], kShieldDropLine, out)) return true;
  if ((now[6] >= kTriggerLine) != (before[6] >= kTriggerLine)) return true;
  if ((now[7] >= kTriggerLine) != (before[7] >= kTriggerLine)) return true;
  return false;
}

// A pad that would match every idle controller: no button, sticks at rest, triggers released.
inline bool neutral(const uint8_t pad[kPadBytes]) {
  return (pad[0] & 0x1F) == 0 && (pad[1] & 0x7F) == 0 && pad[2] == 0 && pad[3] == 0 && pad[4] == 0 && pad[5] == 0 &&
         pad[6] < kTriggerLine && pad[7] < kTriggerLine;
}

inline void encode(int32_t target, uint8_t port, const uint8_t pad[kPadBytes], uint8_t out[kMessageBytes]) {
  const uint32_t t = (uint32_t)target;
  out[0] = (uint8_t)(t >> 24); out[1] = (uint8_t)(t >> 16); out[2] = (uint8_t)(t >> 8); out[3] = (uint8_t)t;
  out[4] = port;
  std::memcpy(out + 5, pad, kPadBytes);
}
inline void decode(const uint8_t in[kMessageBytes], int32_t& target, uint8_t& port, uint8_t pad[kPadBytes]) {
  target = (int32_t)(((uint32_t)in[0] << 24) | ((uint32_t)in[1] << 16) | ((uint32_t)in[2] << 8) | in[3]);
  port = in[4];
  std::memcpy(pad, in + 5, kPadBytes);
}

struct Entry {
  int32_t target = 0;          // the pad frame this change first appears in
  uint8_t pad[kPadBytes] = {};
  uint32_t revision = 0;       // the sender's count of its early pads, 0 from a build that does not say
};

// Whether a player's early pads help (Slippi 4.0's rule, slippi_input_suggestions.h, 12-23). When the confirmed pad for a
// frame arrives, the early pad that stood for that frame is compared with what repeating the pad before it would have
// been: only a mistake the repeat would not have made costs, 3 points for a button, 1 for a stick or trigger further off,
// and a point drains every 200 frames. Past 15 points the player's early pads are left alone for the rest of the game.
// The rule before asked for exact sticks and stopped after 24 guesses with over half off by anything: 70 of 123 real
// matches in players' logs lost early inputs to it, nearly all to stick steps that were closer than the repeat.
constexpr uint32_t kTrustPoints = 15, kTrustDrainFrames = 200, kTrustButtonCost = 3, kTrustAnalogCost = 1;
inline uint32_t early_cost(const uint8_t before[kPadBytes], const uint8_t early[kPadBytes], const uint8_t real[kPadBytes]) {
  auto buttons = [&](const uint8_t p[kPadBytes]) { return (((p[0] ^ real[0]) & 0x1F) << 8) | ((p[1] ^ real[1]) & 0x7F); };
  auto off = [&](const uint8_t p[kPadBytes]) {
    auto axis = [&](int i) { return std::abs((int)(int8_t)p[i] - (int)(int8_t)real[i]); };
    auto trigger = [&](int i) { return p[i] < kTriggerLine && real[i] < kTriggerLine ? 0 : std::abs((int)p[i] - (int)real[i]); };
    return std::max(axis(2), axis(3)) + std::max(axis(4), axis(5)) + std::max(trigger(6), trigger(7));
  };
  const int wrong = buttons(early), was = buttons(before);
  if (wrong & ~was) return kTrustButtonCost;
  return wrong == was && off(early) > off(before) ? kTrustAnalogCost : 0;
}

// The early pads held for one remote player, oldest target first, at most kMaxEntries. Only
// prediction reads it: a confirmed pad for a frame always replaces whatever was guessed for it.
class Buffer {
 public:
  // Adds or replaces (the newest word about one target frame stands). A full buffer drops its
  // oldest entry for a newer target and ignores a target older than everything it holds.
  // These travel unordered. With a revision (the sender's own count, from 1), what the sender said last
  // stands, whatever arrived last: a press and its release for one frame that change places on the way
  // no longer predict the button held. What it said later about an earlier frame also replaces what it
  // had said before about frames after it (a skipped frame moves the target back). Returns false when
  // the pad was already out of date.
  bool add(int32_t target, const uint8_t pad[kPadBytes], uint32_t revision = 0) {
    if (ignored_) return true;
    if (revision) {
      if (spent_ && !newer(revision, spent_)) return false;   // older than a pad for a frame already confirmed
      for (const Entry& e : entries_)
        if (e.revision && e.target <= target && !newer(revision, e.revision)) return false;
      entries_.erase(std::remove_if(entries_.begin(), entries_.end(), [&](const Entry& e) {
        return e.revision && e.target > target && newer(revision, e.revision); }), entries_.end());
    }
    for (Entry& e : entries_) {
      if (e.target == target) { std::memcpy(e.pad, pad, kPadBytes); e.revision = revision; return true; }
    }
    if ((int)entries_.size() >= kMaxEntries) {
      if (target < entries_.front().target) return false;
      entries_.erase(entries_.begin());
    }
    size_t at = entries_.size();
    while (at > 0 && entries_[at - 1].target > target) --at;
    Entry e;
    e.target = target;
    e.revision = revision;
    std::memcpy(e.pad, pad, kPadBytes);
    entries_.insert(entries_.begin() + (std::ptrdiff_t)at, e);
    return true;
  }
  // The confirmed pad for `frame` arrived (each frame once, in order): the early pad for it is judged. Returns true when
  // this one got the player's early pads ignored for the rest of the game.
  bool confirm(int32_t frame, const uint8_t pad[kPadBytes]) {
    uint8_t real[kPadBytes];
    std::memcpy(real, pad, kPadBytes);
    clamp_rest(real);
    if (bucket_) --bucket_;
    if (real_frame_ == frame - 1 && !ignored_)
      for (const Entry& e : entries_)
        if (e.target == frame) {
          ++judged_;
          const uint32_t cost = early_cost(real_pad_, e.pad, real);
          if (cost) { ++worse_; bucket_ += cost * kTrustDrainFrames; }
          if (std::memcmp(e.pad, real, kPadBytes) == 0) ++exact_;
        }
    real_frame_ = frame;
    std::memcpy(real_pad_, real, kPadBytes);
    if (ignored_ || bucket_ <= kTrustPoints * kTrustDrainFrames) return false;
    ignored_ = true;
    entries_.clear();
    return true;
  }
  bool ignored() const { return ignored_; }
  // Early pads judged so far, how many were the pad that came, and how many were worse than repeating the one before.
  uint32_t judged() const { return judged_; }
  uint32_t exact() const { return exact_; }
  uint32_t worse() const { return worse_; }
  // The confirmed pads now reach `latest`: every early pad for a frame at or before it is spent.
  void drop_through(int32_t latest) {
    size_t n = 0;
    for (; n < entries_.size() && entries_[n].target <= latest; ++n)
      if (const uint32_t r = entries_[n].revision; r && (!spent_ || newer(r, spent_))) spent_ = r;
    if (n) entries_.erase(entries_.begin(), entries_.begin() + (std::ptrdiff_t)n);
  }
  // The pad to predict `frame` with when the confirmed pads only reach `latest` (latest < frame):
  // the newest early pad for a frame after `latest` and not after `frame`, or none.
  const Entry* best(int32_t frame, int32_t latest) const {
    const Entry* found = nullptr;
    for (const Entry& e : entries_) {
      if (e.target > latest && e.target <= frame) found = &e;
      if (e.target > frame) break;
    }
    return found;
  }
  const std::vector<Entry>& entries() const { return entries_; }
  void clear() { *this = Buffer(); }   // a new game: judged anew

 private:
  static bool newer(uint32_t a, uint32_t b) { return (int32_t)(a - b) > 0; }
  std::vector<Entry> entries_;
  uint32_t spent_ = 0;   // the newest revision dropped as confirmed
  int32_t real_frame_ = -1;
  uint8_t real_pad_[kPadBytes] = {};
  uint32_t bucket_ = 0;   // in frames' worth of draining
  uint32_t judged_ = 0, exact_ = 0, worse_ = 0;
  bool ignored_ = false;
};

}  // namespace host::early_input
