// Prints what the chip sends for every power the radio settings can hold.
#include <cstdio>
#include "racelink_power.h"

int main() {
  for (int antenna = -128; antenna <= 127; ++antenna) printf("%d %d\n", antenna, (int)racelinkChipPowerDbm(antenna));
}
