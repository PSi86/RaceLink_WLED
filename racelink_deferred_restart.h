#pragma once

// A restart that lets the answer to the host leave the radio first.
//
// An answer is only queued when it is "sent": it waits 50..300 ms, listens
// whether the channel is free, and is then on the air for some milliseconds.
// Restarting before that throws it away, and the host reports a failure for a
// command that was carried out.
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

}  // namespace RaceLinkDeferredRestart
