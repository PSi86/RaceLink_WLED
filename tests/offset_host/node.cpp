// A node that only knows colours, offsets, groups and SYNC. Its functions come
// out of racelink_wled.cpp: tests/test_offset.py writes them into the .inc
// files. WLED is replaced by what is needed to see the result.
//
// Commands on stdin, one per line:
//   node <group>   a node that was just switched on, clock of the master at 0
//   rx <hex>       a message arrives: opcode and body
//   wait <ms>      time passes
//   show           answers "<look> <offset>": a look is the number of the
//                  effect, or 1000 + number of the preset; -1 at the start
#include <cstdint>
#include <cstdio>
#include <cstring>

#include <racelink_clock.h>
#include <racelink_offset.h>

#define F(text) text
#define PSTR(text) text
#define DEBUG_PRINTLN(...)
#define DEBUG_PRINTF_P(...)

static uint32_t g_now = 0;
static uint32_t millis() { return g_now; }
static uint8_t bri = 0;
enum { CALL_MODE_NO_NOTIFY, RACELINK_SYNC_HARD_RESYNC_MS = 200, RACELINK_SYNC_MAX_STEP_MS = 15 };
namespace RaceLinkIndicators { enum { IND_PAIR_CONFIRMED }; }

struct Segment { void markForReset() {} };
static struct {
  uint32_t timebase = 0;
  unsigned getSegmentsNum() { return 1; }
  Segment getSegment(unsigned) { return Segment(); }
} strip;

#include "types.inc"     // AdvancedFields, DeviceState, GateCfgFlags

class UsermodRaceLink {
public:
  int look = -1;
  DeviceState current{};
  RaceLinkClock::EffectClock effectClock{RACELINK_SYNC_HARD_RESYNC_MS, RACELINK_SYNC_MAX_STEP_MS};
  uint32_t lastSyncLocalMs = 0;
  uint8_t debugCounter = 0;
  struct { bool active = false; } headless;
  struct { void release(uint32_t) {} } trackFx;
#include "members.inc"   // pending ... offsetSetting
#include "methods.inc"   // declarations of the functions in functions.inc

  void applyAdvancedFields(uint8_t, const AdvancedFields& f) {
    if (f.fieldMask & RaceLinkProto::RL_CTRL_F_MODE) look = f.mode;
  }
  void applyPreset(uint8_t id, int) { look = 1000 + id; }
  void handlePacket(const uint8_t* buf, uint8_t len);

private:
  void cancelIndicator() {}
  void endDimming() {}
  void refreshFieldsFromSegment() {}
  void stateUpdated(int) {}
  void mergeFieldsIntoSnapshot(const AdvancedFields&) {}
  void exitHeadlessMode() {}
  void learnMasterFromSender(const uint8_t*, bool) {}
  void applyLocalIndicator(int, int) {}
  void sendAckTo(const uint8_t*, uint8_t, int) {}
};

#include "functions.inc"

void UsermodRaceLink::handlePacket(const uint8_t* buf, uint8_t len) {
  using namespace RaceLinkProto;
  const Header7& h = *reinterpret_cast<const Header7*>(buf);
  const uint8_t bodyLen = (uint8_t)(len - sizeof(Header7));
  auto groupMatch = [&](uint8_t inGroup) { return inGroup == current.groupId || inGroup == 255; };
  bool acted = false;
  switch (h.type & 0x7F) {
#include "cases.inc"     // OPC_SET_GROUP, OPC_PRESET, OPC_CONTROL, OPC_SYNC, OPC_OFFSET
    default: break;
  }
  (void)acted;
}

int main() {
  UsermodRaceLink node;
  char word[16], text[128];
  while (std::scanf("%15s", word) == 1) {
    if (!std::strcmp(word, "show")) {
      std::printf("%d %d\n", node.look, (int)node.effectClock.offset());
      continue;
    }
    if (std::scanf("%127s", text) != 1) return 2;
    unsigned number = 0;
    std::sscanf(text, "%u", &number);
    if (!std::strcmp(word, "node")) {
      g_now = 0;
      strip.timebase = 0;
      node = UsermodRaceLink();
      node.current.groupId = (uint8_t)number;
    } else if (!std::strcmp(word, "wait")) {
      while (number--) { ++g_now; node.serviceDeferredApply(); }
    } else if (!std::strcmp(word, "rx")) {
      uint8_t buf[64] = {0};
      uint8_t n = 6;
      for (const char* p = text; *p && n < sizeof(buf); p += 2) {
        unsigned value = 0;
        std::sscanf(p, "%2x", &value);
        buf[n++] = (uint8_t)value;
      }
      node.handlePacket(buf, n);
    } else {
      return 2;
    }
  }
  return 0;
}
