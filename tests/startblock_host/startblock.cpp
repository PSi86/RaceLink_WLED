#include <cstdio>
#include "racelink_startblock.h"
using namespace RaceLinkStartblock;

static int errors = 0;
static void is(int saved, bool hadSlots, Display wanted) {
  const Display got = fromConfig(saved, hadSlots);
  if (got != wanted) { errors++; printf("FAILED: saved %d, slots %d: %d\n", saved, hadSlots, got); }
}

int main() {
  is(0, true, DISPLAY_OFF);
  is(1, true, DISPLAY_EPAPER_37);
  is(2, true, DISPLAY_EPAPER_29);
  is(-1, false, DISPLAY_OFF);       // a node that never was a start block
  is(-1, true, DISPLAY_EPAPER_37);  // a start block from before 1.1.0
  is(3, true, DISPLAY_OFF);         // a display that this firmware does not know
  is(255, true, DISPLAY_OFF);
  if (known(DISPLAY_COUNT) || known(DISPLAY_BUILT_IN) || known(-1)) { errors++; puts("FAILED: known"); }
  return errors ? 1 : 0;
}
