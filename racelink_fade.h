#pragma once
// RaceLink global fade -- dims whole groups and brings them back.
//
// Wire format: OPC_FADE (racelink_proto.h). The host names the groups in the
// message itself, so a node stores no "takes part" setting that could disagree
// with it. The level lives here and nowhere else: neither the host nor a
// gateway remembers or repeats it.
//
// Design rules:
//   * The dimming is a stage behind everything else. The brightness a node is
//     set to is not touched. At brightness 0 WLED would call the node "off"
//     and restart its effect clock, and nothing would know what to return to.
//   * A colour message ends the dimming, unless it says otherwise. No node
//     stays dark by accident, whoever sends the next colour.
//   * A fade starts from the level of that moment, so a new one may interrupt
//     the running one at any time.
//
// Header is WLED-neutral (stdint and the wire format only) and is tested on
// the host by tests/test_fade.py.

#include <stdint.h>
#include <string.h>

#include "racelink_proto.h"

namespace RaceLinkFade {

static const uint8_t FULL = 255;

// The host sends a fade several times within a fraction of a second. After this
// time the number may mean another fade, for example after a restart of the host.
static const uint16_t ID_VALID_MS = 5000;

// Call level() or service() at least once per loop, also while nothing is
// drawn: it notes the end of a fade, which must not come back when millis() has
// gone round once.
class Dimmer {
public:
  // Body of an OPC_FADE packet. True if this node acts on it.
  bool onFade(const uint8_t* body, uint8_t len, uint8_t myGroup, uint32_t nowMs) {
    using namespace RaceLinkProto;
    P_FadeHead h;
    if (len < sizeof(h) || len > MAX_P_FADE) return false;
    memcpy(&h, body, sizeof(h));
    const uint8_t count = (uint8_t)(len - sizeof(h));
    if (h.mode != FADE_ONLY && h.mode != FADE_EXCEPT) return false;
    if (h.mode == FADE_ONLY && count == 0) return false;

    const bool listed = memchr(body + sizeof(h), myGroup, count) != nullptr;
    if (listed != (h.mode == FADE_ONLY)) return false;

    service(nowMs);
    if (idValid_ && h.id == id_) return false;  // repeated packet
    id_      = h.id;
    idAtMs_  = nowMs;
    idValid_ = true;

    move(h.level, h.durationMs, nowMs);
    return true;
  }

  // A new colour takes over: back to full within the time its own transition takes.
  void end(uint32_t nowMs, uint16_t transitionMs) {
    if (to_ != FULL || held_) move(FULL, transitionMs, nowMs);
  }

  // The node is being switched off: keep the level until the light is out.
  // Rising while the light goes down would show as a flicker.
  void endWhenOff(uint32_t nowMs, uint16_t transitionMs) {
    if (level(nowMs) == FULL) { end(nowMs, 0); return; }
    move(FULL, transitionMs, nowMs);
    held_ = moving_;
  }

  // 0 = dark, FULL = undimmed
  uint8_t level(uint32_t nowMs) {
    if (!moving_) return to_;
    const uint32_t t = nowMs - startMs_;
    if (t >= durationMs_) {
      moving_ = held_ = false;
      return to_;
    }
    if (held_) return from_;
    return (uint8_t)((int32_t)from_ + ((int32_t)to_ - from_) * (int32_t)t / (int32_t)durationMs_);
  }

  void service(uint32_t nowMs) {
    level(nowMs);
    if (idValid_ && nowMs - idAtMs_ >= ID_VALID_MS) idValid_ = false;
  }

  bool dimmed(uint32_t nowMs) { return level(nowMs) != FULL || to_ != FULL; }

private:
  void move(uint8_t to, uint16_t durationMs, uint32_t nowMs) {
    from_       = level(nowMs);
    to_         = to;
    startMs_    = nowMs;
    durationMs_ = durationMs;
    moving_     = from_ != to_ && durationMs != 0;
    held_       = false;
  }

  uint8_t  from_ = FULL, to_ = FULL;
  uint32_t startMs_    = 0;
  uint16_t durationMs_ = 0;
  bool     moving_ = false;
  bool     held_   = false;  // stays at from_ and jumps to to_ at the end
  bool     idValid_ = false;
  uint8_t  id_      = 0;
  uint32_t idAtMs_  = 0;
};

}  // namespace RaceLinkFade
