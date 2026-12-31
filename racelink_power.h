#pragma once
#include <stdint.h>

// What the radio chip has to send so that a given power leaves the antenna.
//
// tx_power_dbm of a channel is the power at the antenna. On most boards the chip
// is connected to it directly. Board rev 4 (device type 12) carries an Ai-Thinker
// Ra-01SCH-P: an LLCC68 with an amplifier (KCT8102L) behind it. From its data sheet:
//
//   "The transmit power level configured for module LLCC68 cannot be greater than
//    3dBm. Otherwise, too large a power level will burn out the PA."
//
// At 3 dBm the module gives 29 dBm, so the amplifier adds 26 dB. It cannot be
// bypassed. The chip does not go below -9 dBm: the lowest power at the antenna is
// about 17 dBm, reckoned with these 26 dB. The data sheet has no figures for it.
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
