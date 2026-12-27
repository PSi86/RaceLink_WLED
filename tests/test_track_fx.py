"""Track effects on the node (racelink_track_fx.h), on the host.

A track effect is a soft overlay in a pilot's colour, shown while pilots fly.
The program checks the colour table, the group range, that a repeated packet
does not trigger twice, and that no message from the host can turn the tint
into a flash.

It is built as C++11, the standard the Arduino core of the node uses.
The program needs g++; without it the test is skipped.
"""

from __future__ import annotations

import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
GXX = shutil.which("g++")


@unittest.skipUnless(GXX, "g++ is not available")
class TrackFxTest(unittest.TestCase):
    def test_track_fx(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "program"
            build = subprocess.run(
                [GXX, "-std=gnu++11", "-O1", "-Wall", "-Wextra", "-I", str(ROOT),
                 str(ROOT / "tests" / "track_fx_host" / "track_fx.cpp"), "-o", str(exe)],
                capture_output=True, text=True,
            )
            self.assertEqual(build.returncode, 0, build.stderr)
            result = subprocess.run([str(exe)], capture_output=True, text=True, timeout=60)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)


if __name__ == "__main__":
    unittest.main()
