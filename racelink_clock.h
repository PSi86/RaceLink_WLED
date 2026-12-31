#pragma once
// RaceLink effect clock -- what time it is for the effects of this node.
//
// WLED effects take their time from strip.now = millis() + strip.timebase.
// Nodes show the same picture at the same moment only if strip.now is the same
// on all of them. This class knows the clock of the master, and strip.timebase
// is calculated from it and from nothing else.
//
// Wire format: OPC_SYNC (P_Sync in racelink_proto.h). With SYNC_FLAG_TURNS it
// carries the complete 32-bit clock of the master, which is taken over as it
// is. Without it, from a gateway up to 1.0, it carries only the lower 24 bits,
// which start again every 4 h 39 min 37 s. The node then has to count the turns
// itself, and one that was started later has counted fewer.
//
// Header is WLED-neutral (stdint only) and is tested on the host by
// tests/test_clock.py.

#include <stdint.h>

namespace RaceLinkClock {

class EffectClock {
public:
  // hardMs: a larger error is corrected at once. stepMs: a smaller one by at
  // most this much per SYNC, so that nothing visibly jerks.
  EffectClock(uint32_t hardMs, uint32_t stepMs) : hardMs_(hardMs), stepMs_(stepMs) {}

  // A SYNC has arrived. ``atOnce`` corrects small errors at once too, for a
  // node that is about to start an effect.
  void onSync(uint32_t ts24, bool hasTurns, uint8_t turns, bool atOnce, uint32_t nowMs) {
    ts24 &= 0x00FFFFFFUL;
    uint32_t master;
    if (hasTurns)    master = ((uint32_t)turns << 24) | ts24;
    else if (synced_) master = nearest(ts24, nowMs + diff_);
    else             master = ts24;

    const uint32_t want = master - nowMs;
    errorMs_ = (int32_t)(want - (ownMaster_ ? 0U : diff_));
    const uint32_t size = errorMs_ < 0 ? 0U - (uint32_t)errorMs_ : (uint32_t)errorMs_;
    if (!synced_ || ownMaster_ || atOnce || size > hardMs_) diff_ = want;
    else if (size > stepMs_) diff_ += errorMs_ < 0 ? 0U - stepMs_ : stepMs_;
    else diff_ = want;

    synced_    = true;
    ownMaster_ = false;
  }

  // This node is the master itself (headless mode): its own millis() counts,
  // until the next SYNC of another master arrives.
  void followSelf() { ownMaster_ = true; }

  // False until somebody has said what time it is. WLED's clock counts then.
  bool known() const { return synced_ || ownMaster_; }

  // How far this node stays behind the master, for effects that run through the
  // groups one after the other.
  void setOffset(int32_t offsetMs) { offsetMs_ = offsetMs; }
  int32_t offset() const { return offsetMs_; }

  // The value for strip.timebase. Only if known().
  uint32_t timebase() const { return (ownMaster_ ? 0U : diff_) - (uint32_t)offsetMs_; }

  // Error found by the last SYNC, before its correction. For the info page.
  int32_t lastErrorMs() const { return errorMs_; }

private:
  // The time with these lower 24 bits that lies nearest to the expected one.
  static uint32_t nearest(uint32_t ts24, uint32_t expected) {
    int32_t d = (int32_t)((ts24 - expected) & 0x00FFFFFFUL);
    if (d >= 0x00800000L) d -= 0x01000000L;
    return expected + (uint32_t)d;
  }

  uint32_t hardMs_, stepMs_;
  uint32_t diff_      = 0;   // clock of the master minus millis()
  int32_t  offsetMs_  = 0;
  int32_t  errorMs_   = 0;
  bool     synced_    = false;
  bool     ownMaster_ = false;
};

} // namespace RaceLinkClock
