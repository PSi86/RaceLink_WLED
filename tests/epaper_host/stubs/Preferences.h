#pragma once
// The memory for settings of an ESP32 (NVS), as far as racelink_startblock.h needs it.
#include <stdint.h>
#include <map>
#include <string>

static std::map<std::string, std::map<std::string, uint8_t>> g_nvs;

class Preferences {
  std::string space;
  bool readOnly = true;
public:
  bool begin(const char* name, bool readOnly_ = false) {
    if (std::string(name).size() > 15) return false;       // as the real one
    if (readOnly_ && !g_nvs.count(name)) return false;     // the same
    space = name; readOnly = readOnly_;
    if (!readOnly) g_nvs[space];
    return true;
  }
  void end() { space.clear(); }
  bool isKey(const char* key) { return g_nvs[space].count(key) > 0; }
  uint8_t getUChar(const char* key, uint8_t other = 0) { return isKey(key) ? g_nvs[space][key] : other; }
  size_t putUChar(const char* key, uint8_t value) { if (readOnly) return 0; g_nvs[space][key] = value; return 1; }
};
