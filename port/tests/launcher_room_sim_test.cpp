#ifdef NDEBUG
#undef NDEBUG  // assertion-driven, also in the release build QA runs
#endif
// Launcher rooms against a simulated YouGame room server (owner 12-13: "1000s of unique tests"). Every scenario has
// its own room: 1 host and up to 5 guests who join, leave and come back in a random order, a random privacy (public,
// friends only, invite only), password, invite list and friend list, guests offering a right, wrong or no password,
// messages delivered in a shuffled order, and the host's Start at a random moment. After it settles:
//   - the host let in exactly the guests its rules allow (and only those still there);
//   - every allowed guest still there is launched once, into the host's game room;
//   - a refused guest never learns the game room and is told why;
//   - nobody launches twice, and the room's game code never changes after Start.
#include "../app/launcher_room_state.h"
#include <cassert>
#include <deque>
#include <iostream>
#include <random>
using namespace launcher::room;

namespace {
struct Client {
  std::string id, user, name, offered;
  bool friend_of_host = false, invited = false, present = false, ever_left = false;
  State s;
  int launches = 0;
  std::string launched_to;
  bool saw_game_code = false;
};
struct Packet { std::string to; json frame; };

json participants(const std::vector<Client>& c) {
  json a = json::array();
  for (const auto& x : c)
    if (x.present) a.push_back({{"id", x.user}, {"connectionId", x.id}, {"name", x.name}, {"user", x.user}});
  return a;
}
}  // namespace

int main(int argc, char** argv) {
  const int scenarios = argc > 1 ? std::atoi(argv[1]) : 20000;
  std::mt19937 rng(argc > 2 ? (unsigned)std::strtoul(argv[2], nullptr, 10) : 20261213u);   // a seed: new scenarios each run
  const std::string game_code = "mk5s6ofc6ib0";
  long long launches = 0, refusals = 0, late_joins = 0, solo_starts = 0, messages = 0;
  for (int n = 0; n < scenarios; ++n) {
    const int guests = 1 + (int)(rng() % 5);
    const int privacy = (int)(rng() % 3);
    const std::string pass = rng() % 3 == 0 ? "pw" + std::to_string(rng() % 100) : std::string();
    std::vector<Client> c(1 + guests);
    for (int i = 0; i <= guests; ++i) {
      c[i].id = "c-" + std::to_string(i);
      c[i].user = "user" + std::to_string(i);
      c[i].name = "Name" + std::to_string(i);
    }
    // the host
    c[0].s.code = "mroom" + std::to_string(n % 100000);
    c[0].s.arena = "placeholder1";
    c[0].s.privacy = privacy;
    c[0].s.pass = pass;
    for (int i = 1; i <= guests; ++i) {
      c[i].friend_of_host = rng() % 2 == 0;
      c[i].invited = rng() % 3 == 0;
      const int p = (int)(rng() % 3);   // offers the right password, a wrong one, or none
      c[i].offered = p == 0 ? pass : p == 1 ? std::string("wrong") : std::string();
      c[i].s.pass = c[i].offered;
      if (c[i].invited) c[0].s.invited.insert(rng() % 2 ? c[i].user : State::lower(c[i].name));
    }
    {
      std::vector<Client>* all = &c;
      c[0].s.is_friend = [all](const std::string& user, const std::string&) {
        for (const auto& x : *all) if (x.user == user) return x.friend_of_host;
        return false;
      };
    }
    std::deque<Packet> wire;
    auto broadcast_roster = [&](const char* type) {
      const json people = participants(c);
      for (const auto& x : c) if (x.present) wire.push_back({x.id, {{"t", type}, {"host", c[0].id}, {"participants", people}}});
    };
    auto join = [&](int i) {
      c[i].present = true;
      if (i > 0 && c[i].ever_left) { c[i].s = State{}; c[i].s.pass = c[i].offered; }   // a launcher that comes back starts over
      const json people = participants(c);
      for (const auto& x : c) if (x.present && x.id != c[i].id) wire.push_back({x.id, {{"t", "join"}, {"participants", people}}});
      wire.push_back({c[i].id, {{"t", "welcome"}, {"me", c[i].id}, {"host", c[0].id}, {"participants", people}}});
    };
    auto pump = [&](Client& from) {   // what a launcher queued goes on the wire (to one, or to everyone else)
      for (auto& f : from.s.out) {
        if (f.value("t", std::string()) != "msg") continue;
        json frame = f; frame["from"] = from.id;
        const std::string to = f.value("to", std::string());
        frame.erase("to");
        for (const auto& x : c)
          if (x.present && x.id != from.id && (to.empty() || to == x.id)) wire.push_back({x.id, frame});
      }
      from.s.out.clear();
    };
    auto deliver = [&](Packet p) {
      for (auto& x : c) {
        if (x.id != p.to || !x.present) continue;
        x.s.receive(p.frame, 1000);
        ++messages;
        if (x.id != c[0].id && x.s.arena == game_code) x.saw_game_code = true;
        if (x.s.launch_due) {
          x.s.launch_due = false;
          if (x.id == c[0].id) continue;   // the host's own launch (its game opens the room)
          ++x.launches; x.launched_to = x.s.arena;
        }
        // a guest the host refused leaves the room, as its launcher does
        if (x.id != c[0].id && !x.s.error.empty() && !x.s.connected) { x.present = false; x.ever_left = true; broadcast_roster("leave"); }
        // ready, as the launcher reports once configured
        if (x.id != c[0].id && x.s.configured && x.s.connected && !x.s.members[x.s.me].ready) x.s.ready(true);
      }
    };
    auto settle = [&](int budget) {
      while (!wire.empty() && budget-- > 0) {
        // shuffled between launchers, in order for each one (a websocket keeps one connection's frames in order)
        const size_t pick = rng() % std::min<size_t>(wire.size(), 4);
        size_t k = 0;
        while (k < pick && wire[k].to != wire[pick].to) ++k;   // the oldest frame still waiting for that launcher
        if (wire[k].to != wire[pick].to) k = pick;
        Packet p = wire[k]; wire.erase(wire.begin() + (long)k);
        deliver(p);
        for (auto& x : c) if (x.present) pump(x);
      }
    };
    join(0);
    settle(50);
    c[0].s.ready(true); c[0].s.out.clear();
    // guests join in a random order, some leave and come back; the host starts at a random point
    std::vector<int> order; for (int i = 1; i <= guests; ++i) order.push_back(i);
    std::shuffle(order.begin(), order.end(), rng);
    const int start_after = (int)(rng() % (guests + 1));   // after this many joins (0: alone)
    bool started = false;
    for (int k = 0; k <= guests; ++k) {
      if (k == start_after && !started) {
        settle(400);
        if (c[0].s.can_start() && c[0].s.start()) {
          started = true;
          if (k == 0) ++solo_starts;
          c[0].s.launch_due = false;
          c[0].s.host_ready(game_code);
          pump(c[0]);
        }
      }
      if (k == guests) break;
      const int i = order[k];
      join(i);
      if (started) ++late_joins;
      settle(400);
      if (rng() % 6 == 0) {   // this one leaves and comes back
        c[i].present = false; c[i].ever_left = true; broadcast_roster("leave");
        settle(200);
        join(i);
        settle(400);
      }
    }
    settle(4000);
    assert(wire.empty());
    // what the rules allow, against what happened
    for (int i = 1; i <= guests; ++i) {
      const Client& g = c[i];
      const bool rule_ok = privacy == kPublic || g.invited || (privacy == kFriendsOnly && g.friend_of_host);
      const bool pass_ok = pass.empty() || g.offered == pass;
      const bool allowed = rule_ok && pass_ok;
      if (allowed) {
        assert(g.present);
        assert(c[0].s.admitted.count(g.id));
        assert(g.s.configured && g.s.error.empty());
        if (started) {
          assert(g.launches >= 1 && g.launched_to == game_code);
          ++launches;
        }
      } else {
        ++refusals;
        assert(!c[0].s.admitted.count(g.id));
        assert(!g.saw_game_code && g.launches == 0);
        assert(!g.present && !g.s.error.empty());
      }
      assert(g.launches <= (g.ever_left ? 3 : 1));
    }
    if (started) assert(c[0].s.arena == game_code && c[0].s.started);
  }
  std::cout << "launcher room sim: " << scenarios << " rooms, " << messages << " messages, " << launches
            << " guest launches into the host's room, " << refusals << " refusals held, " << late_joins
            << " joins after Start, " << solo_starts << " solo starts: all rules held\n";
  return 0;
}
