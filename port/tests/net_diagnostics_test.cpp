#include "netplay_summary.h"
#include <cstdio>
#include <cstdlib>
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "line %d: %s\n", __LINE__, #x); std::abort(); } } while (0)
int main() {
  slippi::diagnostics::Summary s;
  s.begin(2); s.frames = 120; s.max_rollback = 7; s.held_up = 2; s.fell_behind = 3;
  for (unsigned i = 1; i <= 100; ++i) s.ping.add(i);
  {   // the match a stretch at a time, scored as Slippi 4.0's match-quality does (the cases are its own tests')
    struct Sim {
      slippi::diagnostics::Quality q; double t = 1; uint64_t stalls = 0; int f = 1, behind = 1, delay = 2; double step = 1 / 59.94;
      void run(int n) { for (int i = 0; i < n; ++i) { q.tick(f, t, stalls, behind, delay); t += step; ++f; } }
      void stall(int n) { for (int i = 0; i < n; ++i) { ++stalls; q.tick(f, t, stalls, 8, delay); t += 1 / 59.94; } }
    };
    auto warm = [] { Sim s; s.run(120); return s; };
    { Sim s = warm(); s.run(480 * 60); CHECK(s.q.debt == 0 && !s.q.end_frame && s.q.uneven == 0 && s.q.windows == 192); }
    { Sim s; s.behind = 3; s.run(120 + 3 * 150); CHECK(!s.q.end_frame); s.run(150); CHECK(s.q.end_frame == 720 && s.q.debt == 32 && s.q.far == 4); }
    { Sim s; s.behind = 2; s.run(120 + 4 * 150); CHECK(s.q.debt == 16); s = Sim(); s.behind = 2; s.f = 3600; s.run(1500); CHECK(s.q.debt <= 4 && !s.q.end_frame); }
    { Sim s = warm(); for (int i = 0; i < 20; ++i) { s.stall(2); s.run(5); } CHECK(s.q.stall_events == 1 && !s.q.end_frame); }   // one spike
    { Sim s = warm(); for (int i = 0; i < 3; ++i) { s.stall(5); s.run(40); } CHECK(s.q.stall_events == 3); s.run(31); CHECK(s.q.debt == 9 && s.q.stalled == 1); }
    { Sim s = warm(); for (int i = 0; i < 3; ++i) { s.stall(4); s.run(40); } s.run(31); CHECK(s.q.stall_events == 0 && s.q.debt == 3); }
    { Sim s = warm(); s.stall(120); s.run(151); CHECK(s.q.debt == 15); }   // the worst of the three, not their sum
    { Sim s; s.run(60); s.stall(60); s.run(60 + 4 * 150); CHECK(s.q.debt == 0 && s.q.stall_events == 0); }   // loading
    { Sim s; s.delay = 1; s.behind = 3; s.run(120 + 150); CHECK(s.q.debt == 4); }   // one frame of delay is a choice
    { Sim s = warm(); s.step = 1 / 39.0; s.run(151); CHECK(s.q.debt == 8 && s.q.slow == 1 && s.q.far == 0); }
  }
  CHECK(s.line(9, 4, 1, "completed") == "netplay summary: mode direct frames 120 secs 2.000 ping p50 50 p95 95 max 100 rollbacks 9 max-rollback 7 stalls 4 held-up 2 fell-behind 3 desyncs 1 result completed");
  s.begin(1); CHECK(s.ping.count == 0 && s.mode == "unranked" && s.held_up == 0);
  s.begin(0);
  CHECK(s.mode == "ranked");
  return 0;
}
