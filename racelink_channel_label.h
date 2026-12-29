// racelink_channel_label.h -- which channel number a node shows at boot.
//
// The radio runs on the stored PHY values; the number is a label beside them.
// The two can part ways: a config that arrives over LoRa carries PHY values
// only, and a firmware update may bring another channel table. The label is
// therefore looked up from the PHY values at every boot, and settings outside
// the table are shown as custom. A kept number would name the wrong frequency,
// and the settings page would offer it as the current channel.
//
// The number that was stored still has a job: comparing it with the copy in
// cfg.json shows that the channel was changed by something other than the
// settings page (a flash-time seed). That is a network move. A label that is
// merely corrected here is not one: the node stays where it was, so its learned
// master stays valid.
//
// Plain C++ without Arduino calls, so tests/test_channel_label.py can run it.

#pragma once

#include "racelink_proto.h"
#include "racelink_rf_channels.h"

namespace RaceLinkChannels {

struct Label {
  uint8_t region;
  uint8_t channel;  // CHANNEL_NONE = custom
  bool    store;    // the stored number says something else
  bool    moved;    // the channel changed without the settings page
};

// stored: whether NVS names a channel; storedRegion / storedChannel are what
// loadIdentity() returned either way.
// cfgRegion / cfgChannel: what cfg.json says; CHANNEL_NONE = nothing yet.
inline Label labelFor(const RaceLinkProto::P_RfConfig& phy, bool stored,
                      uint8_t storedRegion, uint8_t storedChannel,
                      uint8_t cfgRegion, uint8_t cfgChannel) {
  Label l;
  identify(phy.freq_hz, phy.bw_khz_x10, phy.sf, phy.cr_den, phy.sync_word, phy.tx_power_dbm,
           phy.preamble, l.region, l.channel);
  l.store = storedRegion != l.region || storedChannel != l.channel;
  const uint8_t wasRegion  = stored ? storedRegion : l.region;
  const uint8_t wasChannel = stored ? storedChannel : l.channel;
  l.moved = cfgChannel != CHANNEL_NONE && (cfgRegion != wasRegion || cfgChannel != wasChannel);
  return l;
}

}  // namespace RaceLinkChannels
