// EffectClock (racelink_clock.h): several nodes under one master, one that
// starts late, a master that restarts, a SYNC that gets lost, the phase offset
// and the headless master. Run by tests/test_clock.py; exit code 1 on a failed
// check.
#include <racelink_clock.h>

#include <cstdio>
#include <vector>

using RaceLinkClock::EffectClock;

namespace {

const uint32_t TURN = 1UL << 24;
const uint32_t TICK = 30000;
int g_failures = 0;

void check(bool ok, const char* what) {
  if (!ok) {
    std::printf("FAIL: %s\n", what);
    ++g_failures;
  }
}

// ``boot``: world time at which its millis() was 0.
struct Node {
  uint32_t boot;
  EffectClock clock{200, 15};
  explicit Node(uint32_t b) : boot(b) {}
  uint32_t now(uint32_t t) const { return t - boot + clock.timebase(); }   // = strip.now
};

struct Master {
  uint32_t boot;
  bool     turns;          // false: a gateway up to 1.0
  explicit Master(uint32_t b, bool t = true) : boot(b), turns(t) {}
  void sync(Node& n, uint32_t t, bool atOnce = false) const {
    const uint32_t m = t - boot;
    n.clock.onSync(m & 0xFFFFFFUL, turns, turns ? (uint8_t)(m >> 24) : 128, atOnce, t - n.boot);
  }
};

bool together(const Node& a, const Node& b, uint32_t t, uint32_t within = 1) {
  const int32_t d = (int32_t)(a.now(t) - b.now(t));
  return (d < 0 ? 0U - (uint32_t)d : (uint32_t)d) <= within;
}

void testStartedAfterTheTurn() {
  Master m(0);
  Node early(1000), late(TURN + 40000);
  uint32_t t = 5000;
  for (; t < TURN + 100000; t += TICK) {
    m.sync(early, t);
    if (t >= late.boot) m.sync(late, t);
  }
  check(together(early, late, t), "a node started after the turn has the time of the others");
  check(early.now(t) == t, "and that is the whole clock of the master");
}

void testNothingJumpsAtTheTurn() {
  Master m(0);
  Node n(500);
  uint32_t last = 0;
  bool steady = true;
  for (uint32_t t = TURN - 200000; t < TURN + 200000; t += 1000) {
    if (t % TICK < 1000) m.sync(n, t);
    if (last && n.now(t) - last != 1000) steady = false;
    if (n.clock.known()) last = n.now(t);
  }
  check(steady, "the clock runs through the turn");
}

void testShortRestart() {
  Master m(0);
  Node stays(0), again(0);
  uint32_t t = 7000;
  for (; t < TURN + 7000; t += TICK) {
    m.sync(stays, t);
    m.sync(again, t);
  }
  again = Node(t + 2000);
  check(!again.clock.known(), "a new node knows no time before its first SYNC");
  t += TICK;
  m.sync(stays, t);
  m.sync(again, t);
  check(together(stays, again, t), "a node that restarted for some seconds");
}

void testMasterRestarts() {
  Master m(0);
  Node old(0);
  uint32_t t = 0;
  for (; t < TURN / 2 + 2000000; t += TICK) m.sync(old, t);     // longer than half a turn
  m.boot = t;
  Node fresh(t + 1000);
  t += 20000;
  m.sync(old, t);
  m.sync(fresh, t);
  check(together(old, fresh, t), "old and new nodes after a restart of the master");
  check(old.now(t) == 20000, "all follow the new clock");
}

void testLostSyncs() {
  Master m(0);
  Node a(0), b(100);
  m.sync(a, 1000);
  m.sync(b, 1000);
  m.sync(a, TURN + 9000);                                        // b hears nothing for a whole turn
  check(together(a, b, TURN + 9000), "a node keeps the time while it hears nothing");
  m.sync(b, TURN + 9000 + TICK);
  check(together(a, b, TURN + 9000 + TICK), "and after it hears the master again");
}

void testSmallErrorsAreSpread() {
  Master m(0);
  Node n(0);
  m.sync(n, 10000);
  m.boot = 100;                                                  // the master is 100 ms behind now
  m.sync(n, 40000);
  check(n.now(40000) == 40000 - 15, "15 ms per SYNC");
  check(n.clock.lastErrorMs() == -100, "the whole error is reported");
  m.sync(n, 70000, true);
  check(n.now(70000) == 70000 - 100, "at once for an effect that is about to start");
  m.boot = 400;
  m.sync(n, 100000);
  check(n.now(100000) == 100000 - 400, "a large error at once");
}

void testOffset() {
  Master m(0);
  Node lead(0), behind(0);
  m.sync(lead, 5000);
  behind.clock.setOffset(700);
  m.sync(behind, 5000);
  check(lead.now(6000) - behind.now(6000) == 700, "a group with an offset runs behind");
  behind.clock.setOffset(0);
  check(together(lead, behind, 6000), "and comes back without a SYNC");
  behind.clock.setOffset(65535);
  m.sync(behind, 35000);
  check((int32_t)behind.now(35000) == 35000 - 65535, "also behind a master that has just started");
}

// As before 1.1, see the first line of the class.
void testGatewayWithoutTurns() {
  Master m(0, false);
  Node early(1000), late(TURN + 40000);
  uint32_t t = 5000;
  for (; t < TURN + 100000; t += TICK) {
    m.sync(early, t);
    if (t >= late.boot) m.sync(late, t);
  }
  check(early.now(t) == t, "a node counts the turns it has lived through");
  check(early.now(t) - late.now(t) == TURN, "one that was not there cannot");
  m.turns = true;                                                // the gateway gets its update
  m.sync(early, t);
  m.sync(late, t);
  check(together(early, late, t), "with the turns both agree");
}

void testHeadless() {
  Node master(0), slave(3000);
  Master before(2000000000UL);
  before.sync(master, 2000050000UL);
  master.clock.followSelf();
  uint32_t t = 2000060000UL;
  check(master.now(t) == t, "the headless master goes by its own millis()");
  Master self(0);
  self.sync(slave, t);
  check(together(master, slave, t), "and its nodes with it, after several turns too");
  before.sync(master, t);
  check(master.now(t) == t - before.boot, "until another master is there");
}

void testWrapOfMillis() {
  Master m(0);
  Node a(0), b(123456);
  uint32_t t = 0xFFFFFFFFUL - 40000;
  bool ok = true;
  for (int i = 0; i < 5; ++i, t += TICK) {
    m.sync(a, t);
    m.sync(b, t);
    ok = ok && together(a, b, t);
  }
  check(ok, "after 49.7 days");
}

}  // namespace

int main() {
  testStartedAfterTheTurn();
  testNothingJumpsAtTheTurn();
  testShortRestart();
  testMasterRestarts();
  testLostSyncs();
  testSmallErrorsAreSpread();
  testOffset();
  testGatewayWithoutTurns();
  testHeadless();
  testWrapOfMillis();
  if (g_failures) return 1;
  std::printf("ok\n");
  return 0;
}
