// RaceLinkChannels::labelFor (racelink_channel_label.h). Run by
// tests/test_channel_label.py; exit code 1 on a failed check.
#include <racelink_channel_label.h>

#include <cstdio>

using namespace RaceLinkChannels;
using RaceLinkProto::P_RfConfig;

namespace {

int g_failures = 0;

const uint8_t EU = 0;
const uint8_t US = 1;
const uint8_t NO_REGION = 0xFF;  // RfConfigNvs::REGION_UNKNOWN

P_RfConfig phyOf(uint8_t region, uint8_t id) {
  const Channel* c = channel(region, id);
  P_RfConfig p{};
  p.freq_hz = c->freq_hz;
  p.bw_khz_x10 = c->bw_khz_x10;
  p.sf = c->sf;
  p.cr_den = c->cr_den;
  p.sync_word = c->sync_word;
  p.tx_power_dbm = c->tx_power_dbm;
  p.preamble = c->preamble;
  return p;
}

P_RfConfig at(uint32_t freq_hz) {
  P_RfConfig p = phyOf(EU, 1);
  p.freq_hz = freq_hz;
  return p;
}

void expect(const char* what, const Label& l, uint8_t region, uint8_t channelId, bool store,
            bool moved) {
  if (l.region == region && l.channel == channelId && l.store == store && l.moved == moved) return;
  std::printf("FAIL: %s: got %u/%u store=%d moved=%d, expected %u/%u store=%d moved=%d\n", what,
              l.region, l.channel, l.store, l.moved, region, channelId, store, moved);
  ++g_failures;
}

}  // namespace

int main() {
  expect("nothing changed", labelFor(phyOf(EU, 2), true, EU, 2, EU, 2), EU, 2, false, false);
  expect("other region", labelFor(phyOf(US, 4), true, US, 4, US, 4), US, 4, false, false);

  // A firmware update brought another table: channel 3 used to be 868.7 MHz.
  expect("3 was 868.7", labelFor(at(868700000UL), true, EU, 3, EU, 3), REGION_NONE, CHANNEL_NONE,
         true, false);
  expect("4 was 869.2", labelFor(at(869200000UL), true, EU, 4, EU, 4), REGION_NONE, CHANNEL_NONE,
         true, false);
  expect("5 was 869.7", labelFor(at(869700000UL), true, EU, 5, EU, 5), REGION_NONE, CHANNEL_NONE,
         true, false);
  // The next boot, with "custom" stored in both places, is quiet.
  expect("custom stays custom",
         labelFor(at(868700000UL), false, REGION_NONE, CHANNEL_NONE, REGION_NONE, CHANNEL_NONE),
         REGION_NONE, CHANNEL_NONE, false, false);

  // The host moved the node over the air: new PHY values, old number.
  expect("moved over the air", labelFor(phyOf(EU, 2), true, EU, 1, EU, 1), EU, 2, true, false);
  expect("moved over the air to a custom setup", labelFor(at(867900000UL), true, EU, 1, EU, 1),
         REGION_NONE, CHANNEL_NONE, true, false);
  P_RfConfig slower = phyOf(EU, 1);
  slower.sf = 9;
  expect("same frequency, other spreading factor", labelFor(slower, true, EU, 1, EU, 1),
         REGION_NONE, CHANNEL_NONE, true, false);

  // The web flasher seeded another channel: the learned master is void.
  expect("seeded", labelFor(phyOf(EU, 4), true, EU, 4, EU, 1), EU, 4, false, true);
  expect("seeded in another region", labelFor(phyOf(US, 1), true, US, 1, EU, 1), US, 1, false,
         true);
  // Seeded by a flasher that still has the old table, onto a new firmware.
  expect("seeded with an old channel", labelFor(at(868700000UL), true, EU, 3, EU, 1), REGION_NONE,
         CHANNEL_NONE, true, true);
  // Seeded without a number.
  expect("seeded without a number",
         labelFor(phyOf(EU, 2), false, NO_REGION, CHANNEL_NONE, EU, 1), EU, 2, true, true);

  // First boot: cfg.json has no channel yet.
  expect("first boot", labelFor(phyOf(EU, 1), false, NO_REGION, CHANNEL_NONE, NO_REGION,
                                CHANNEL_NONE),
         EU, 1, true, false);

  if (g_failures == 0) std::printf("ok\n");
  return g_failures ? 1 : 0;
}
