#pragma once
// RaceLink track effects -- soft overlays in a pilot's colour, played on a
// range of groups while pilots fly.
//
// Wire format: OPC_SEAT_COLORS and OPC_TRACK_FX (racelink_proto.h). The host
// decides who, where, how strong and how long; a node only checks whether its
// group lies in the range. The effect ends by itself, so a lost packet costs
// one effect and never leaves a gate in a wrong state.
//
// Design rule: pilots must not be disturbed in flight. The tint is mixed into
// the running effect instead of replacing it, and this file enforces the
// smoothness whatever the host sends:
//   * minimum fade times, so a short duration cannot become a flash;
//   * a new tint starts from the current strength and colour, so several
//     pilots in quick succession glide into each other instead of flickering.
// The status indicators (racelink_indicators.h) follow the opposite rule --
// they are strobes because an operator must not miss them -- and take
// precedence over a tint.
//
// Header is WLED-neutral (stdint and the wire format only) and is tested on
// the host by tests/test_track_fx.py.

#include <stdint.h>
#include <string.h>

#include "racelink_proto.h"

namespace RaceLinkTrackFx {

static const uint8_t  MAX_SEATS     = RaceLinkProto::TRACK_FX_MAX_SEATS;
static const uint32_t NEUTRAL_COLOR = 0xFFFFFFu;  // seat whose colour this node does not know

// Fade in is a quarter and fade out half of the duration, within these limits.
static const uint16_t FADE_IN_MIN_MS  = 300;
static const uint16_t FADE_IN_MAX_MS  = 1000;
static const uint16_t FADE_OUT_MIN_MS = 500;
static const uint16_t FADE_OUT_MAX_MS = 2000;

// The pilots' colours, received before a race. RAM only.
class SeatColorTable {
public:
  // Body of an OPC_SEAT_COLORS packet. False if it is malformed; the table is
  // unchanged then.
  bool apply(const uint8_t* body, uint8_t len) {
    using namespace RaceLinkProto;
    P_SeatColorsHead h;
    if (len < sizeof(h)) return false;
    memcpy(&h, body, sizeof(h));
    if (h.table > 0x0F) return false;
    if (h.count == 0 || h.count > SEAT_COLORS_PER_PACKET) return false;
    if ((unsigned)h.first + h.count > MAX_SEATS) return false;
    if (len != sizeof(h) + 3u * h.count) return false;

    if (h.table != number_) {
      number_ = h.table;
      known_  = 0;
    }
    const uint8_t* c = body + sizeof(h);
    for (uint8_t i = 0; i < h.count; ++i, c += 3) {
      const uint8_t seat = (uint8_t)(h.first + i);
      rgb_[seat] = ((uint32_t)c[0] << 16) | ((uint32_t)c[1] << 8) | c[2];
      known_ |= (uint16_t)(1u << seat);
    }
    return true;
  }

  // Colour of a seat in the table the host means. Neutral if this node holds
  // another table or missed the packet with this seat.
  uint32_t colorFor(uint8_t seat, uint8_t table) const {
    if (table != number_ || seat >= MAX_SEATS || !(known_ & (1u << seat))) return NEUTRAL_COLOR;
    return rgb_[seat];
  }

  uint8_t number() const { return number_; }
  uint8_t knownCount() const {
    uint8_t n = 0;
    for (uint16_t k = known_; k; k &= (uint16_t)(k - 1)) ++n;
    return n;
  }

private:
  uint8_t  number_ = 0xFF;  // no table yet; never equal to a 4-bit number
  uint16_t known_  = 0;     // bit per seat
  uint32_t rgb_[MAX_SEATS] = {};
};

// Both ends included. from > to wraps past 254 back to 1 (across start/finish).
inline bool groupInRange(uint8_t group, uint8_t from, uint8_t to) {
  auto valid = [](uint8_t g) { return g >= 1 && g <= 254; };
  if (!valid(group) || !valid(from) || !valid(to)) return false;
  return from <= to ? (group >= from && group <= to) : (group >= from || group <= to);
}

// What the overlay paints now: mix `level`/255 of `rgb` into every pixel.
struct Tint {
  uint32_t rgb;
  uint8_t  level;
  explicit Tint(uint32_t rgb_ = 0, uint8_t level_ = 0) : rgb(rgb_), level(level_) {}
};

// smoothstep, 0..255 -> 0..255
inline uint8_t ease(uint8_t x) {
  return (uint8_t)(((uint32_t)x * x * (765u - 2u * x)) / 65025u);
}

inline uint8_t mix8(uint8_t a, uint8_t b, uint8_t x) {
  return (uint8_t)((a * (255u - x) + b * (uint32_t)x + 127u) / 255u);
}

inline uint32_t mixRgb(uint32_t a, uint32_t b, uint8_t x) {
  return ((uint32_t)mix8((uint8_t)(a >> 16), (uint8_t)(b >> 16), x) << 16)
       | ((uint32_t)mix8((uint8_t)(a >> 8), (uint8_t)(b >> 8), x) << 8)
       | mix8((uint8_t)a, (uint8_t)b, x);
}

// Receives OPC_TRACK_FX and yields the tint for any moment. Call active() at
// least once per loop, also while nothing is drawn: it notes the end of a tint,
// which must not come back when millis() has gone round once.
class Player {
public:
  SeatColorTable colors;

  // True if the packet starts a tint on a node of this group.
  bool onTrackFx(const RaceLinkProto::P_TrackFx& p, uint8_t myGroup, uint32_t nowMs) {
    if (p.style != RaceLinkProto::TRACK_FX_TINT || p.level == 0) return false;
    if (!groupInRange(myGroup, p.fromGroup, p.toGroup)) return false;

    const uint8_t  seat = p.seat & 0x0F;
    const uint16_t bit  = (uint16_t)(1u << seat);
    if ((tagSeen_ & bit) && lastTag_[seat] == p.tag) return false;
    tagSeen_ |= bit;
    lastTag_[seat] = p.tag;

    const Tint     current = tint(nowMs);
    const uint32_t color   = colors.colorFor(seat, (uint8_t)(p.seat >> 4));
    const uint32_t total   = (uint32_t)p.dur50ms * 50u;
    from_   = current.level ? current : Tint(color, 0);
    to_     = Tint(color, p.level);
    inMs_   = clamp(total / 4u, FADE_IN_MIN_MS, FADE_IN_MAX_MS);
    outMs_  = clamp(total / 2u, FADE_OUT_MIN_MS, FADE_OUT_MAX_MS);
    holdMs_ = (uint16_t)(total > (uint32_t)inMs_ + outMs_ ? total - inMs_ - outMs_ : 0);
    startMs_ = nowMs;
    active_  = true;
    ++played_;
    return true;
  }

  // A new scene takes over: fade out now, as fast as the rule allows.
  void release(uint32_t nowMs) {
    if (!active(nowMs)) return;
    const uint32_t left = (uint32_t)inMs_ + holdMs_ + outMs_ - (nowMs - startMs_);
    if (left <= FADE_OUT_MIN_MS) return;  // already fading; restarting would only prolong it
    from_ = to_ = tint(nowMs);
    inMs_ = holdMs_ = 0;
    outMs_   = FADE_OUT_MIN_MS;
    startMs_ = nowMs;
  }

  bool active(uint32_t nowMs) {
    if (active_ && nowMs - startMs_ >= (uint32_t)inMs_ + holdMs_ + outMs_) active_ = false;
    return active_;
  }

  Tint tint(uint32_t nowMs) {
    if (!active(nowMs)) return Tint();
    uint32_t t = nowMs - startMs_;
    if (t < inMs_) {
      const uint8_t x = ease((uint8_t)(t * 255u / inMs_));
      return Tint(mixRgb(from_.rgb, to_.rgb, x), mix8(from_.level, to_.level, x));
    }
    t -= inMs_;
    if (t < holdMs_) return to_;
    t -= holdMs_;
    return Tint(to_.rgb, mix8(to_.level, 0, ease((uint8_t)(t * 255u / outMs_))));
  }

  uint32_t played() const { return played_; }

private:
  static uint16_t clamp(uint32_t v, uint16_t lo, uint16_t hi) {
    return (uint16_t)(v < lo ? lo : v > hi ? hi : v);
  }

  bool     active_  = false;
  uint32_t startMs_ = 0;
  uint16_t inMs_ = 0, holdMs_ = 0, outMs_ = 0;
  Tint     from_, to_;
  uint16_t tagSeen_ = 0;  // bit per seat: lastTag_ is valid
  uint8_t  lastTag_[MAX_SEATS] = {};
  uint32_t played_ = 0;
};

}  // namespace RaceLinkTrackFx
