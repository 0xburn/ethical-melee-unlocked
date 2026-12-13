#ifdef NDEBUG
#undef NDEBUG  // This is an assertion-driven test even in the release build used for QA.
#endif
#include "../app/launcher_room_state.h"
#include <cassert>
#include <iostream>
using namespace launcher::room;
int main(int argc, char** argv) {
  if (argc == 2 && std::string(argv[1]) == "--wire-fixture") {
    std::map<std::string, State> sessions;
    std::string line;
    while (std::getline(std::cin, line)) {
      const json cmd = json::parse(line);
      State& s = sessions[cmd.at("client").get<std::string>()];
      const auto op = cmd.value("op", std::string());
      const auto at = cmd.value("at", std::uint64_t(0));
      bool sent = false;
      if (op == "receive") s.receive(cmd.at("frame"), at);
      else if (op == "say") sent = s.party_say(cmd.at("text").get<std::string>(), at);
      else if (op == "leave") s = {};
      json lines = json::array();
      for (const auto& m : s.chat) lines.push_back({{"from",m.from},{"name",m.name},{"body",m.body},{"self",m.self},{"at",m.at_ms}});
      std::cout << json{{"sent",sent},{"out",s.out},{"lines",lines},{"connected",s.connected},{"members",s.members.size()}}.dump() << std::endl;
      s.out.clear();
    }
    return 0;
  }
  State host; host.variant=3; host.arena="arena1234567"; host.name="Host's room";
  const json roster = json::array({{{"id","host"},{"name","Host"}},{{"id","guest"},{"name","Guest"}}});
  assert(host.receive({{"t","welcome"},{"me","host"},{"host","host"},{"players",roster},{"revision",1}}));
  host.ready(true);
  assert(host.can_start());   // 12-13: a host may start alone
  host.receive({{"t","msg"},{"from","intruder"},{"d",{{"kind","mu-launcher-ready"},{"ready",true}}}});
  assert(host.can_start() && !host.admitted.count("intruder"));   // an outsider's ready changes nothing
  host.receive({{"t","msg"},{"from","guest"},{"d",{{"kind","mu-launcher-hello"}}}});   // a launcher says hello first (12-13: admission)
  assert(!host.can_start());  // a member let in but not ready yet holds the start
  host.receive({{"t","msg"},{"from","guest"},{"d",{{"kind","mu-launcher-ready"},{"ready",true}}}});
  assert(host.can_start());
  assert(host.start());
  assert(!host.start());
  assert(!host.started);
  host.host_ready();
  assert(host.started);
  State guest;
  guest.receive({{"t","welcome"},{"me","guest"},{"host","host"},{"players",roster}});
  {
    State a = host, b = guest, outsider;
    assert(!outsider.party_say("not in a party", 1000));
    assert(!a.party_say("  \t\n", 1000));
    assert(a.party_say(" Ready    for doubles ", 1000));
    const json payload = a.out.back();
    assert(payload["t"] == "msg" && !payload.count("to"));
    assert(payload["d"]["body"] == "Ready for doubles");
    const auto relay = [&](State& state, const std::string& sender, json data, std::uint64_t at = 1010) {
      state.receive({{"t","msg"},{"from",sender},{"d",std::move(data)}}, at);
    };
    relay(b, "unknown", payload["d"]);
    relay(outsider, "host", payload["d"]);
    assert(b.chat.empty() && outsider.chat.empty());
    json spoof = payload["d"]; spoof["name"] = "Fake Admin";
    relay(b, "host", spoof);
    relay(a, "host", payload["d"]);  // an echoed packet doesn't duplicate the sender's line
    assert(b.chat.size()==1 && b.chat[0].name=="Host" && b.chat[0].at_ms==1010 && !b.chat[0].self);
    assert(a.chat.size()==1 && a.chat[0].body==b.chat[0].body && a.chat[0].self);
    auto corrupt = payload["d"]; corrupt["body"] = "\nnot canonical";
    relay(b, "host", corrupt);
    corrupt["body"] = 17; relay(b, "host", corrupt);
    assert(b.chat.size()==1);
    assert(a.party_say("one more", 1001) && a.party_say("last one", 1002));
    assert(!a.party_say("too quick", 1003) && a.party_say("now later", 6100));
    for (int n = 0; n < 7; ++n) relay(b, "host", payload["d"], 1200 + n);
    assert(b.chat.size()==5);
    b.receive({{"t","roster"},{"players",json::array({{{"id","guest"},{"name","Guest"}}})}});
    relay(b, "host", payload["d"], 10000);
    assert(b.chat.size()==5 && b.party_received.empty());
  }
  {
    State party;
    const json alice = {{"id","alice-account"},{"connectionId","c-alice"},{"name","Alice"}};
    const json bob = {{"id","bob-account"},{"connectionId","c-bob"},{"name","Bob"}};
    const json carol = {{"id","carol-account"},{"connectionId","c-carol"},{"name","Carol"}};
    party.receive({{"t","welcome"},{"me","c-alice"},{"host","c-alice"},
                   {"participants",json::array({alice,bob,carol})}});
    assert(party.party_say("before leave", 1000));
    const json remaining = json::array({alice,carol});
    party.receive({{"t","leave"},{"player","c-bob"},{"host","c-alice"},
                   {"participants",remaining},
                   {"players",json::array({{{"id","alice-account"}},{{"id","carol-account"}}})}});
    assert(party.connected && party.hosting() && party.members.size()==2);
    assert(party.members.count("c-alice") && party.members.count("c-carol") && !party.members.count("c-bob"));
    assert(party.party_say("after leave", 1010));
    party.receive({{"t","msg"},{"from","c-carol"},{"d",{{"kind","mu-launcher-party-chat"},{"body","still here"}}}},1020);
    party.receive({{"t","msg"},{"from","c-bob"},{"d",{{"kind","mu-launcher-party-chat"},{"body","not in party"}}}},1030);
    assert(party.chat.size()==3 && party.chat.back().name=="Carol");
  }
  {
    // Match the authoritative Rooms control event after the party leader leaves.
    // Its participants use socket ids and its players use account ids.
    const json alice = {{"id","alice-account"},{"connectionId","c-alice"},{"name","Alice"}};
    const json bob = {{"id","bob-account"},{"connectionId","c-bob"},{"name","Bob"}};
    const json carol = {{"id","carol-account"},{"connectionId","c-carol"},{"name","Carol"}};
    const json everyone = json::array({alice,bob,carol});
    const json remaining = json::array({bob,carol});
    const json migrate = {{"t","leave"},{"player","c-alice"},{"host","c-bob"},{"participants",remaining},
                          {"players",json::array({{{"id","bob-account"}},{{"id","carol-account"}}})}};
    State new_leader, other;
    for (auto [state, me] : {std::pair<State*,const char*>{&new_leader,"c-bob"}, {&other,"c-carol"}}) {
      state->code = "room123456";
      assert(!state->receive({{"t","welcome"},{"me",me},{"host","c-alice"},{"participants",everyone}}));
      assert(state->receive({{"t","msg"},{"from","c-alice"},{"d",{{"kind","mu-launcher-room"},
          {"arena","arena123456"},{"name","Shared party"},{"variant",1},{"started",false}}}}));
      state->ready(true);
      state->receive({{"t","msg"},{"from","c-alice"},{"d",{{"kind","mu-launcher-party-chat"},{"body","Before leader left"}}}},1000);
      assert(state->chat.size()==1 && state->chat.back().name=="Alice");
      assert(!state->receive({{"t","msg"},{"from","c-carol"},{"host","c-carol"},
          {"d",{{"kind","mu-launcher-room"},{"arena","bogus999"},{"variant",3}}}}));
      assert(state->host=="c-alice" && state->arena=="arena123456");
      state->out.clear();
    }
    for (auto* state : {&new_leader,&other}) {
      assert(state->receive(migrate));
      assert(state->connected && state->host=="c-bob" && state->members.size()==2 && !state->members.count("c-alice"));
      assert(state->configured && state->arena=="arena123456" && state->variant==1 && state->code=="room123456");
      assert(state->chat.size()==1 && state->chat[0].body=="Before leader left");
      assert(!state->started && !state->launch_due && !state->can_start());
      assert(!state->members.at("c-bob").ready && !state->members.at("c-carol").ready);
      assert(!state->receive({{"t","host"},{"host","c-bob"}}));  // repeat does not reset readiness
    }
    assert(new_leader.hosting() && !other.hosting());
    assert(new_leader.out.back()["d"]["kind"]=="mu-launcher-room");
    assert(new_leader.out.back()["d"]["arena"]=="arena123456");
    assert(other.out.back()["to"]=="c-bob" && other.out.back()["d"]["kind"]=="mu-launcher-hello");
    new_leader.ready(true);
    other.ready(true);
    assert(!new_leader.can_start());
    new_leader.receive({{"t","msg"},{"from","c-carol"},{"d",other.out.back()["d"]}});
    assert(new_leader.can_start());
    assert(new_leader.party_say("New leader hello",1200));
    other.receive({{"t","msg"},{"from","c-bob"},{"d",new_leader.out.back()["d"]}},1201);
    other.receive({{"t","msg"},{"from","c-alice"},{"d",{{"kind","mu-launcher-party-chat"},{"body","Rejected after leaving"}}}},1202);
    assert(other.chat.size()==2 && other.chat.back().name=="Bob" && other.chat.back().body=="New leader hello");
    other.launch_due = true;
    assert(!other.receive({{"t","leave"},{"player","c-bob"},{"host","c-carol"},{"participants",json::array({carol})}}));
    assert(!other.connected && other.error=="The host left the room.");
  }
  const json configuration = host.out.back()["d"];
  assert(!guest.receive({{"t","msg"},{"from","intruder"},{"d",configuration}}));
  assert(!guest.launch_due);
  assert(guest.receive({{"t","msg"},{"from","host"},{"d",configuration}}));
  assert(guest.launch_due && guest.variant==3);
  guest.launch_due=false;
  guest.receive({{"t","msg"},{"from","host"},{"d",configuration}});
  assert(!guest.launch_due);
  // Late joiners receive the same arena, without restarting the original pair.
  host.receive({{"t","lobby"},{"host","host"},{"players",json::array({
    {{"id","host"}},{{"id","guest"}},{{"id","late"}}})},{"revision",2}});
  host.receive({{"t","msg"},{"from","late"},{"d",{{"kind","mu-launcher-hello"}}}});
  assert(host.out.back()["to"]=="late");
  assert(host.out.back()["d"]["arena"]==host.arena);
  assert(host.out.back()["d"]["started"]==true);
  guest.receive({{"t","lobby"},{"host","guest"},{"players",json::array({{{"id","guest"}}})}});
  assert(!guest.connected && !guest.error.empty());
  std::cout << "Launcher room readiness, host authority, single start, late join and pre-start leadership migration passed\n";
}
