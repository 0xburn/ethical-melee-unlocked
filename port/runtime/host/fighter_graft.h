// A fighter data file from a look pack (PlFx.dat and the rest) served online: the original file, with only the
// pack's article models laid in (Fox's blaster, Peach's turnips: ftData +0x48, each Article's +0x10 model).
// Every other byte of gameplay (attributes, move scripts, hurtboxes, the parts table, any article whose data
// changed beyond its model) stays the original's, so the match plays exactly as on the standard disc.
// Animelee (Seimy 12-04, report 1500): its fighter files are repacked, so a byte-for-byte texture check refused
// them and online showed the standard projectiles.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "stage_dat_safety.h"
#include <algorithm>
#include <cstring>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace host::cosmetics::fighter_graft {
using stage_safety::word;

// Any archive (not only a stage's): header, relocations, roots, external symbols and where each object starts.
struct Archive {
  const std::vector<uint8_t>& bytes;
  uint32_t size = 0;
  std::set<uint32_t> pointers, starts;
  std::map<std::string, uint32_t> roots;
  std::map<uint32_t, std::string> externs;
  uint32_t get(uint32_t at) const { return word(bytes.data() + 32ull + at); }
  bool bounds(uint32_t at, uint64_t n) const { return uint64_t(at) + n <= size; }
  uint32_t extent(uint32_t at) const {
    const auto end = starts.upper_bound(at);
    return end == starts.end() ? 0 : *end - at;
  }
  bool parse() {
    if (bytes.size() < 32 || bytes.size() > 64ull * 1024 * 1024 || word(bytes.data()) != bytes.size()) return false;
    size = word(bytes.data() + 4);
    const uint64_t nr = word(bytes.data() + 8), np = word(bytes.data() + 12), ne = word(bytes.data() + 16);
    const uint64_t table = 32ull + size + nr * 4, strings = table + (np + ne) * 8;
    if (!np || np > 1024 || ne > 1024 || nr > size / 4 || strings > bytes.size()) return false;
    auto name_at = [&](uint64_t i, std::string* out) {
      const uint64_t name = strings + word(bytes.data() + table + i * 8 + 4);
      if (name >= bytes.size()) return false;
      const auto* p = bytes.data() + name;
      const size_t n = strnlen(reinterpret_cast<const char*>(p), bytes.size() - size_t(name));
      if (!n || n > 255 || n == bytes.size() - name) return false;
      out->assign(reinterpret_cast<const char*>(p), n);
      return true;
    };
    for (uint64_t i = np; i < np + ne; ++i) {
      const uint32_t at = word(bytes.data() + table + i * 8);
      std::string s;
      if ((at & 3) || !bounds(at, 4) || !name_at(i, &s) || !externs.emplace(at, s).second) return false;
    }
    starts.insert(size);
    for (uint64_t i = 0; i < nr; ++i) {
      const uint32_t at = word(bytes.data() + 32ull + size + i * 4);
      if ((at & 3) || !bounds(at, 4) || !pointers.insert(at).second || get(at) >= size) return false;
      starts.insert(get(at));
    }
    for (uint64_t i = 0; i < np; ++i) {
      const uint32_t at = word(bytes.data() + table + i * 8);
      std::string s;
      if (!bounds(at, 1) || !name_at(i, &s) || !roots.emplace(s, at).second) return false;
      starts.insert(at);
    }
    return true;
  }
};

namespace detail {
inline void put(std::vector<uint8_t>& v, size_t at, uint32_t x) {
  v[at] = uint8_t(x >> 24); v[at + 1] = uint8_t(x >> 16); v[at + 2] = uint8_t(x >> 8); v[at + 3] = uint8_t(x);
}
// A subtree's content, whatever its layout: each block's words (trailing zero padding left out), pointers by
// what they point at. Externals and blocks past the data end refuse ("" means not comparable).
inline std::string tree(const Archive& z, uint32_t at, std::map<uint32_t, std::string>& memo, unsigned& budget) {
  if (const auto it = memo.find(at); it != memo.end()) return it->second;
  if (at >= z.size || budget == 0) return "";
  --budget;
  memo[at] = "@cycle";
  uint32_t end = at + z.extent(at);
  if (end <= at || end > z.size) return memo[at] = "";
  while (end >= at + 4 && !z.pointers.count(end - 4) && z.get(end - 4) == 0) end -= 4;
  std::string s;
  s.reserve(size_t(end - at) + 16);
  for (uint32_t p = at; p + 4 <= end; p += 4) {
    if (z.externs.count(p)) return memo[at] = "";
    if (z.pointers.count(p)) {
      const std::string t = tree(z, z.get(p), memo, budget);
      if (t.empty()) return memo[at] = "";
      s += "P{" + std::to_string(t.size()) + ":" + (t.size() > 64 ? t.substr(0, 32) + std::to_string(std::hash<std::string>{}(t)) : t) + "}";
    } else {
      // -0.0 (an exporter's sign bit on a zero float) reads as 0.0. This only decides whether a model is taken;
      // the result never carries the pack's data, so a word read this way cannot change the game.
      const uint32_t w = z.get(p) == 0x80000000u ? 0u : z.get(p);
      s.append(reinterpret_cast<const char*>(&w), 4);
    }
  }
  return memo[at] = "B" + std::to_string(std::hash<std::string>{}(s)) + "/" + std::to_string(s.size());
}
inline uint32_t ptr(const Archive& z, uint32_t at) { return z.pointers.count(at) ? z.get(at) : 0; }
// Joint depths in drawing order (child +8 before next +0xC), bounded.
inline bool depths(const Archive& z, uint32_t j, unsigned d, std::vector<uint32_t>* out, std::set<uint32_t>* seen) {
  while (j) {
    if (!z.bounds(j, 0x40) || !seen->insert(j).second || out->size() > 4096) return false;
    out->push_back(d);
    if (const uint32_t c = ptr(z, j + 8)) if (!depths(z, c, d + 1, out, seen)) return false;
    j = ptr(z, j + 0xC);
  }
  return true;
}
inline bool joints_in_order(const Archive& z, uint32_t j, std::vector<uint32_t>* out, std::set<uint32_t>* seen) {
  while (j) {
    if (!z.bounds(j, 0x40) || !seen->insert(j).second || out->size() > 4096) return false;
    out->push_back(j);
    if (const uint32_t c = ptr(z, j + 8)) if (!joints_in_order(z, c, out, seen)) return false;
    j = ptr(z, j + 0xC);
  }
  return true;
}
}  // namespace detail

// `online` gets the original with the pack's article models in (empty when no article model could be taken, so
// the original file plays). `note` lists what was taken and what was left. False only on an unreadable file.
inline bool article_models_online(const std::vector<uint8_t>& clean, const std::vector<uint8_t>& pack,
                                  std::vector<uint8_t>* online, std::string* note) {
  using namespace detail;
  online->clear();
  Archive a{clean}, b{pack};
  // The root named ftData<Name> (Link's and the Ice Climbers' files have more roots beside it); the same in both.
  auto ft_root = [](const Archive& z, std::string* name) {
    for (const auto& [n, at] : z.roots) if (n.rfind("ftData", 0) == 0) { *name = n; return at; }
    return UINT32_MAX;
  };
  std::string name_a, name_b;
  if (!a.parse() || !b.parse()) { *note = "not a readable archive"; return false; }
  const uint32_t ra = ft_root(a, &name_a), rb = ft_root(b, &name_b);
  if (ra == UINT32_MAX || rb == UINT32_MAX || name_a != name_b) {   // a pack's extra roots are never used: the result is the original's file
    *note = "not a fighter data file";
    return false;
  }
  if (!a.bounds(ra, 0x60) || !b.bounds(rb, 0x60)) { *note = "not a fighter data file"; return false; }
  const uint32_t la = ptr(a, ra + 0x48), lb = ptr(b, rb + 0x48);
  if (!la || !lb) { *note = "no articles"; return true; }
  std::map<uint32_t, std::string> ma, mb;
  unsigned budget_a = 400000, budget_b = 400000;
  // Whole: the pack's joint tree replaces the original's. Meshes: the original's joints stay (exactly, so nothing a hitbox
  // rides on moves) and each takes the pack's mesh from the joint in its place (a joint the pack re-exported with
  // other numbers, or scaled: Fox's blaster).
  struct Take { uint32_t model_desc_a, joint_b; unsigned index; bool meshes; std::vector<std::pair<uint32_t, uint32_t>> joint_mesh; };
  constexpr uint32_t kBehaviourJoint = 0x20u | 0x4000u;   // particle and spline joints carry no mesh at +0x10
  std::vector<Take> takes;
  std::string left;
  const unsigned count = std::min(a.extent(la), b.extent(lb)) / 4;   // the article list: one pointer each
  for (unsigned i = 0; i < count && i < 64; ++i) {
    const uint32_t xa = ptr(a, la + i * 4), xb = ptr(b, lb + i * 4);
    if (!xa || !xb || !a.bounds(xa, 0x18) || !b.bounds(xb, 0x18)) continue;
    bool other_changed = false;
    for (uint32_t f : {0u, 4u, 8u, 0xCu, 0x14u}) {
      const uint32_t ta = ptr(a, xa + f), tb = ptr(b, xb + f);
      const std::string ha = ta ? tree(a, ta, ma, budget_a) : "-", hb = tb ? tree(b, tb, mb, budget_b) : "-";
      if (ha.empty() || ha != hb) other_changed = true;
    }
    const uint32_t da = ptr(a, xa + 0x10), db = ptr(b, xb + 0x10);
    if (!da || !db || !a.bounds(da, 0xC) || !b.bounds(db, 0xC)) continue;
    const std::string hma = tree(a, da, ma, budget_a), hmb = tree(b, db, mb, budget_b);
    if (!hma.empty() && hma == hmb) continue;   // the same model
    if (other_changed) { left += " " + std::to_string(i) + " (its data changed)"; continue; }
    // The model's joints: the original's first, in the same order and place (a hitbox or an attach point names a
    // joint by its index), the pack's own joints only after them.
    const uint32_t ja = ptr(a, da), jb = ptr(b, db);
    std::vector<uint32_t> dep_a, dep_b, ord_a, ord_b;
    std::set<uint32_t> s1, s2, s3, s4;
    if (!ja || !jb || !depths(a, ja, 0, &dep_a, &s1) || !depths(b, jb, 0, &dep_b, &s2) ||
        dep_b.size() < dep_a.size() || !std::equal(dep_a.begin(), dep_a.end(), dep_b.begin()) ||
        !joints_in_order(a, ja, &ord_a, &s3) || !joints_in_order(b, jb, &ord_b, &s4)) {
      left += " " + std::to_string(i) + " (its joints moved)";
      continue;
    }
    bool same_place = true;
    for (size_t k = 0; k < ord_a.size() && same_place; ++k)
      for (uint32_t o = 0x14; o < 0x38; o += 4) {   // rotation, scale, translation, as numbers: -0.0 is 0.0
        const uint32_t wa = a.get(ord_a[k] + o), wb = b.get(ord_b[k] + o);
        float fa, fb;
        std::memcpy(&fa, &wa, 4);
        std::memcpy(&fb, &wb, 4);
        if (!(fa == fb)) { same_place = false; break; }   // a NaN never matches
      }
    if (!same_place) {
      Take t{da, jb, i, true, {}};
      for (size_t k = 0; k < ord_a.size(); ++k) {
        const uint32_t fa = a.get(ord_a[k] + 4), fb = b.get(ord_b[k] + 4);
        if ((fa | fb) & kBehaviourJoint) continue;
        t.joint_mesh.push_back({ord_a[k], ptr(b, ord_b[k] + 0x10)});   // 0: the pack draws nothing there
      }
      takes.push_back(std::move(t));
      continue;
    }
    takes.push_back({da, jb, i, false, {}});
  }
  if (takes.empty()) { *note = left.empty() ? "no article model to take" : "articles kept standard:" + left; return true; }

  // Copy each taken joint tree (every object it reaches) after the original data, 32-byte phase kept.
  std::set<uint32_t> copy;
  for (const Take& t : takes) {
    std::vector<uint32_t> pending;
    if (!t.meshes) pending.push_back(t.joint_b);
    for (const auto& jm : t.joint_mesh) if (jm.second) pending.push_back(jm.second);
    while (!pending.empty()) {
      const uint32_t at = pending.back(); pending.pop_back();
      if (at >= b.size || !copy.insert(at).second) continue;
      const uint32_t n = b.extent(at);
      if (!n) { *note = "an article model reaches past the file"; return true; }
      if (b.externs.lower_bound(at) != b.externs.end() && b.externs.lower_bound(at)->first < uint64_t(at) + n) {
        *note = "an article model uses an external symbol"; return true;
      }
      for (auto p = b.pointers.lower_bound(at); p != b.pointers.end() && *p < uint64_t(at) + n; ++p) pending.push_back(b.get(*p));
      if (copy.size() > 100000) { *note = "an article model is too large"; return true; }
    }
  }
  std::vector<uint8_t> data(clean.begin() + 32, clean.begin() + 32 + a.size);
  std::map<uint32_t, uint32_t> moved;
  for (auto it = copy.begin(); it != copy.end();) {
    const uint32_t run_start = *it;
    uint32_t run_end = run_start + b.extent(run_start);
    auto jt = std::next(it);
    while (jt != copy.end() && *jt == run_end) { run_end += b.extent(*jt); ++jt; }
    size_t base = (data.size() + 31) & ~size_t(31);
    base += run_start & 31;
    data.resize(base, 0);
    data.insert(data.end(), b.bytes.begin() + 32 + run_start, b.bytes.begin() + 32 + run_end);
    for (auto kt = it; kt != jt; ++kt) moved[*kt] = uint32_t(base + (*kt - run_start));
    it = jt;
  }
  data.resize((data.size() + 31) & ~size_t(31), 0);
  std::set<uint32_t> relocs(a.pointers.begin(), a.pointers.end());
  for (const auto& [from, to] : moved) {
    const uint32_t n = b.extent(from);
    for (auto p = b.pointers.lower_bound(from); p != b.pointers.end() && *p < uint64_t(from) + n; ++p) {
      const auto target = moved.find(b.get(*p));
      if (target == moved.end()) { *note = "an article model points outside what was copied"; return true; }
      put(data, to + (*p - from), target->second);
      relocs.insert(to + (*p - from));
    }
  }
  std::string taken;
  for (const Take& t : takes) {
    if (!t.meshes) {   // the original model description now names the pack's joints
      put(data, t.model_desc_a, moved.at(t.joint_b));
      taken += " " + std::to_string(t.index);
      continue;
    }
    for (const auto& [joint, mesh] : t.joint_mesh) {   // each original joint draws the pack's mesh (or none)
      if (mesh) { put(data, joint + 0x10, moved.at(mesh)); relocs.insert(joint + 0x10); }
      else { put(data, joint + 0x10, 0); relocs.erase(joint + 0x10); }
    }
    taken += " " + std::to_string(t.index) + " (meshes)";
  }
  const uint32_t np = word(clean.data() + 12);
  const size_t old_tables = 32ull + a.size + size_t(word(clean.data() + 8)) * 4;
  std::vector<uint8_t> file(32, 0);
  std::copy(clean.begin() + 16, clean.begin() + 32, file.begin() + 16);
  file.insert(file.end(), data.begin(), data.end());
  for (uint32_t r : relocs) { file.resize(file.size() + 4); put(file, file.size() - 4, r); }
  file.insert(file.end(), clean.begin() + old_tables, clean.end());
  put(file, 0, uint32_t(file.size()));
  put(file, 4, uint32_t(data.size()));
  put(file, 8, uint32_t(relocs.size()));
  put(file, 12, np);

  // The proof: everything but the taken models is the original's, by content.
  Archive c{file};
  if (!c.parse()) { *note = "the result did not read back"; return true; }
  std::map<uint32_t, std::string> mc, ma2;
  unsigned bc = 400000, ba = 400000;
  std::string name_c;
  const uint32_t rc = ft_root(c, &name_c);
  if (rc == UINT32_MAX) { *note = "the result did not read back"; return true; }
  for (uint32_t f = 0; f < 0x60; f += 4) {
    if (f == 0x48) continue;
    const uint32_t ta = ptr(a, ra + f), tc = ptr(c, rc + f);
    if ((ta ? tree(a, ta, ma2, ba) : "-") != (tc ? tree(c, tc, mc, bc) : "-")) { *note = "the result changed fighter data"; return true; }
  }
  *online = std::move(file);
  *note = "article models" + taken + (left.empty() ? std::string() : "; kept standard:" + left);
  return true;
}
}  // namespace host::cosmetics::fighter_graft
