#pragma once

// Two restarts that let something else end first.
//
// DeferredRestart: the answer to the host leaves the radio.
//
// An answer is only queued when it is "sent": it waits 50..300 ms, listens
// whether the channel is free, and is then on the air for some milliseconds.
// Restarting before that throws it away, and the host reports a failure for a
// command that was carried out.
//
// SettingsRestart: WLED answers the browser and writes cfg.json. A usermod cannot
// restart from readFromConfig() with doReboot: after saving the settings page WLED
// sets that itself, to what a field of its own page says (set.cpp). The new settings
// were in cfg.json then, but not in use until somebody restarted the node.
//
// No WLED or Arduino dependency, so tests/test_deferred_restart.py can run it.

#include <stdint.h>

namespace RaceLinkDeferredRestart {

// Upper limit. On a channel that never becomes free the node restarts without
// having answered; the host then finds it by asking on the new channel.
constexpr uint32_t MAX_WAIT_MS = 1000;

class DeferredRestart {
 public:
  // Repeated commands do not extend the wait.
  void request(uint32_t nowMs) {
    if (requested_) return;
    requested_ = true;
    deadlineMs_ = nowMs + MAX_WAIT_MS;
  }

  // txPending: a packet is waiting or on the air. nowMs may be slightly older
  // than the one given to request().
  bool due(uint32_t nowMs, bool txPending) const {
    return requested_ && (!txPending || (int32_t)(nowMs - deadlineMs_) >= 0);
  }

 private:
  bool     requested_ = false;
  uint32_t deadlineMs_ = 0;
};

// WLED notes that cfg.json has to be written only after readFromConfig() has returned,
// and in another task. The answer to the browser takes a moment, too.
constexpr uint32_t SETTINGS_WAIT_MS = 1000;

class SettingsRestart {
 public:
  void request(uint32_t nowMs) {
    requestedMs_ = nowMs;
    requested_ = true;  // last: loop() may run on another core
  }

  // unsaved: cfg.json is not written yet.
  bool due(uint32_t nowMs, bool unsaved) const {
    return requested_ && !unsaved && (int32_t)(nowMs - requestedMs_) >= (int32_t)SETTINGS_WAIT_MS;
  }

 private:
  uint32_t requestedMs_ = 0;
  volatile bool requested_ = false;
};

}  // namespace RaceLinkDeferredRestart
