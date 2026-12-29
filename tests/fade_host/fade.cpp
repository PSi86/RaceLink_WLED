// RaceLinkFade (racelink_fade.h): who is addressed, repeated packets, the
// course of a fade and what ends it. Run by tests/test_fade.py; exit code 1 on
// a failed check.
#include <racelink_fade.h>

#include <cstdio>
#include <vector>

using namespace RaceLinkFade;
using RaceLinkProto::FADE_EXCEPT;
using RaceLinkProto::FADE_ONLY;

namespace {

int g_failures = 0;

void check(bool ok, const char* what) {
  if (!ok) {
    std::printf("FAIL: %s\n", what);
    ++g_failures;
  }
}

void checkLevel(Dimmer& d, uint32_t now, int want, const char* what) {
  const int got = d.level(now);
  if (got != want) {
    std::printf("FAIL: %s: level %d, expected %d\n", what, got, want);
    ++g_failures;
  }
}

std::vector<uint8_t> fade(uint8_t mode, uint8_t id, uint8_t level, uint16_t ms,
                          std::vector<uint8_t> groups = {}) {
  std::vector<uint8_t> b{mode, id, level, (uint8_t)ms, (uint8_t)(ms >> 8)};
  b.insert(b.end(), groups.begin(), groups.end());
  return b;
}

bool feed(Dimmer& d, const std::vector<uint8_t>& b, uint8_t group, uint32_t now) {
  return d.onFade(b.data(), (uint8_t)b.size(), group, now);
}

void testWhoIsAddressed() {
  { Dimmer d; check(feed(d, fade(FADE_EXCEPT, 1, 0, 0), 7, 0), "except nobody: everyone"); }
  { Dimmer d; check(!feed(d, fade(FADE_EXCEPT, 1, 0, 0, {3, 7}), 7, 0), "except 3 and 7: 7 is immune");
    checkLevel(d, 1, FULL, "an immune node stays bright"); }
  { Dimmer d; check(feed(d, fade(FADE_EXCEPT, 1, 0, 0, {3, 7}), 8, 0), "except 3 and 7: 8 fades"); }
  { Dimmer d; check(feed(d, fade(FADE_ONLY, 1, 0, 0, {3, 7}), 7, 0), "only 3 and 7: 7 fades"); }
  { Dimmer d; check(!feed(d, fade(FADE_ONLY, 1, 0, 0, {3, 7}), 8, 0), "only 3 and 7: 8 does not"); }

  std::vector<uint8_t> full;
  for (uint8_t g = 1; g <= RaceLinkProto::FADE_MAX_GROUPS; ++g) full.push_back(g);
  { Dimmer d; check(feed(d, fade(FADE_ONLY, 1, 0, 0, full), 17, 0), "a full list reaches its last group"); }
}

void testMalformed() {
  Dimmer d;
  check(!feed(d, fade(FADE_ONLY, 1, 0, 0), 7, 0), "only nobody is malformed");
  check(!feed(d, fade(2, 1, 0, 0, {7}), 7, 0), "unknown mode with the group in the list");
  check(!feed(d, fade(2, 1, 0, 0), 7, 0), "unknown mode with an empty list");
  check(!feed(d, {FADE_EXCEPT, 1, 0, 0}, 7, 0), "shorter than the head");
  check(!feed(d, fade(FADE_ONLY, 1, 0, 0, std::vector<uint8_t>(18, 7)), 7, 0), "longer than a body can be");
  checkLevel(d, 0, FULL, "malformed packets change nothing");
}

void testCourse() {
  Dimmer d;
  checkLevel(d, 0, FULL, "undimmed after the start");
  check(!d.dimmed(0), "and not reported as dimmed");
  feed(d, fade(FADE_EXCEPT, 1, 0, 1000), 7, 5000);
  checkLevel(d, 5000, 255, "starts where it was");
  checkLevel(d, 5500, 128, "half way after half the time");
  checkLevel(d, 6000, 0, "arrives after the given time");
  checkLevel(d, 900000, 0, "and stays, for however long");
  check(d.dimmed(900000), "reported as dimmed");

  feed(d, fade(FADE_EXCEPT, 2, 255, 1000), 7, 901000);
  check(d.dimmed(901500), "still dimmed on the way back");
  checkLevel(d, 902000, FULL, "0 and back brings the light back");
  check(!d.dimmed(902000), "no longer reported as dimmed");

  int last = 255;
  bool falls = true;
  feed(d, fade(FADE_EXCEPT, 3, 0, 60000), 7, 1000000);
  for (uint32_t t = 0; t <= 60000; t += 20) {
    const int l = d.level(1000000 + t);
    if (l > last || last - l > 1) falls = false;
    last = l;
  }
  check(falls && last == 0, "60 s are passed in single steps, without a jump");
}

void testInterrupted() {
  Dimmer d;
  feed(d, fade(FADE_EXCEPT, 1, 0, 10000), 7, 0);
  checkLevel(d, 4000, 153, "60 % after 4 of 10 s");
  feed(d, fade(FADE_EXCEPT, 2, 255, 2000), 7, 4000);
  checkLevel(d, 4000, 153, "the next fade starts right there");
  checkLevel(d, 6000, FULL, "and arrives in its own time");
}

void testRepeats() {
  Dimmer d;
  check(feed(d, fade(FADE_EXCEPT, 9, 0, 1000), 7, 0), "the first one counts");
  check(!feed(d, fade(FADE_EXCEPT, 9, 0, 950), 7, 50), "the second one does not");
  checkLevel(d, 500, 128, "and the course stays the same");

  d.end(600, 0);
  check(!feed(d, fade(FADE_EXCEPT, 9, 0, 900), 7, 650), "a late repeat after a new colour is ignored");
  checkLevel(d, 5000, FULL, "the new colour stays bright");

  Dimmer missed;
  check(feed(missed, fade(FADE_EXCEPT, 9, 0, 950), 7, 50), "a node that missed the first takes the second");
  checkLevel(missed, 1000, 0, "and is there at the same time as the others");

  Dimmer later;
  feed(later, fade(FADE_EXCEPT, 9, 0, 0), 7, 0);
  check(feed(later, fade(FADE_EXCEPT, 9, 255, 0), 7, ID_VALID_MS), "after a while the number is a new fade");

  Dimmer other;
  check(!feed(other, fade(FADE_ONLY, 4, 0, 0, {1}), 7, 0), "a fade for others");
  check(feed(other, fade(FADE_ONLY, 4, 0, 0, {7}), 7, 10), "does not use up the number");
}

void testColourEndsDimming() {
  Dimmer d;
  feed(d, fade(FADE_EXCEPT, 1, 0, 0), 7, 0);
  d.end(1000, 700);
  checkLevel(d, 1000, 0, "a new colour comes out of the dark");
  checkLevel(d, 1350, 127, "together with its transition");
  d.end(1350, 700);
  checkLevel(d, 1700, FULL, "a second colour does not slow that down");

  Dimmer running;
  feed(running, fade(FADE_EXCEPT, 1, 0, 10000), 7, 0);
  running.end(5000, 0);
  checkLevel(running, 5000, FULL, "a colour without transition is there at once");
  checkLevel(running, 9000, FULL, "and the fade does not go on");

  Dimmer never;
  never.end(100, 700);
  check(!never.dimmed(100), "a colour on an undimmed node changes nothing");
}

void testSwitchedOff() {
  Dimmer d;
  feed(d, fade(FADE_EXCEPT, 1, 0, 0), 7, 0);
  d.endWhenOff(1000, 700);
  checkLevel(d, 1699, 0, "dark until the light is out");
  checkLevel(d, 1700, FULL, "then ready for the next colour");

  Dimmer half;
  feed(half, fade(FADE_EXCEPT, 1, 100, 0), 7, 0);
  half.endWhenOff(1000, 700);
  checkLevel(half, 1500, 100, "does not get brighter while it goes out");
  half.end(1500, 700);
  checkLevel(half, 1500, 100, "switched on again meanwhile: from where it is");
  checkLevel(half, 2200, FULL, "up to full");

  Dimmer rising;
  feed(rising, fade(FADE_EXCEPT, 1, 0, 0), 7, 0);
  rising.end(1000, 1000);
  rising.endWhenOff(1500, 700);
  checkLevel(rising, 1900, 127, "switched off while it rises: stops rising");

  Dimmer faded;
  feed(faded, fade(FADE_EXCEPT, 1, 100, 0), 7, 0);
  faded.endWhenOff(1000, 700);
  feed(faded, fade(FADE_EXCEPT, 2, 0, 0), 7, 1200);
  checkLevel(faded, 5000, 0, "a fade while it goes out counts for the next colour with 'keep dimming'");
}

void testClockWraps() {
  Dimmer d;
  const uint32_t start = 0xFFFFFF00u;
  feed(d, fade(FADE_EXCEPT, 1, 0, 1000), 7, start);
  checkLevel(d, start + 500, 128, "a fade across the wrap of millis()");
  d.service(start + 1000);
  checkLevel(d, start + 1, 0, "a finished fade does not start again one wrap later");
  check(feed(d, fade(FADE_EXCEPT, 1, 255, 0), 7, start + ID_VALID_MS), "neither does its number stay in use");
}

}  // namespace

int main() {
  testWhoIsAddressed();
  testMalformed();
  testCourse();
  testInterrupted();
  testRepeats();
  testColourEndsDimming();
  testSwitchedOff();
  testClockWraps();
  if (g_failures == 0) std::printf("ok\n");
  return g_failures ? 1 : 0;
}
