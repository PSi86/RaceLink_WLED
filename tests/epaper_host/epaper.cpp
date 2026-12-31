// The display of a start block, driven by the real GxEPD2 drivers. A simulated
// panel reads along what arrives and drives the BUSY line.
//
//   epaper <what is set> <what is connected> <scenario>
#define RACELINK_EPAPER
#define WLED_RELEASE_NAME "TEST"
#include <cstdlib>
#include <string>
#include <vector>
#include "../../racelink_epaper.cpp"

enum { SCK_PIN = 13, MOSI_PIN = 12, CS_PIN = 14, DC_PIN = 15, RST_PIN = 16, BUSY_PIN = 17 };

uint32_t g_now = 1000;
SerialStub Serial;
SPIClass SPI;
void (*g_worker)(void*) = nullptr;

// ---- memory: the picture is the only large block ----
static size_t largestBlock = 0;
static bool noMemory = false;
void* operator new(size_t size, const std::nothrow_t&) noexcept {
  if (size > largestBlock) largestBlock = size;
  return noMemory ? nullptr : malloc(size);
}

// ---- the panel ----
enum Panel { NONE, P37, P29 };
struct Refresh { bool full; size_t previous, current; bool window; std::vector<uint8_t> picture; };
static Panel panel = NONE;
static std::vector<Refresh> refreshes;
static std::vector<uint8_t> previousMem, currentMem;
static bool forcedTemperature = false, window = false, dataLine = true, asleep = false, usedAsleep = false;
static uint8_t command = 0, update = 0;
static int busyMode = INPUT;
static uint32_t busyUntil = 0;
static size_t bytes = 0, resets = 0;

void pinMode(int pin, int mode) { if (pin == BUSY_PIN) busyMode = mode; }

void digitalWrite(int pin, int value) {
  if (pin == DC_PIN) dataLine = value;
  if (pin == RST_PIN && value == LOW) {  // after a reset nothing in the memory counts
    previousMem.clear(); currentMem.clear(); forcedTemperature = window = asleep = false;
    resets++;
    busyUntil = g_now + 150;
  }
}

int digitalRead(int pin) {
  if (pin != BUSY_PIN) return HIGH;
  if (panel == NONE) return busyMode == INPUT_PULLUP ? HIGH : LOW;
  const bool busy = g_now < busyUntil;
  return (panel == P37) != busy ? HIGH : LOW;  // the 3.7" one rests high, the 2.9" one low
}

static void picture(bool full) { refreshes.push_back({full, previousMem.size(), currentMem.size(), window, currentMem}); }

static void to37(uint8_t v) {
  if (dataLine) {
    if (command == 0x10) previousMem.push_back(v);
    if (command == 0x13) currentMem.push_back(v);
    return;
  }
  if (v == 0x10) previousMem.clear();
  if (v == 0x13) currentMem.clear();
  if (v == 0xE5) forcedTemperature = true;
  if (v == 0x00) forcedTemperature = false;
  if (v == 0x91) window = true;
  if (v == 0x92) window = false;
  if (v == 0x07) asleep = true;
  if (v == 0x12) picture(!forcedTemperature);
}

static void to29(uint8_t v) {
  if (dataLine) {
    if (command == 0x26) previousMem.push_back(v);
    if (command == 0x24) currentMem.push_back(v);
    if (command == 0x22) update = v;
    return;
  }
  if (v == 0x26) previousMem.clear();
  if (v == 0x24) currentMem.clear();
  if (v == 0x32) forcedTemperature = true;  // a waveform of the driver
  if (v == 0x10) asleep = true;
  if (v == 0x20 && (update == 0xF7 || update == 0xCC)) picture(update == 0xF7 && !forcedTemperature);
}

void panelByte(uint8_t v) {
  bytes++;
  if (panel == NONE) return;
  if (!dataLine && asleep) usedAsleep = true;
  if (panel == P37) to37(v); else to29(v);
  if (!dataLine) command = v;
}

// ---- the test ----
static int errors = 0;
static void check(bool ok, const std::string& what) { if (!ok) { errors++; printf("FAILED: %s\n", what.c_str()); } }
static void runWorker() { try { g_worker(nullptr); } catch (Idle&) {} }
static void later(uint32_t ms) { g_now += ms; service_epaper(); runWorker(); }
static void day() { for (int i = 0; i < 24 * 60; i++) later(60000); }

static RaceLinkStartblock::Display setting;
static bool begin() {
  return epaperInit(setting, MOSI_PIN, SCK_PIN, -1, CS_PIN, DC_PIN, RST_PIN, BUSY_PIN);
}

static void pictures(size_t size) {
  check(begin(), "started");
  runWorker();
  check(refreshes.size() == 1, "one picture after the start");

  const char* names[] = {"ANNA", "BEN", "CLEO", "DAN", "EVE", "FINN", "GINA"};
  for (size_t i = 0; i < 7; i++) {
    g_now += 11000;
    setPilotSlotData(names[i], "R1", 1);
    later(2000);
    check(refreshes.size() == i + 2, std::string("one picture for ") + names[i]);
  }

  for (size_t i = 0; i < refreshes.size(); i++) {
    const Refresh& r = refreshes[i];
    const std::string n = "picture " + std::to_string(i) + ": ";
    check(r.full, n + "the controller picks the waveform by its own temperature");
    check(!r.window, n + "the whole screen, not a part");
    check(r.previous == size, n + "previous picture written, " + std::to_string(r.previous) + " bytes");
    check(r.current == size, n + "current picture written, " + std::to_string(r.current) + " bytes");
    if (i) check(r.picture != refreshes[i - 1].picture, n + "differs from the one before");
  }
  check(asleep, "the panel sleeps at the end");
  check(!usedAsleep, "no command to the sleeping panel");

  const size_t before = refreshes.size();
  const size_t sent = bytes, wokenUp = resets;
  day();
  check(refreshes.size() == before && bytes == sent && resets == wokenUp, "nothing new, so the panel is left alone");
  setPilotSlotData("GINA", "R1", 1);
  later(2000);
  check(refreshes.size() == before + 1, "what the host sends is drawn, also if it is the same");
}

// A panel with partial refreshes, as on the Heltec Wireless Paper.
static void cleanUp() {
  begin();
  runWorker();
  g_now += 11000;
  setPilotSlotData("ANNA", "R1", 1);
  later(2000);
  check(refreshes.size() == 2, "the pilot");
  later(350000);
  check(refreshes.size() == 2, "not yet");
  later(20000);
  check(refreshes.size() == 3, "once more in full");
  day();
  check(refreshes.size() == 3, "and then no more");
}

// No panel is there when the node starts. It cannot know, and shows the next pilot on
// the one that is connected later.
static void connectedLater(Panel later_) {
  check(begin(), "started");
  runWorker();
  g_now += 11000;
  setPilotSlotData("ANNA", "R1", 1);
  later(2000);
  check(refreshes.empty(), "nobody there to show it");
  panel = later_;
  g_now += 11000;
  setPilotSlotData("BEN", "R1", 1);
  later(2000);
  check(refreshes.size() == 1 && refreshes[0].full, "the next pilot is on the panel");
}

// The number of slots is known before the display starts, from the saved settings.
static void slots() {
  setDisplayLayout(2);
  check(begin(), "started");
  runWorker();
  g_now += 11000;
  check(setPilotSlotData("ANNA", "R1", 1), "the first pilot is taken");
  later(2000);
  g_now += 11000;
  check(setPilotSlotData("BEN", "R3", 2), "the second pilot is taken");
  later(2000);
  check(refreshes.size() == 3 && refreshes[1].picture != refreshes[2].picture, "and is on the panel");
  check(!setPilotSlotData("CLEO", "R5", 3), "there is no third slot");

  setDisplayLayout(1);
  check(!setPilotSlotData("BEN", "R3", 2), "one slot after the change");
  setDisplayLayout(3);
  check(setPilotSlotData("CLEO", "R5", 3), "three slots after the change");
}

// The function is off.
static void off() {
  setDisplayLayout(4);
  check(!setPilotSlotData("ANNA", "R1", 1), "no data taken");
  service_epaper();
  check(!g_worker, "no task");
  check(largestBlock == 0, "no memory for a picture");
  check(bytes == 0 && resets == 0, "no pin touched");
}

static void memory() {
  noMemory = true;
  check(!begin(), "not started without memory");
  check(largestBlock > 4000, "it was asked for");
  check(!g_worker, "no task");
  service_epaper();
}

int main(int argc, char** argv) {
  if (argc != 4) return 2;
  const std::string scenario = argv[3];
  setting = (RaceLinkStartblock::Display)atoi(argv[1]);
  panel = (Panel)atoi(argv[2]);
  if (scenario == "pictures") pictures(setting == RaceLinkStartblock::DISPLAY_EPAPER_29 ? 128 * 296 / 8 : 240 * 416 / 8);
  else if (scenario == "later") connectedLater(setting == RaceLinkStartblock::DISPLAY_EPAPER_29 ? P29 : P37);
  else if (scenario == "clean up") cleanUp();
  else if (scenario == "slots") slots();
  else if (scenario == "off") off();
  else if (scenario == "memory") memory();
  else return 2;
  printf("%zu pictures, %d errors\n", refreshes.size(), errors);
  return errors ? 1 : 0;
}
