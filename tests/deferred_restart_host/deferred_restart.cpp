// RaceLinkDeferredRestart (racelink_deferred_restart.h). Run by
// tests/test_deferred_restart.py; exit code 1 on a failed check.
#include <racelink_deferred_restart.h>

#include <cstdio>

using RaceLinkDeferredRestart::DeferredRestart;
using RaceLinkDeferredRestart::MAX_WAIT_MS;
using RaceLinkDeferredRestart::SETTINGS_WAIT_MS;
using RaceLinkDeferredRestart::SettingsRestart;

namespace {

int g_failures = 0;

void check(bool ok, const char* what) {
  if (!ok) {
    std::printf("FAIL: %s\n", what);
    ++g_failures;
  }
}

}  // namespace

int main() {
  {
    DeferredRestart r;
    check(!r.due(5000, false), "no restart without a request");
  }
  {
    DeferredRestart r;
    r.request(5000);
    check(!r.due(5000, true), "the answer is queued: wait");
    check(!r.due(5050, true), "50 ms are not enough for the answer");
    check(!r.due(5400, true), "the answer may still be on the air");
    check(r.due(5401, false), "the answer is out: restart");
  }
  {
    DeferredRestart r;
    r.request(5000);
    check(r.due(5000, false), "nothing to send: restart at once");
  }
  {
    DeferredRestart r;
    r.request(5000);
    check(!r.due(5000 + MAX_WAIT_MS - 1, true), "wait up to the limit");
    check(r.due(5000 + MAX_WAIT_MS, true), "channel never free: restart at the limit");
  }
  {
    DeferredRestart r;
    r.request(5000);
    r.request(5900);
    check(r.due(5000 + MAX_WAIT_MS, true), "a repeated command does not extend the wait");
  }
  {
    DeferredRestart r;
    r.request(5000);
    check(!r.due(4990, true), "a time taken before the request does not count as expired");
  }
  {
    DeferredRestart r;
    r.request(0xFFFFFF00u);
    check(!r.due(0xFFFFFFFFu, true), "before the millisecond counter wraps");
    check(!r.due(0x00000010u, true), "after the millisecond counter wrapped");
    check(r.due(0xFFFFFF00u + MAX_WAIT_MS, true), "the limit holds across the wrap");
  }
  {
    SettingsRestart r;
    check(!r.due(99999, false), "nobody has changed anything");
    r.request(5000);
    check(!r.due(5000, false), "WLED has not even noted that it has to save");
    check(!r.due(4990, false), "a time taken before the request does not count as expired");
    check(!r.due(5000 + SETTINGS_WAIT_MS, true), "the settings are not saved yet");
    check(r.due(5000 + SETTINGS_WAIT_MS, false), "saved and answered: restart");
    r.request(0xFFFFFF00u);
    check(!r.due(0x00000010u, false), "after the millisecond counter wrapped");
    check(r.due(0xFFFFFF00u + SETTINGS_WAIT_MS, false), "the wait ends across the wrap");
  }
  if (g_failures == 0) std::printf("all checks passed\n");
  return g_failures ? 1 : 0;
}
