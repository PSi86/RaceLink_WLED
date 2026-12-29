"""Dimming of whole groups on the node (racelink_fade.h), on the host.

The program checks who a fade is meant for, that a repeated packet counts once,
that a fade to 0 and back brings the light back, and that every new colour ends
the dimming without a flicker.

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
class FadeTest(unittest.TestCase):
    def test_fade(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "program"
            build = subprocess.run(
                [GXX, "-std=gnu++11", "-O1", "-Wall", "-Wextra", "-I", str(ROOT),
                 str(ROOT / "tests" / "fade_host" / "fade.cpp"), "-o", str(exe)],
                capture_output=True, text=True,
            )
            self.assertEqual(build.returncode, 0, build.stderr)
            result = subprocess.run([str(exe)], capture_output=True, text=True, timeout=60)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)


if __name__ == "__main__":
    unittest.main()
