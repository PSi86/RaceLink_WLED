#pragma once
#include <stdint.h>
#include <Preferences.h>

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
// No WLED dependency, so tests/test_startblock.py can run it.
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

// The display that is set.
//
// It belongs to the device and not to its cfg.json: the host can put the file of one
// node on many others, and a factory reset of WLED deletes it. Up to 1.0 a start block
// had a firmware of its own and stayed one through both. So the node keeps the display
// in NVS, which neither of them touches, like the radio channel. cfg.json shows it, and
// is asked only by a node that has nothing in NVS yet.
class Setting {
public:
  operator Display() const { return display; }

  // cfg.json was read, at the start or because somebody saved the settings page.
  // True if the node has to restart for it.
  bool read(int saved, bool hadSlots) {
    if (loaded) return known(saved) && set((Display)saved);  // a file without the setting changes nothing
    display = fromConfig(saved, hadSlots);
    return false;
  }

  // In setup(), after cfg.json. True if cfg.json says something else and has to be written.
  bool load() {
    const Display file = display;
    int stored = -1;
    Preferences prefs;
    if (prefs.begin(NAMESPACE, /*readOnly=*/true)) {
      if (prefs.isKey(KEY)) stored = prefs.getUChar(KEY);
      prefs.end();
    }
    if (known(stored)) display = (Display)stored; else store();
    loaded = true;
    return display != file;
  }

  // Counts from the next start on. True if it is another one than before.
  bool set(Display wanted) {
    if (wanted == display) return false;
    display = wanted;
    store();
    return true;
  }

private:
  static constexpr const char* NAMESPACE = "rl_startblock";  // 15 characters at most
  static constexpr const char* KEY = "display";
  Display display = DISPLAY_OFF;
  bool loaded = false;

  void store() {
    Preferences prefs;
    if (!prefs.begin(NAMESPACE, /*readOnly=*/false)) return;
    prefs.putUChar(KEY, display);
    prefs.end();
  }
};

inline const char* name(Display display) {
  switch (display) {
    case DISPLAY_EPAPER_37: return "e-paper 3.7\"";
    case DISPLAY_EPAPER_29: return "e-paper 2.9\"";
    case DISPLAY_BUILT_IN:  return "built-in display";
    default:                return "off";
  }
}

}  // namespace RaceLinkStartblock
