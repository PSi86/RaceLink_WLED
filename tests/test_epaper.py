"""The picture on the 3.7" start block (racelink_epaper.cpp), on the host.

The program runs our code with the real GxEPD2 driver and reads along what the
panel gets. The driver's fast refreshes left a dirty picture on the start blocks,
and the constants that switch them off are in the library, which every build
loads anew. So this checks what is sent, not how the library is set.

It needs g++ and the sources of GxEPD2, either named by GXEPD2_SRC or from a
build in external/WLED. Without them the test is skipped.
"""

from __future__ import annotations

import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
GXX = shutil.which("g++")
DRIVER = "gdey/GxEPD2_370_GDEY037T03.cpp"


def _gxepd2_src() -> Path | None:
    named = os.environ.get("GXEPD2_SRC")
    found = [Path(named)] if named else sorted(
        (ROOT / "external" / "WLED" / ".pio" / "libdeps").glob("*_v3_*epaper/GxEPD2/src")
    )
    if named and not (found[0] / DRIVER).is_file():
        raise FileNotFoundError(f"GXEPD2_SRC={named} has no {DRIVER}")
    return next((path for path in found if (path / DRIVER).is_file()), None)


GXEPD2 = _gxepd2_src()


@unittest.skipUnless(GXX, "g++ is not available")
@unittest.skipUnless(GXEPD2, "the sources of GxEPD2 are not available")
class EpaperTest(unittest.TestCase):
    def test_every_picture_is_a_full_one(self) -> None:
        host = ROOT / "tests" / "epaper_host"
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "program"
            build = subprocess.run(
                [GXX, "-std=gnu++11", "-O1", "-w", "-DESP32", "-I", str(host / "stubs"),
                 "-I", str(GXEPD2), str(host / "epaper.cpp"), str(GXEPD2 / "GxEPD2_EPD.cpp"),
                 str(GXEPD2 / DRIVER), "-o", str(exe)],
                capture_output=True, text=True,
            )
            self.assertEqual(build.returncode, 0, build.stderr[-4000:])
            result = subprocess.run([str(exe)], capture_output=True, text=True, timeout=60)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)


if __name__ == "__main__":
    unittest.main()
