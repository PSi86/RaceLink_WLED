"""The transmit power of the radio chip on every board (racelink_power.h), on the host.

The amplifier behind the chip of board rev 4 is destroyed by more than 3 dBm.
The programs need g++; without it these tests are skipped.
"""

from __future__ import annotations

import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
GXX = shutil.which("g++")
CHIP_MIN, CHIP_MAX = -9, 22


def chip_power(*defines: str) -> dict[int, int]:
    """Power at the antenna that is set -> what the chip sends for it."""
    with tempfile.TemporaryDirectory() as tmp:
        exe = Path(tmp) / "program"
        subprocess.run([GXX, "-std=gnu++11", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT),
                        *(f"-D{define}" for define in defines),
                        str(ROOT / "tests" / "power_host" / "power.cpp"), "-o", str(exe)],
                       check=True, capture_output=True, text=True)
        out = subprocess.run([str(exe)], check=True, capture_output=True, text=True, timeout=30).stdout
    return {int(antenna): int(chip) for antenna, chip in (line.split() for line in out.splitlines())}


@unittest.skipUnless(GXX, "g++ is not available")
class PowerTest(unittest.TestCase):
    def test_no_setting_overloads_the_amplifier_of_rev_4(self) -> None:
        rev4 = chip_power("DEV_TYPE=12")
        self.assertLessEqual(max(rev4.values()), 3)
        self.assertGreaterEqual(min(rev4.values()), CHIP_MIN)
        # The channels as they ship, and the highest power the settings accept.
        self.assertEqual(rev4[14], -9)
        self.assertEqual(rev4[22], -4)

    def test_other_boards_send_what_is_set(self) -> None:
        for number in (10, 11, 15, 50, 51):
            with self.subTest(dev_type=number):
                power = chip_power(f"DEV_TYPE={number}")
                for dbm in range(CHIP_MIN, CHIP_MAX + 1):
                    self.assertEqual(power[dbm], dbm)

    def test_a_board_with_another_module_can_say_so(self) -> None:
        self.assertEqual(chip_power("DEV_TYPE=12", "RACELINK_AMPLIFIER_DB=0", "RACELINK_CHIP_MAX_DBM=22")[14], 14)


class SourceTest(unittest.TestCase):
    def test_the_radio_gets_its_power_from_here_only(self) -> None:
        source = (ROOT / "racelink_wled.cpp").read_text(encoding="utf-8")
        self.assertEqual(re.findall(r"txPowerDbm\s*=\s*([^;]+);", source),
                         ["racelinkChipPowerDbm(g_activeRfConfig.tx_power_dbm)"])
        self.assertNotIn("setOutputPower", source)

    def test_no_power_is_stated_that_nobody_knows(self) -> None:
        # Behind the amplifier only the power of the chip is known, not that of the antenna.
        source = (ROOT / "racelink_wled.cpp").read_text(encoding="utf-8")
        self.assertIn('"%d dBm + amplifier (%d dBm set)"', source)
        self.assertNotRegex(source, r"racelinkChipPowerDbm\([^)]*\)\s*\+")


if __name__ == "__main__":
    unittest.main()
