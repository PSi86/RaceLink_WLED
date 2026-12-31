#pragma once
#include <stdint.h>

// What the radio chip may send, by board.
//
// tx_power_dbm of a channel is the power at the antenna. On most boards the chip
// is connected to it directly and sends just that. Board rev 4 (device type 12) carries an Ai-Thinker
// Ra-01SCH-P: an LLCC68 with an amplifier (KCT8102L) behind it. From its data sheet:
//
//   "The transmit power level configured for module LLCC68 cannot be greater than
//    3dBm. Otherwise, too large a power level will burn out the PA."
//
// The data sheet gives 29 dBm for 3 dBm, so 26 dB are taken off the power that is
// set, down to the -9 dBm the chip can do. The amplifier cannot be bypassed.
//
// This protects the amplifier, it does not set the power at the antenna: less from
// the chip hardly makes the amplifier send less. Measured on one board: -9, -6, -3,
// 0 and 3 dBm arrived with -27, -26, -26, -25 and -25 dBm at the same gateway. How
// much leaves the antenna is not known, so no code may state a figure for it.
//
// A board with a chip of the same type and another module can set both values with
// -D. A wrong RACELINK_CHIP_MAX_DBM destroys the amplifier.
#ifndef RACELINK_AMPLIFIER_DB
  #if DEV_TYPE == 12
    #define RACELINK_AMPLIFIER_DB 26
  #else
    #define RACELINK_AMPLIFIER_DB 0
  #endif
#endif
#ifndef RACELINK_CHIP_MAX_DBM
  #if DEV_TYPE == 12
    #define RACELINK_CHIP_MAX_DBM 3
  #else
    #define RACELINK_CHIP_MAX_DBM 22   // SX1262 and LLCC68
  #endif
#endif
#define RACELINK_CHIP_MIN_DBM (-9)     // SX1262 and LLCC68

inline int8_t racelinkChipPowerDbm(int antennaDbm) {
  const int chip = antennaDbm - RACELINK_AMPLIFIER_DB;
  if (chip > RACELINK_CHIP_MAX_DBM) return RACELINK_CHIP_MAX_DBM;
  if (chip < RACELINK_CHIP_MIN_DBM) return RACELINK_CHIP_MIN_DBM;
  return (int8_t)chip;
}
