#pragma once
#include <Arduino.h>
#include "racelink_startblock.h"

/*
  The e-paper display of a start block (GxEPD2).

  Nothing here runs and no picture is kept in memory before epaperInit().

  All entry points are non-blocking: they queue work for a dedicated FreeRTOS
  worker task that owns the GxEPD2 display object. The worker runs on core 0
  (pinned) on ESP32-S3 and time-slices with the Arduino loop on single-core
  ESP32-S2.

  Public API:
    - bool epaperInit(display, mosi, sck, miso, cs, dc, rst, busy);
        Takes the memory for the picture, starts the worker task and has it show
        the boot screen ("RaceLink Startblock" + WLED_RELEASE_NAME). Returns
        immediately; false if there is not enough memory.

        display: which panel is connected. A board with a built-in one ignores it.
        miso may be -1 if the panel doesn't expose MISO (typical for e-paper).

    - bool epaperAnswers();
        False when the panel did not answer the last time something was to be
        drawn: none is connected, or it is another one than was set. It is asked
        again before every picture, and every RACELINK_EPAPER_RETRY_MS until it
        answers.

    - void setDisplayLayout(uint8_t numPilots);   // 1..8
        1: single row (nickname large, right full-height inverted bar)
        2..: multi row (one row per slot, right inverted bar per row)

    - bool setPilotSlotData(const char* nickname, const char* raceLabel, uint8_t slot);
        Updates the stored data for the given slot (1..8) and starts / restarts
        a deferred refresh timer. The display is NOT updated immediately.
        Returns false if slot is out of range or exceeds the configured layout.

    - void service_epaper();
        Call this from loop(). When the deferred-refresh timer is due, it
        signals the worker task to render. Returns immediately; the actual
        render (some seconds) happens off the main loop.

  The pins are runtime parameters. RACELINK_EPAPER_MOSI and the others are their
  defaults per build profile, see racelink_wled.h. They can be changed on the WLED
  settings page, which needs a reboot.
*/

bool epaperInit(RaceLinkStartblock::Display display, int8_t mosi, int8_t sck, int8_t miso,
                int8_t cs, int8_t dc, int8_t rst, int8_t busy);
bool epaperAnswers();
void setDisplayLayout(uint8_t numPilots);
bool setPilotSlotData(const char* nickname, const char* raceLabel, uint8_t slot);
void service_epaper();
