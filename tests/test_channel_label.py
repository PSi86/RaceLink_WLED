"""The channel number a node shows at boot (racelink_channel_label.h), on the host.

The number is looked up from the radio settings, so it cannot name another
frequency after a firmware update brought a new channel table or after the host
moved the node over the air. Correcting the number must not count as a network
move, because a move makes the node forget its master.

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
HOST = ROOT / "tests" / "channel_label_host"
GXX = shutil.which("g++")


@unittest.skipUnless(GXX, "g++ is not available")
class ChannelLabelTest(unittest.TestCase):
    def test_channel_label(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "program"
            build = subprocess.run(
                [GXX, "-std=gnu++11", "-O1", "-Wall", "-Wextra", "-I", str(HOST), "-I", str(ROOT),
                 str(HOST / "channel_label.cpp"), "-o", str(exe)],
                capture_output=True, text=True,
            )
            self.assertEqual(build.returncode, 0, build.stderr)
            result = subprocess.run([str(exe)], capture_output=True, text=True, timeout=60)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)


if __name__ == "__main__":
    unittest.main()
