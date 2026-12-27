// RaceLinkTrackFx (racelink_track_fx.h): colour table, group range, repeated
// packets and the fade curve. Run by tests/test_track_fx.py; exit code 1 on a
// failed check.
#include <racelink_track_fx.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <vector>

using namespace RaceLinkTrackFx;
using RaceLinkProto::P_TrackFx;

namespace {

int g_failures = 0;

void check(bool ok, const char* what) {
  if (!ok) {
    std::printf("FAIL: %s\n", what);
    ++g_failures;
  }
}

std::vector<uint8_t> colours(uint8_t table, uint8_t first, std::vector<uint32_t> rgb) {
  std::vector<uint8_t> b{table, first, (uint8_t)rgb.size()};
  for (uint32_t c : rgb) {
    b.push_back((uint8_t)(c >> 16));
    b.push_back((uint8_t)(c >> 8));
    b.push_back((uint8_t)c);
  }
  return b;
}

bool feed(SeatColorTable& t, const std::vector<uint8_t>& b) {
  return t.apply(b.data(), (uint8_t)b.size());
}

P_TrackFx fx(uint8_t seat, uint8_t table, uint8_t tag, uint8_t from, uint8_t to,
             uint8_t level = 102, uint8_t dur50ms = 32) {
  return P_TrackFx{(uint8_t)(seat | (table << 4)), tag, from, to,
                   RaceLinkProto::TRACK_FX_TINT, level, dur50ms};
}

void testColourTable() {
  SeatColorTable t;
  check(t.colorFor(0, 0) == NEUTRAL_COLOR, "without a table every seat is neutral");

  check(feed(t, colours(3, 0, {0x111111, 0x222222, 0x333333, 0x444444, 0x555555, 0x666666})),
        "first packet accepted");
  check(t.colorFor(5, 3) == 0x666666, "colour of the first packet");
  check(t.colorFor(6, 3) == NEUTRAL_COLOR, "seat of the missing second packet is neutral");
  check(feed(t, colours(3, 6, {0x777777, 0x888888})), "second packet accepted");
  check(t.colorFor(7, 3) == 0x888888, "colour of the second packet");
  check(t.colorFor(0, 3) == 0x111111, "second packet keeps the first six colours");

  check(t.colorFor(0, 4) == NEUTRAL_COLOR, "the host means a newer table: neutral, not a wrong pilot");

  check(feed(t, colours(4, 6, {0xAAAAAA, 0xBBBBBB})), "packet of a new table accepted");
  check(t.colorFor(6, 4) == 0xAAAAAA, "colour of the new table");
  check(t.colorFor(0, 4) == NEUTRAL_COLOR, "a new table number drops the old colours");
}

void testMalformedColours() {
  SeatColorTable t;
  feed(t, colours(1, 0, {0x010203}));
  std::vector<uint8_t> b = colours(2, 0, {0x111111, 0x222222});
  b.pop_back();
  check(!feed(t, b), "length does not match count");
  check(!feed(t, {2, 0}), "shorter than the head");
  check(!feed(t, {2, 0, 0}), "no colours");
  check(!feed(t, colours(2, 0, std::vector<uint32_t>(7, 0x111111))), "more than six colours");
  check(!feed(t, colours(2, 14, {1, 2, 3})), "seats beyond the last one");
  check(!feed(t, colours(16, 0, {1})), "table number beyond four bits");
  check(t.colorFor(0, 1) == 0x010203, "a rejected packet leaves the table alone");
  check(feed(t, colours(2, 14, {0x0E0E0E, 0x0F0F0F})), "last two seats accepted");
  check(t.colorFor(15, 2) == 0x0F0F0F, "seat 15");
}

void testGroupRange() {
  check(groupInRange(3, 3, 3), "single group");
  check(!groupInRange(4, 3, 3), "neighbour of a single group");
  check(groupInRange(2, 2, 5) && groupInRange(5, 2, 5), "both ends are included");
  check(!groupInRange(1, 2, 5) && !groupInRange(6, 2, 5), "outside the range");
  check(groupInRange(9, 8, 2) && groupInRange(1, 8, 2) && groupInRange(2, 8, 2), "range across start/finish");
  check(!groupInRange(5, 8, 2), "between the ends of a wrapped range");
  check(!groupInRange(0, 1, 254) && !groupInRange(0, 8, 2), "group 0 never matches");
  check(!groupInRange(1, 0, 5) && !groupInRange(1, 1, 255), "ends outside 1..254 are malformed");
}

void testTriggerOnce() {
  Player p;
  check(p.onTrackFx(fx(2, 0, 7, 1, 4), 3, 1000), "first packet plays");
  check(!p.onTrackFx(fx(2, 0, 7, 1, 4), 3, 1100), "repeated packet does not play again");
  check(p.onTrackFx(fx(3, 0, 7, 1, 4), 3, 1200), "the same tag of another seat plays");
  check(p.onTrackFx(fx(2, 0, 8, 1, 4), 3, 1300), "the next tag plays");

  // One event can take several packets with different ranges. A packet that
  // does not cover this node must not use up the tag.
  check(!p.onTrackFx(fx(4, 0, 1, 10, 12), 3, 1400), "another group's range");
  check(p.onTrackFx(fx(4, 0, 1, 3, 3), 3, 1450), "own range with the same tag still plays");

  P_TrackFx unknown = fx(5, 0, 1, 1, 4);
  unknown.style = 200;
  check(!p.onTrackFx(unknown, 3, 1500), "unknown style is ignored");
  check(!p.onTrackFx(fx(6, 0, 1, 1, 4, 0), 3, 1500), "strength 0 is ignored");
  check(!p.onTrackFx(fx(1, 0, 1, 1, 4), 0, 1500), "an unconfigured node never plays");
}

void testColourOfTint() {
  Player p;
  feed(p.colors, colours(5, 0, {0xFF8000, 0x0040FF}));
  p.onTrackFx(fx(1, 5, 1, 1, 1), 1, 0);
  Tint t = p.tint(500);
  check(t.rgb == 0x0040FF && t.level == 102, "tint has the seat's colour and the requested strength");
  Player other;
  feed(other.colors, colours(5, 0, {0xFF8000, 0x0040FF}));
  other.onTrackFx(fx(1, 6, 1, 1, 1), 1, 0);
  check(other.tint(500).rgb == NEUTRAL_COLOR, "tint of an unknown table is neutral");
}

// Highest change of level and of any colour channel within `window` ms.
struct Slope { int level; int channel; };
Slope steepest(const std::vector<Tint>& s, size_t window) {
  Slope m{0, 0};
  for (size_t i = window; i < s.size(); ++i) {
    m.level = std::max(m.level, std::abs((int)s[i].level - (int)s[i - window].level));
    if (!s[i].level || !s[i - window].level) continue;  // colour of nothing is not visible
    for (int sh : {0, 8, 16}) {
      const int a = (int)((s[i].rgb >> sh) & 0xFF), b = (int)((s[i - window].rgb >> sh) & 0xFF);
      m.channel = std::max(m.channel, std::abs(a - b));
    }
  }
  return m;
}

void testCurve() {
  Player p;
  check(p.tint(0).level == 0, "nothing before the first trigger");
  p.onTrackFx(fx(0, 0, 1, 1, 1, 100, 32), 1, 1000);  // 1.6 s
  check(p.tint(1000).level == 0, "starts from nothing");
  int last = -1;
  bool rising = true;
  for (uint32_t t = 1000; t <= 1400; ++t) {
    if ((int)p.tint(t).level < last) rising = false;
    last = p.tint(t).level;
  }
  check(rising, "fade in never steps back");
  check(p.tint(1200).level > 30 && p.tint(1200).level < 70, "halfway through the fade in");
  check(p.tint(1400).level == 100 && p.tint(1799).level == 100, "holds at the requested strength");
  check(p.tint(2200).level > 30 && p.tint(2200).level < 70, "halfway through the fade out");
  check(p.tint(2600).level == 0 && !p.active(2600), "over after 1.6 s");
}

void testNoFlashWhateverTheHostSends() {
  for (int dur : {0, 1, 2, 4, 16, 255}) {
    Player p;
    std::vector<Tint> s;
    p.onTrackFx(fx(0, 0, 1, 1, 1, 255, (uint8_t)dur), 1, 0);
    for (uint32_t t = 0; t < 14000; ++t) s.push_back(p.tint(t));
    // Fade in lasts at least 300 ms; smoothstep is 1.5 times as steep as a line.
    check(steepest(s, 50).level <= 255 * 3 / 2 * 50 / 300 + 2, "no jump of brightness for any duration");
    check(s.back().level == 0, "always ends");
  }
}

void testPilotsInQuickSuccession() {
  Player p;
  feed(p.colors, colours(0, 0, {0xFF0000, 0x00FF00, 0x0000FF, 0xFFFF00}));
  std::vector<Tint> s;
  uint8_t tag = 0;
  for (uint32_t t = 0; t < 6000; ++t) {
    if (t <= 3000 && t % 150 == 0) {
      p.onTrackFx(fx((uint8_t)((t / 150) % 4), 0, ++tag, 1, 1, 102, 32), 1, t);
    }
    s.push_back(p.tint(t));
  }
  bool dark = false;
  for (uint32_t t = 600; t < 3400; ++t) dark = dark || s[t].level < 60;
  check(!dark, "stays lit between pilots");
  const Slope m = steepest(s, 50);
  check(m.level <= 102 * 3 / 2 * 50 / 300 + 2, "strength glides between pilots");
  check(m.channel <= 255 * 3 / 2 * 50 / 300 + 2, "colour glides between pilots");
  check(s.back().level == 0, "ends after the last pilot");
}

void testRelease() {
  Player p;
  p.onTrackFx(fx(0, 0, 1, 1, 1, 200, 255), 1, 0);  // 12.75 s
  check(p.tint(3000).level == 200, "long tint is at full strength");
  p.release(3000);
  check(p.tint(3000).level == 200, "a new scene does not cut the tint off");
  check(p.tint(3250).level < 200 && p.tint(3250).level > 0, "it fades instead");
  check(!p.active(3000 + FADE_OUT_MIN_MS), "and is over after the shortest fade out");
  // A host that sends scenes all the time must not keep the tint alive.
  p.onTrackFx(fx(0, 0, 2, 1, 1, 200, 255), 1, 5000);
  for (uint32_t t = 6000; t < 6600; t += 50) p.release(t);
  check(!p.active(6600), "repeated scenes do not prolong the fade out");
  p.release(9000);
  check(!p.active(9000), "releasing nothing starts nothing");
}

void testClockWrap() {
  Player p;
  const uint32_t start = 0xFFFFFF00u;
  p.onTrackFx(fx(0, 0, 1, 1, 1, 100, 32), 1, start);
  check(p.tint(start + 600).level == 100, "millis() wraps during a tint");
  check(!p.active(start + 1600), "and the tint still ends");
  // A tint that ended weeks ago must not come back when the difference to its
  // start becomes negative or small again.
  check(!p.active(start + 0x80000000u) && !p.active(start + 100), "a finished tint stays finished");
}

}  // namespace

int main() {
  testColourTable();
  testMalformedColours();
  testGroupRange();
  testTriggerOnce();
  testColourOfTint();
  testCurve();
  testNoFlashWhateverTheHostSends();
  testPilotsInQuickSuccession();
  testRelease();
  testClockWrap();
  if (g_failures == 0) std::printf("ok\n");
  return g_failures ? 1 : 0;
}
