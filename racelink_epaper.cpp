#ifdef RACELINK_EPAPER

#include "racelink_epaper.h"
#include "racelink_version.h"
#include <SPI.h>
#include <new>

#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/semphr.h>

// The common base class of all panels: which one it is, is known at runtime only.
#define ENABLE_GxEPD2_GFX 1
#include <GxEPD2_BW.h>

// Fonts (Adafruit GFX fonts)
#include <Fonts/FreeSansBold24pt7b.h>
#include <Fonts/FreeSansBold18pt7b.h>
#include <Fonts/FreeSansBold12pt7b.h>
#include <Fonts/FreeSansBold9pt7b.h>
#include <Fonts/FreeMonoBold9pt7b.h>

// -----------------------------
// Deferred refresh behavior
// -----------------------------
#ifndef RACELINK_EPAPER_MIN_DEFER_MS
  #define RACELINK_EPAPER_MIN_DEFER_MS 1500 // Defer refresh for at least this time to allow multiple updates to come in and be coalesced into a single refresh. Adjust based on your expected update frequency and latency requirements
#endif

#ifndef RACELINK_EPAPER_MAX_DEFER_MS
  #define RACELINK_EPAPER_MAX_DEFER_MS 4000 // If updates keep coming, still perform a refresh after this max deferral
#endif

#ifndef RACELINK_EPAPER_MIN_REFRESH_INTERVAL_MS
  #define RACELINK_EPAPER_MIN_REFRESH_INTERVAL_MS 10000 // Safety: don't full-refresh too frequently.
#endif

// Number of full-screen partial refreshes before a full refresh is enforced.
// 0 = every refresh is a full one. The 3.7" panel needs that, see
// GDEY037T03_NormalWaveform below.
#ifndef RACELINK_EPAPER_PARTIAL_REFRESH_LIMIT
  #if defined(RACELINK_EPAPER_PANEL_E0213A367) || defined(RACELINK_EPAPER_PANEL_FC1)
    #define RACELINK_EPAPER_PARTIAL_REFRESH_LIMIT 5
  #else
    #define RACELINK_EPAPER_PARTIAL_REFRESH_LIMIT 0
  #endif
#endif

// A partial refresh leaves traces of the picture before it. This long after the
// last one the picture is drawn once more in full, then the panel is left alone.
// Without partial refreshes this never happens.
#ifndef RACELINK_EPAPER_CLEAN_UP_MS
  #define RACELINK_EPAPER_CLEAN_UP_MS 360000
#endif

// Hibernate between refreshes (saves power). If you run into wake issues, set to 0.
#ifndef RACELINK_EPAPER_USE_HIBERNATE
  #define RACELINK_EPAPER_USE_HIBERNATE 1
#endif

// -----------------------------
// Async worker tuning
// -----------------------------
// Stack must accommodate Adafruit GFX + GxEPD2 paging buffer access + four embedded fonts.
#ifndef RACELINK_EPAPER_TASK_STACK
  #define RACELINK_EPAPER_TASK_STACK 8192
#endif

// Match Arduino loop priority (1) so the single-core S2 time-slices fairly.
// On dual-core S3 the task is pinned to core 0 and runs in parallel anyway.
#ifndef RACELINK_EPAPER_TASK_PRIORITY
  #define RACELINK_EPAPER_TASK_PRIORITY 1
#endif

// Dedicated SPI bus for ePaper (keep RaceLink on default SPI)
#if defined(HSPI)
static SPIClass epdSPI(HSPI);
#else
static SPIClass epdSPI;
#endif

// A board with a built-in panel names it in its build profile. Heltec ships the
// Wireless Paper with TWO different 2.13" 250x122 panels (the factory firmware
// auto-detects); pick the one matching the board:
//   - RACELINK_EPAPER_PANEL_E0213A367 -> GxEPD2_213_E0213A367 (controller SSD1682).
//   - RACELINK_EPAPER_PANEL_FC1        -> GxEPD2_213_FC1 (Fitipower JD79656,
//     panel LCMEN2R13EFC1).
// The two classes live ONLY in the Meshtastic GxEPD2 fork (pinned by the build
// profile's lib_deps), which does not have the panels below. Their constructors
// take an extra SPIClass&, and their GxEPD2_EPD base predates selectSPI() and
// needs initial=true on the cold init.
//
// All other boards have the panels of RaceLinkStartblock::Display in one firmware.
#if defined(RACELINK_EPAPER_PANEL_E0213A367)
  #define RACELINK_EPAPER_FORK_PANEL GxEPD2_213_E0213A367
#elif defined(RACELINK_EPAPER_PANEL_FC1)
  #define RACELINK_EPAPER_FORK_PANEL GxEPD2_213_FC1
#else
  // The driver of the 3.7" panel (GDEY037T03, controller UC8253) has two fast
  // refreshes, which leave a dirty picture on the start blocks. The partial one
  // only moves pixels that differ from the previous picture in the controller's
  // memory, and nobody writes that one again after the deep sleep between two
  // pictures. Both force a fixed temperature to get a shorter waveform.
  // The library switches them by constants in its header. Editing those does not
  // last: PlatformIO loads the library anew for every new environment, and the
  // release build always does. So the refresh is replaced here: always the whole
  // screen, with the waveform the controller picks by its own sensor. According
  // to the driver that takes about 3 s instead of 1 s.
  class GDEY037T03_NormalWaveform : public GxEPD2_370_GDEY037T03
  {
  public:
    using GxEPD2_370_GDEY037T03::GxEPD2_370_GDEY037T03;
    static const bool hasFastPartialUpdate = false; // read by GxEPD2_BW

    void refresh(bool /*partial_update_mode*/ = false)
    {
      _writeCommand(0x50); // VCOM and data interval: border follows the picture
      _writeData(0x97);
      _writeCommand(0x04); // power on
      _waitWhileBusy("power on", power_on_time);
      _writeCommand(0x12); // display refresh
      _waitWhileBusy("refresh", NORMAL_REFRESH_MS);
      _writeCommand(0x02); // power off
      _waitWhileBusy("power off", power_off_time);
      _power_is_on = false;
      _initial_refresh = false;
    }
    void refresh(int16_t, int16_t, int16_t, int16_t) { refresh(false); }

  private:
    static const uint16_t NORMAL_REFRESH_MS = 3000; // only used if no BUSY pin is wired
  };

  // The driver of the 2.9" panel (DEPG0290BS, controller SSD1680) is used as it is.
  // Its full refresh takes about 4 s with the waveform the controller picks itself.
#endif

// Holds the picture, so it exists only on a node that has been told to show one.
static GxEPD2_GFX* display = nullptr;

template <typename Panel, typename... Bus>
static GxEPD2_GFX* newDisplay(int8_t cs, int8_t dc, int8_t rst, int8_t busy, Bus&... bus)
{
  return new (std::nothrow) GxEPD2_BW<Panel, Panel::HEIGHT>(Panel(cs, dc, rst, busy, bus...));
}

// -----------------------------
// State
// -----------------------------
// Pilot data: written by main (under mutex), snapshotted by worker (under mutex).
static uint8_t g_numPilots = 1;
static char g_nick[8][21];   // max 20 chars + NUL
static char g_label[8][3];   // max 2 chars + NUL

// Cross-thread status flags. `volatile` because the writer and reader live on
// different FreeRTOS tasks (and on S3, different cores).
static volatile bool g_initialized = false; // worker sets after first init+render; main reads in service_epaper
static bool g_hibernated = false;            // worker-only state
static bool g_hasPilotData = false;          // main-thread-only

// Deferred-refresh bookkeeping (main-thread-only).
static bool g_refreshPending = false;
static uint32_t g_lastNewDataMs = 0;
static uint32_t g_firstNewDataMs = 0;

// Refresh timestamps/counters: written by worker after each refresh, read by main in service_epaper.
static volatile uint32_t g_lastRefreshMs = 0;
static volatile uint32_t g_lastFullRefreshMs = 0;
static volatile uint8_t g_partialRefreshCount = 0;

// -----------------------------
// Async worker plumbing
// -----------------------------
static TaskHandle_t      g_epdTaskHandle = nullptr;
static SemaphoreHandle_t g_epdWake       = nullptr; // binary, given by main, taken by worker
static SemaphoreHandle_t g_epdDataMutex  = nullptr; // protects g_nick / g_label / g_numPilots

static volatile bool g_epdReqInit    = false; // request: run SPI begin + display->init + start screen
static volatile bool g_epdReqRefresh = false; // request: re-render with current snapshot
static volatile bool g_epdReqFull    = false; // refresh kind selected by main at dispatch time
static volatile bool g_epdBusy       = false; // worker is currently mid-init or mid-render

// -----------------------------
// Pin assignments (set by epaperInit, read by the worker task)
// -----------------------------
static int8_t g_epdSck  = -1;
static int8_t g_epdMiso = -1;
static int8_t g_epdMosi = -1;
static int8_t g_epdCs   = -1;
static int8_t g_epdDc   = -1;
static int8_t g_epdRst  = -1;
static int8_t g_epdBusy_pin = -1;   // suffix avoids clash with g_epdBusy (busy-flag) above

// -----------------------------
// Helpers
// -----------------------------
static void toUpperAscii(const char* in, char* out, size_t outSize)
{
  if (!out || outSize == 0) return;
  size_t i = 0;
  for (; in && in[i] && (i + 1) < outSize; i++)
  {
    char c = in[i];
    if (c >= 'a' && c <= 'z') c = char(c - 'a' + 'A');
    out[i] = c;
  }
  out[i] = '\0';
}

static void safeCopyTrunc(const char* in, char* out, size_t outSize)
{
  if (!out || outSize == 0) return;
  if (!in) { out[0] = '\0'; return; }
  size_t i = 0;
  for (; in[i] && (i + 1) < outSize; i++) out[i] = in[i];
  out[i] = '\0';
}

static const GFXfont* pickFontFit(const char* txt, uint16_t maxWidth, uint16_t maxHeight)
{
  const GFXfont* fonts[] = {
    &FreeSansBold24pt7b,
    &FreeSansBold18pt7b,
    &FreeSansBold12pt7b,
    &FreeMonoBold9pt7b,
  };

  int16_t tbx, tby;
  uint16_t tbw, tbh;

  for (auto f : fonts)
  {
    display->setFont(f);
    display->getTextBounds(txt, 0, 0, &tbx, &tby, &tbw, &tbh);
    if (tbw <= maxWidth && tbh <= maxHeight) return f;
  }
  return &FreeMonoBold9pt7b;
}

static const GFXfont* pickLabelFont(uint16_t rowHeight)
{
  const GFXfont* fonts[] = {
    &FreeSansBold24pt7b,
    &FreeSansBold18pt7b,
    &FreeSansBold12pt7b,
    &FreeMonoBold9pt7b,
  };

  const char* sample = "WW";
  int16_t tbx, tby;
  uint16_t tbw, tbh;

  for (auto f : fonts)
  {
    display->setFont(f);
    display->getTextBounds(sample, 0, 0, &tbx, &tby, &tbw, &tbh);
    if (tbh + 6 <= rowHeight) return f;
  }
  return &FreeMonoBold9pt7b;
}

static uint16_t computeBarWidth(const GFXfont* labelFont, uint16_t displayW)
{
  display->setFont(labelFont);
  int16_t tbx, tby;
  uint16_t tbw, tbh;
  display->getTextBounds("WW", 0, 0, &tbx, &tby, &tbw, &tbh);

  const uint16_t padX = 6;
  uint16_t barW = tbw + 2 * padX;

  if (barW < 56) barW = 56;
  if (barW > (displayW * 3) / 5) barW = (displayW * 3) / 5;
  return barW;
}

static void drawCenteredText(const char* txt, const GFXfont* font, int16_t areaX, int16_t areaY, uint16_t areaW, uint16_t areaH, uint16_t color)
{
  display->setFont(font);
  display->setTextColor(color);

  int16_t tbx, tby;
  uint16_t tbw, tbh;
  display->getTextBounds(txt, 0, 0, &tbx, &tby, &tbw, &tbh);

  int16_t x = areaX + int16_t((areaW - tbw) / 2) - tbx;
  int16_t y = areaY + int16_t(areaH / 2) - int16_t(tbh / 2) - tby;

  display->setCursor(x, y);
  display->print(txt);
}

// -----------------------------
// Rendering (worker-context only)
// -----------------------------
// Render functions read from caller-supplied snapshot buffers, never the live
// g_nick / g_label / g_numPilots — so updates from the main thread cannot tear
// the picture mid-render.

// The start picture: title, build target and firmware version below each other, with
// a rule between them. The names are of different length and the panels of different
// size, so the fonts are the largest ones with which everything fits. A name goes on
// in the next line only if it is too wide even in the smallest font.
struct StartFonts { const GFXfont* title; const GFXfont* data; };
static const StartFonts START_FONTS[] = {
  { &FreeSansBold18pt7b, &FreeSansBold12pt7b },
  { &FreeSansBold12pt7b, &FreeSansBold12pt7b },
  { &FreeSansBold12pt7b, &FreeSansBold9pt7b },
  { &FreeSansBold9pt7b,  &FreeSansBold9pt7b },
};

// How many letters of the text go into one line. Ends behind "_", "-" or a space if
// not everything fits.
static size_t lineLength(Adafruit_GFX& gfx, const char* text, uint16_t width)
{
  char line[64];
  size_t fits = 1, nice = 0;
  for (size_t n = 1; n < sizeof(line) && text[n - 1]; n++)
  {
    int16_t tbx, tby;
    uint16_t tbw, tbh;
    safeCopyTrunc(text, line, n + 1);
    gfx.getTextBounds(line, 0, 0, &tbx, &tby, &tbw, &tbh);
    if (tbw > width) break;
    fits = n;
    if (!text[n] || strchr("_- ", text[n - 1])) nice = n;
  }
  return nice ? nice : fits;
}

// Draws a text centred from `top` on, in as many lines as it needs, or only counts them.
static uint8_t startField(Adafruit_GFX& gfx, const char* text, const GFXfont* font, int16_t top,
                          uint16_t width, uint16_t* lineHeight, bool draw)
{
  int16_t tbx, tby, ascent;
  uint16_t tbw, tbh;
  gfx.setFont(font);
  gfx.getTextBounds("Ag_", 0, 0, &tbx, &ascent, &tbw, lineHeight);
  *lineHeight += 3;

  uint8_t lines = 0;
  while (*text)
  {
    char line[64];
    const size_t n = lineLength(gfx, text, width);
    if (draw)
    {
      safeCopyTrunc(text, line, n + 1);
      gfx.getTextBounds(line, 0, 0, &tbx, &tby, &tbw, &tbh);
      gfx.setCursor((gfx.width() - (int16_t)tbw) / 2 - tbx, top + lines * *lineHeight - ascent);
      gfx.print(line);
    }
    text += n;
    lines++;
  }
  return lines;
}

static void drawStartPicture(Adafruit_GFX& gfx, const char* release, const char* version)
{
  const uint16_t W = gfx.width();
  const uint16_t H = gfx.height();
  const uint16_t margin = 6, minGap = 6;
  char firmware[48];
  snprintf(firmware, sizeof(firmware), "Firmware %s", version);
  const char* const fields[] = { "RaceLink Startblock", release, firmware };

  gfx.setTextColor(GxEPD_BLACK);
  gfx.setTextWrap(false); // the library would go on at the left edge

  // First without a line break, then with one.
  const StartFonts* fonts = nullptr;
  uint16_t used = 0;
  for (uint8_t pass = 0; pass < 2 && !fonts; pass++)
  {
    for (const StartFonts& one : START_FONTS)
    {
      uint8_t lines = 0;
      used = 0;
      for (uint8_t i = 0; i < 3; i++)
      {
        uint16_t height;
        const uint8_t n = startField(gfx, fields[i], i ? one.data : one.title, 0, W - 2 * margin, &height, false);
        lines += n;
        used += n * height;
      }
      if ((pass || lines == 3) && used + 4 * minGap <= H) { fonts = &one; break; }
    }
  }
  if (!fonts) fonts = &START_FONTS[3];

  const uint16_t gap = H > used ? (H - used) / 4 : 0;
  int16_t y = gap;
  for (uint8_t i = 0; i < 3; i++)
  {
    uint16_t height;
    if (i) gfx.fillRect(margin, y - gap / 2 - 1, W - 2 * margin, 2, GxEPD_BLACK);
    y += startField(gfx, fields[i], i ? fonts->data : fonts->title, y, W - 2 * margin, &height, true) * height + gap;
  }
  gfx.setTextWrap(true);
}

static void renderStartScreen()
{
  display->setRotation(1); // landscape
  display->setFullWindow();
  display->firstPage();
  do
  {
    display->fillScreen(GxEPD_WHITE);

    drawStartPicture(*display, WLED_RELEASE_NAME, RACELINK_VERSION);
  }
  while (display->nextPage());
}

static void renderLayout1(bool fullRefresh, const char* nickUpper, const char* labelUpper)
{
  display->setRotation(1);
  const uint16_t W = display->width();
  const uint16_t H = display->height();

  const GFXfont* labelFont = &FreeSansBold24pt7b;
  {
    int16_t tbx, tby; uint16_t tbw, tbh;
    display->setFont(labelFont);
    display->getTextBounds("WW", 0, 0, &tbx, &tby, &tbw, &tbh);
    if (tbh + 10 > H) labelFont = &FreeSansBold18pt7b;
  }

  const uint16_t barW = computeBarWidth(labelFont, W);
  const uint16_t barX = W - barW;
  const uint16_t leftW = W - barW;

  const uint16_t leftPadX = 5;
  const uint16_t nickMaxW = (leftW > (2 * leftPadX)) ? (leftW - 2 * leftPadX) : leftW;
  const uint16_t nickMaxH = H - 8;

  const GFXfont* nickFont = pickFontFit(nickUpper, nickMaxW, nickMaxH);

  if (fullRefresh) display->setFullWindow();
  else display->setPartialWindow(0, 0, W, H);
  display->firstPage();
  do
  {
    display->fillScreen(GxEPD_WHITE);
    display->fillRect(barX, 0, barW, H, GxEPD_BLACK);

    // nickname
    display->setFont(nickFont);
    display->setTextColor(GxEPD_BLACK);

    int16_t tbx, tby; uint16_t tbw, tbh;
    display->getTextBounds(nickUpper, 0, 0, &tbx, &tby, &tbw, &tbh);

    int16_t nickX = int16_t(leftPadX) - tbx;
    int16_t nickY = int16_t(H / 2) - int16_t(tbh / 2) - tby;

    display->setCursor(nickX, nickY);
    display->print(nickUpper);

    // label
    display->setFont(labelFont);
    display->setTextColor(GxEPD_WHITE);

    display->getTextBounds(labelUpper, 0, 0, &tbx, &tby, &tbw, &tbh);
    int16_t rX = int16_t(barX) + int16_t((barW - tbw) / 2) - tbx;
    int16_t rY = int16_t(H / 2) - int16_t(tbh / 2) - tby;

    display->setCursor(rX, rY);
    display->print(labelUpper);
  }
  while (display->nextPage());
}

static void renderLayoutMulti(bool fullRefresh, uint8_t n, const char nick[8][21], const char lbl[8][3])
{
  display->setRotation(1);
  const uint16_t W = display->width();
  const uint16_t H = display->height();

  if (n < 1) n = 1;
  if (n > 8) n = 8;
  const uint16_t rowH = H / n;

  const GFXfont* labelFont = pickLabelFont(rowH);
  const uint16_t barW = computeBarWidth(labelFont, W);
  const uint16_t barX = W - barW;
  const uint16_t leftW = W - barW;

  const uint16_t leftPadX = 6;
  const uint16_t nickMaxW = (leftW > (2 * leftPadX)) ? (leftW - 2 * leftPadX) : leftW;
  const uint16_t nickMaxH = rowH - 6;

  if (fullRefresh) display->setFullWindow();
  else display->setPartialWindow(0, 0, W, H);
  display->firstPage();
  do
  {
    display->fillScreen(GxEPD_WHITE);

    for (uint8_t i = 0; i < n; i++)
    {
      const uint16_t y0 = uint16_t(i) * rowH;
      if (i > 0) display->drawLine(0, y0, W - 1, y0, GxEPD_BLACK);

      display->fillRect(barX, y0, barW, rowH, GxEPD_BLACK);

      // nickname
      const char* nickUpper = nick[i];
      const GFXfont* nickFont = pickFontFit(nickUpper, nickMaxW, nickMaxH);

      display->setFont(nickFont);
      display->setTextColor(GxEPD_BLACK);

      int16_t tbx, tby; uint16_t tbw, tbh;
      display->getTextBounds(nickUpper, 0, 0, &tbx, &tby, &tbw, &tbh);

      int16_t nickX = int16_t(leftPadX) - tbx;
      int16_t nickY = int16_t(y0 + rowH / 2) - int16_t(tbh / 2) - tby;

      display->setCursor(nickX, nickY);
      display->print(nickUpper);

      // label
      display->setFont(labelFont);
      display->setTextColor(GxEPD_WHITE);

      display->getTextBounds(lbl[i], 0, 0, &tbx, &tby, &tbw, &tbh);
      int16_t rX = int16_t(barX) + int16_t((barW - tbw) / 2) - tbx;
      int16_t rY = int16_t(y0 + rowH / 2) - int16_t(tbh / 2) - tby;

      display->setCursor(rX, rY);
      display->print(lbl[i]);
    }
  }
  while (display->nextPage());
}

static void renderAll(bool fullRefresh, uint8_t n, const char nick[8][21], const char lbl[8][3])
{
  if (n <= 1) renderLayout1(fullRefresh, nick[0], lbl[0]);
  else        renderLayoutMulti(fullRefresh, n, nick, lbl);
}

// Gets the panel ready for a picture. Whether one is connected nobody can tell for
// sure: commands go one way, and other displays, an LED matrix for example, have
// nothing that could answer. The start screen is what shows that it works.
static void wakePanel(bool cold)
{
  if (!cold && !g_hibernated) return;

  #if defined(RACELINK_EPAPER_FORK_PANEL)
    // Cold power-up MUST use initial=true: in GxEPD2, init() only runs the
    // pin setup + hardware _reset() when initial==true. With initial=false
    // the panel is never reset, so its soft-reset BUSY never releases
    // (6 s timeout per op, blank panel). This mirrors Meshtastic's
    // adafruitDisplay->init() (initial defaults to true). After the deep
    // sleep initial=false is enough.
    display->init(115200, /*initial=*/cold, 50, false);
  #else
    display->init(115200, false, 50, false);
  #endif
  g_hibernated = false;
}

static void maybeHibernate()
{
#if RACELINK_EPAPER_USE_HIBERNATE
  display->hibernate();
  g_hibernated = true;
#else
  g_hibernated = false;
#endif
}

static void scheduleDeferredRefresh()
{
  const uint32_t now = millis();
  if (!g_refreshPending) g_firstNewDataMs = now; // first new-data event of the current defer window
  g_lastNewDataMs = now;
  g_refreshPending = true;
}

// -----------------------------
// Worker task
// -----------------------------
// Owns ALL access to the GxEPD2 `display` object. Wakes on g_epdWake, processes
// any pending init or refresh request, then blocks again. The wake-semaphore is
// binary, so multiple gives during a single render coalesce into one extra cycle.
static void epaperTask(void* /*arg*/)
{
  for (;;)
  {
    if (xSemaphoreTake(g_epdWake, portMAX_DELAY) != pdTRUE) continue;

    if (g_epdReqInit)
    {
      g_epdReqInit = false;
      g_epdBusy = true;

      epdSPI.begin(g_epdSck, g_epdMiso, g_epdMosi, g_epdCs);
      #if !defined(RACELINK_EPAPER_FORK_PANEL)
        display->epd2.selectSPI(epdSPI, SPISettings(4000000, MSBFIRST, SPI_MODE0));
      #endif
      wakePanel(/*cold=*/true);
      renderStartScreen();
      maybeHibernate();
      const uint32_t now = millis();
      g_lastRefreshMs = now;
      g_lastFullRefreshMs = now;
      g_partialRefreshCount = 0;

      g_initialized = true; // gate must close only after the panel has shown the boot screen
      g_epdBusy = false;
    }

    if (g_epdReqRefresh)
    {
      g_epdBusy = true; // before the request goes, or the main loop would ask twice
      g_epdReqRefresh = false;
      const bool full = g_epdReqFull;

      // Snapshot pilot data under the mutex so the main thread can keep updating g_nick/g_label freely.
      uint8_t n = 1;
      char nick[8][21];
      char lbl[8][3];
      if (g_epdDataMutex && xSemaphoreTake(g_epdDataMutex, portMAX_DELAY) == pdTRUE)
      {
        n = g_numPilots;
        memcpy(nick, g_nick, sizeof(nick));
        memcpy(lbl,  g_label, sizeof(lbl));
        xSemaphoreGive(g_epdDataMutex);
      }
      else
      {
        // Mutex unavailable (shouldn't happen post-init) — fall back to direct read.
        n = g_numPilots;
        memcpy(nick, g_nick, sizeof(nick));
        memcpy(lbl,  g_label, sizeof(lbl));
      }

      wakePanel(/*cold=*/false);
      renderAll(full, n, nick, lbl);
      maybeHibernate();

      const uint32_t now = millis();
      g_lastRefreshMs = now;
      if (full)
      {
        g_lastFullRefreshMs = now;
        g_partialRefreshCount = 0;
      }
      else if (g_partialRefreshCount < 255)
      {
        g_partialRefreshCount++;
      }

      g_epdBusy = false;
    }
  }
}

// -----------------------------
// Public API (non-blocking)
// -----------------------------
bool epaperInit(RaceLinkStartblock::Display kind, int8_t mosi, int8_t sck, int8_t miso,
                int8_t cs, int8_t dc, int8_t rst, int8_t busy)
{
  if (display) return true;
#if defined(RACELINK_EPAPER_FORK_PANEL)
  (void)kind; // built in, and so not checked either
  display = newDisplay<RACELINK_EPAPER_FORK_PANEL>(cs, dc, rst, busy, epdSPI);
#else
  if (kind == RaceLinkStartblock::DISPLAY_EPAPER_29)
  {
    display = newDisplay<GxEPD2_290_BS>(cs, dc, rst, busy);
  }
  else
  {
    display = newDisplay<GDEY037T03_NormalWaveform>(cs, dc, rst, busy);
  }
#endif
  if (!display) return false;

  // Written once, before the worker starts. Changing a pin restarts the node.
  g_epdSck      = sck;
  g_epdMiso     = miso;
  g_epdMosi     = mosi;
  g_epdCs       = cs;
  g_epdDc       = dc;
  g_epdRst      = rst;
  g_epdBusy_pin = busy;

  // Initialize main-thread state before the worker can observe it.
  for (uint8_t i = 0; i < 8; i++)
  {
    g_nick[i][0]  = '\0';
    g_label[i][0] = '\0';
  }
  g_numPilots = 1;
  g_hasPilotData = false;
  g_refreshPending = false;
  g_lastNewDataMs = 0;
  g_firstNewDataMs = 0;
  g_lastRefreshMs = 0;
  g_lastFullRefreshMs = 0;
  g_partialRefreshCount = 0;
  g_hibernated = false;
  g_initialized = false;
  g_epdBusy = false;

  if (!g_epdDataMutex) g_epdDataMutex = xSemaphoreCreateMutex();
  if (!g_epdWake)      g_epdWake      = xSemaphoreCreateBinary();

  if (g_epdTaskHandle == nullptr)
  {
  #if defined(CONFIG_IDF_TARGET_ESP32S3)
    const BaseType_t coreId = 0;          // S3: pin worker to core 0; Arduino loop owns core 1.
  #else
    const BaseType_t coreId = tskNO_AFFINITY; // S2 (single core) and others.
  #endif
    xTaskCreatePinnedToCore(epaperTask,
                            "epaper",
                            RACELINK_EPAPER_TASK_STACK,
                            nullptr,
                            RACELINK_EPAPER_TASK_PRIORITY,
                            &g_epdTaskHandle,
                            coreId);
  }

  // Tell the worker to do the heavy SPI/init/start-screen work, then return immediately.
  g_epdReqInit = true;
  if (g_epdWake) xSemaphoreGive(g_epdWake);
  return g_epdTaskHandle != nullptr;
}

void setDisplayLayout(uint8_t numPilots)
{
  if (numPilots < 1) numPilots = 1;
  if (numPilots > 8) numPilots = 8;

  if (g_epdDataMutex && xSemaphoreTake(g_epdDataMutex, portMAX_DELAY) == pdTRUE)
  {
    g_numPilots = numPilots;
    for (uint8_t i = numPilots; i < 8; i++)
    {
      g_nick[i][0]  = '\0';
      g_label[i][0] = '\0';
    }
    xSemaphoreGive(g_epdDataMutex);
  }
  else
  {
    g_numPilots = numPilots;
    for (uint8_t i = numPilots; i < 8; i++)
    {
      g_nick[i][0]  = '\0';
      g_label[i][0] = '\0';
    }
  }

  // If we already have pilot data, schedule a refresh so the new layout becomes visible
  if (g_hasPilotData) scheduleDeferredRefresh();
}

bool setPilotSlotData(const char* nickname, const char* raceLabel, uint8_t slot)
{
  if (slot < 1 || slot > 8) return false;

  bool accepted = false;
  if (g_epdDataMutex && xSemaphoreTake(g_epdDataMutex, portMAX_DELAY) == pdTRUE)
  {
    if (slot <= g_numPilots)
    {
      const uint8_t idx = slot - 1;

      // nickname: max 20 chars, stored uppercase
      char tmpNick[21];
      safeCopyTrunc(nickname, tmpNick, sizeof(tmpNick));
      toUpperAscii(tmpNick, g_nick[idx], sizeof(g_nick[idx]));

      // label: max 2 chars, stored uppercase
      char tmpLbl[3];
      safeCopyTrunc(raceLabel, tmpLbl, sizeof(tmpLbl));
      toUpperAscii(tmpLbl, g_label[idx], sizeof(g_label[idx]));

      accepted = true;
    }
    xSemaphoreGive(g_epdDataMutex);
  }

  if (!accepted) return false;

  g_hasPilotData = true;
  scheduleDeferredRefresh();
  return true;
}

void service_epaper()
{
  if (!g_initialized) return;
  if (g_epdBusy || g_epdReqRefresh) return; // worker is still rendering, or about to; try again next tick

  const uint32_t now = millis();

  const bool minOk = (uint32_t)(now - g_lastRefreshMs) >= (uint32_t)RACELINK_EPAPER_MIN_REFRESH_INTERVAL_MS;
  if (!minOk) return; // enforce minimum interval between refreshes to prevent issues on some panels when refreshing too frequently

  if (!g_hasPilotData) return; // no data yet, nothing to do

  // Deferred refresh after updates
  if (g_refreshPending)
  {
    // Due to the complexity of ePaper refresh timing and the wide variety of panels out there, we use a simple time-based heuristic to decide when to refresh after receiving updates:
    // dueByDelay: at least RACELINK_EPAPER_MIN_DEFER_MS has passed since the last received update command
    // dueByMax: at least RACELINK_EPAPER_MAX_DEFER_MS has passed since the first received update command (prevents starvation if updates keep coming in)
    // minOk: at least RACELINK_EPAPER_MIN_REFRESH_INTERVAL_MS has passed since the last refresh (full or partial)
    // fullRefreshDue: a full refresh is due if the last one is at least RACELINK_EPAPER_CLEAN_UP_MS ago or if there have been RACELINK_EPAPER_PARTIAL_REFRESH_LIMIT partial ones since; otherwise, a partial refresh is due

    const bool dueByDelay = (uint32_t)(now - g_lastNewDataMs) >= (uint32_t)RACELINK_EPAPER_MIN_DEFER_MS;
    const bool dueByMax   = (uint32_t)(now - g_firstNewDataMs) >= (uint32_t)RACELINK_EPAPER_MAX_DEFER_MS;

    const bool fullRefreshDue = (uint32_t)(now - g_lastFullRefreshMs) >= (uint32_t)RACELINK_EPAPER_CLEAN_UP_MS ||
      (g_partialRefreshCount >= RACELINK_EPAPER_PARTIAL_REFRESH_LIMIT);

    if (dueByDelay || dueByMax)
    {
      g_epdReqFull = fullRefreshDue;
      g_epdReqRefresh = true;
      g_refreshPending = false;
      if (g_epdWake) xSemaphoreGive(g_epdWake);
    }
  }
  // Nothing new: the panel keeps its picture without power, so it is not drawn again.
  else if (g_partialRefreshCount > 0 &&
           (uint32_t)(now - g_lastRefreshMs) >= (uint32_t)RACELINK_EPAPER_CLEAN_UP_MS)
  {
    g_epdReqFull = true;
    g_epdReqRefresh = true;
    if (g_epdWake) xSemaphoreGive(g_epdWake);
  }
}

#endif
