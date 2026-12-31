#pragma once
#include <stdint.h>

// What makes a node a start block: it shows the pilots of a heat on a display.
//
// This is a function of the firmware, not a device type. It is switched on by
// saying which display is connected, so a start block without a display cannot be
// set. The setting takes effect with the next start. While it is off, nothing of
// the display code runs and no memory is taken for a picture.
//
// The node tells the host with every status whether the function is on and whether
// the display works (RACELINK_CFG_STARTBLOCK*, racelink_wled.h). So every host
// knows a start block, also one that has never seen it before.
//
// The Heltec Wireless Paper (device type 51) has its display built in and is always
// a start block. Its firmware has RACELINK_STARTBLOCK_FIXED.
//
// No WLED or Arduino dependency, so tests/test_startblock.py can run it.
namespace RaceLinkStartblock {

// The numbers are in cfg.json, in OPC_CONFIG option 0x8E and in the host. Never
// use one again for something else.
enum Display : uint8_t {
  DISPLAY_OFF = 0,
  DISPLAY_EPAPER_37 = 1,  // 3.7" 240x416, GDEY037T03
  DISPLAY_EPAPER_29 = 2,  // 2.9" 128x296, DEPG0290BS
  DISPLAY_COUNT,
  DISPLAY_BUILT_IN = 255  // soldered to the board, not a setting
};

inline bool known(int display) { return display >= 0 && display < DISPLAY_COUNT; }

// What to go by after reading cfg.json. saved: the setting, -1 without one.
// hadSlots: the file has the number of slots.
//
// Firmware before 1.1.0 had start blocks as a device type of its own (50), always
// with the 3.7" display. Only that one has saved slots without this setting: it
// stays a start block when it gets this firmware.
inline Display fromConfig(int saved, bool hadSlots) {
  if (known(saved)) return (Display)saved;
  return saved < 0 && hadSlots ? DISPLAY_EPAPER_37 : DISPLAY_OFF;
}

inline const char* name(Display display) {
  switch (display) {
    case DISPLAY_EPAPER_37: return "e-paper 3.7\"";
    case DISPLAY_EPAPER_29: return "e-paper 2.9\"";
    case DISPLAY_BUILT_IN:  return "built-in display";
    default:                return "off";
  }
}

}  // namespace RaceLinkStartblock
