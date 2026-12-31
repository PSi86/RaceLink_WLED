"""The effect clock of the node (racelink_clock.h), on the host.

The program plays several nodes under one master: one that starts after the
24-bit time of the SYNC has begun again, one that restarts for a few seconds, a
master that restarts, lost SYNCs, the phase offset, a gateway up to 1.0 and the
headless master. All must show the same time.

The other tests check that the firmware goes by this clock and by nothing else.
racelink_wled.cpp itself is not built here.

It is built as C++11, the standard the Arduino core of the node uses.
The program needs g++; without it that test is skipped.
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
SOURCE = (ROOT / "racelink_wled.cpp").read_text(encoding="utf-8")


def body(signature: str) -> str:
    """The text of a function of racelink_wled.cpp, without comments."""
    start = SOURCE.index(signature)
    return re.sub(r"//[^\n]*", "", SOURCE[start:SOURCE.index("\n}", start)])


class ClockTest(unittest.TestCase):
    @unittest.skipUnless(GXX, "g++ is not available")
    def test_clock(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "program"
            build = subprocess.run(
                [GXX, "-std=gnu++11", "-O1", "-Wall", "-Wextra", "-I", str(ROOT),
                 str(ROOT / "tests" / "clock_host" / "clock.cpp"), "-o", str(exe)],
                capture_output=True, text=True,
            )
            self.assertEqual(build.returncode, 0, build.stderr)
            result = subprocess.run([str(exe)], capture_output=True, text=True, timeout=60)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_the_clock_is_put_right_after_wled_restarted_it(self) -> None:
        # stateUpdated() restarts it while the strip is dark and then calls this.
        text = body("void UsermodRaceLink::onStateChange(")
        self.assertIn("strip.timebase = effectClock.timebase();", text)
        self.assertLess(text.index("strip.timebase"), text.index("current.brightness"))

    def test_nobody_else_moves_the_clock(self) -> None:
        writes = re.findall(r"strip\.timebase\s*[-+]?=(?!=)[^\n]*", re.sub(r"//[^\n]*", "", SOURCE))
        inside = sum(len(re.findall(r"strip\.timebase\s*[-+]?=(?!=)", body(f))) for f in (
            "void UsermodRaceLink::onStateChange(",
            "void UsermodRaceLink::applyEffectClock(",
            "void UsermodRaceLink::setActivePhaseOffsetMs(",
        ))
        self.assertEqual(len(writes), inside, writes)

    def test_the_headless_master_sends_the_turns(self) -> None:
        text = body("void UsermodRaceLink::headlessBroadcastSync(")
        self.assertIn("now >> 24", text)
        self.assertIn("SYNC_FLAG_TURNS", text)


if __name__ == "__main__":
    unittest.main()
