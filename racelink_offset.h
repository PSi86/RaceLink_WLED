#pragma once
// RaceLink offset mode -- how far this node stays behind the others, for
// effects that run through the groups one after the other.
//
// A node has one setting. Only OPC_OFFSET changes it, and the new one counts
// from that moment. Nothing visible changes with it: every colour takes its
// offset from here when it arrives and keeps it, whether it is shown at once or
// waits for a SYNC (OPC_CONTROL with ARM_ON_SYNC). So several colours with
// different offsets, or with none, can lie ready on different nodes and start
// with the same SYNC.
//
// A colour without the flag OFFSET_MODE is always taken and has no offset. One
// with the flag is taken only by a node that has a setting: a single broadcast
// reaches exactly the nodes of an offset group.
//
// Header is WLED-neutral and is tested on the host by tests/test_offset.py. The
// formula has a twin in the host: racelink/domain/offset_formula.py.

#include <stdint.h>

#include "racelink_proto.h"

namespace RaceLinkOffset {

class Setting {
public:
  // OPC_OFFSET. False if the message is for another group, malformed, or has a
  // mode this firmware does not know. The setting stays as it is then.
  bool set(const uint8_t* body, uint8_t bodyLen, uint8_t ownGroup) {
    using namespace RaceLinkProto;
    if (bodyLen < 2 || (body[0] != 255 && body[0] != ownGroup)) return false;
    const uint8_t* p = body + 2;
    Setting s;
    s.mode_ = body[1];
    switch (s.mode_) {
      case OFFSET_MODE_NONE:
        if (bodyLen != 2) return false;
        break;
      case OFFSET_MODE_EXPLICIT:
        if (bodyLen != 4) return false;
        s.explicitMs_ = (uint16_t)(p[0] | (p[1] << 8));
        break;
      case OFFSET_MODE_LINEAR:
      case OFFSET_MODE_VSHAPE:
      case OFFSET_MODE_MODULO:
        if (bodyLen != (s.mode_ == OFFSET_MODE_LINEAR ? 6 : 7)) return false;
        s.baseMs_ = (int16_t)(uint16_t)(p[0] | (p[1] << 8));
        s.stepMs_ = (int16_t)(uint16_t)(p[2] | (p[3] << 8));
        if (s.mode_ == OFFSET_MODE_VSHAPE) s.center_ = p[4];
        if (s.mode_ == OFFSET_MODE_MODULO) s.cycle_ = p[4] ? p[4] : 1;
        break;
      default:
        return false;
    }
    *this = s;
    return true;
  }

  // The node belongs to another group now, whose offset it does not know.
  void clear() { *this = Setting(); }

  // Is a colour for this node? ``withOffset``: it has the flag OFFSET_MODE.
  bool takes(bool withOffset) const { return !withOffset || mode_ != RaceLinkProto::OFFSET_MODE_NONE; }

  // The offset a colour gets that arrives now, 0..65535 ms.
  uint16_t offsetMs(bool withOffset, uint8_t ownGroup) const {
    using namespace RaceLinkProto;
    if (!withOffset) return 0;
    const int32_t group = ownGroup;
    int32_t ms = 0;
    switch (mode_) {
      case OFFSET_MODE_EXPLICIT: ms = explicitMs_; break;
      case OFFSET_MODE_LINEAR:   ms = baseMs_ + group * stepMs_; break;
      case OFFSET_MODE_VSHAPE:   ms = baseMs_ + (group < center_ ? center_ - group : group - center_) * stepMs_; break;
      case OFFSET_MODE_MODULO:   ms = baseMs_ + (group % cycle_) * stepMs_; break;
      default: break;
    }
    return ms < 0 ? 0 : ms > 0xFFFF ? 0xFFFF : (uint16_t)ms;
  }

private:
  uint8_t  mode_       = RaceLinkProto::OFFSET_MODE_NONE;
  int16_t  baseMs_     = 0;
  int16_t  stepMs_     = 0;
  uint8_t  center_     = 0;
  uint8_t  cycle_      = 1;
  uint16_t explicitMs_ = 0;
};

} // namespace RaceLinkOffset
