// The 3.7" start block panel, driven by the real GxEPD2 driver. What arrives at
// the panel is read along: every picture has to be a full one.
#define RACELINK_EPAPER
#define WLED_RELEASE_NAME "TEST"
#include <string>
#include <vector>
#include "../../racelink_epaper.cpp"

enum { SCK_PIN = 13, MOSI_PIN = 12, CS_PIN = 14, DC_PIN = 15, RST_PIN = 16, BUSY_PIN = 17 };
static const size_t PICTURE = 240 * 416 / 8;

uint32_t g_now = 1000;
SerialStub Serial;
SPIClass SPI;
void (*g_worker)(void*) = nullptr;

// ---- the panel ----
struct Refresh { bool forced; size_t previous, current; bool window; std::vector<uint8_t> picture; };
static std::vector<Refresh> refreshes;
static std::vector<uint8_t> previousMem, currentMem;
static bool forcedTemperature = false, window = false, dataLine = true, asleep = false, usedAsleep = false;
static uint8_t command = 0;

void digitalWrite(int pin, int value) {
  if (pin == DC_PIN) dataLine = value;
  if (pin == RST_PIN && value == LOW) {  // after a reset nothing in the memory counts
    previousMem.clear(); currentMem.clear(); forcedTemperature = window = asleep = false;
  }
}
int digitalRead(int) { return HIGH; }  // never busy

void panelByte(uint8_t v) {
  if (dataLine) {
    if (command == 0x10) previousMem.push_back(v);
    if (command == 0x13) currentMem.push_back(v);
    return;
  }
  if (asleep) usedAsleep = true;
  command = v;
  if (v == 0x10) previousMem.clear();
  if (v == 0x13) currentMem.clear();
  if (v == 0xE5) forcedTemperature = true;
  if (v == 0x00) forcedTemperature = false;
  if (v == 0x91) window = true;
  if (v == 0x92) window = false;
  if (v == 0x07) asleep = true;
  if (v == 0x12) refreshes.push_back({forcedTemperature, previousMem.size(), currentMem.size(), window, currentMem});
}

// ---- the test ----
static int errors = 0;
static void check(bool ok, const std::string& what) { if (!ok) { errors++; printf("FAILED: %s\n", what.c_str()); } }
static void runWorker() { try { g_worker(nullptr); } catch (Idle&) {} }

int main() {
  epaperInit(MOSI_PIN, SCK_PIN, -1, CS_PIN, DC_PIN, RST_PIN, BUSY_PIN);
  runWorker();
  check(refreshes.size() == 1, "one picture after the start");

  const char* names[] = {"ANNA", "BEN", "CLEO", "DAN", "EVE", "FINN", "GINA"};
  for (size_t i = 0; i < 7; i++) {
    g_now += 11000;
    setPilotSlotData(names[i], "R1", 1);
    g_now += 2000;
    service_epaper();
    runWorker();
    check(refreshes.size() == i + 2, std::string("one picture for ") + names[i]);
  }

  for (size_t i = 0; i < refreshes.size(); i++) {
    const Refresh& r = refreshes[i];
    const std::string n = "picture " + std::to_string(i) + ": ";
    check(!r.forced, n + "the controller picks the waveform by its own temperature");
    check(!r.window, n + "the whole screen, not a part");
    check(r.previous == PICTURE, n + "previous picture written, " + std::to_string(r.previous) + " bytes");
    check(r.current == PICTURE, n + "current picture written, " + std::to_string(r.current) + " bytes");
    if (i) check(r.picture != refreshes[i - 1].picture, n + "differs from the one before");
  }
  check(asleep, "the panel sleeps at the end");
  check(!usedAsleep, "no command to the sleeping panel");
  printf("%zu pictures, %d errors\n", refreshes.size(), errors);
  return errors ? 1 : 0;
}
