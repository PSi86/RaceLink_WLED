"""The display of a start block (racelink_epaper.cpp), on the host.

The program runs our code with the real GxEPD2 drivers and reads along what the
panel gets. The driver's fast refreshes left a dirty picture on the start blocks,
and the constants that switch them off are in the library, which every build
loads anew. So this checks what is sent, not how the library is set.

How the BUSY line of a panel behaves is taken from the drivers. That a real panel
does the same can only be seen on one.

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
DRIVERS = ("gdey/GxEPD2_370_GDEY037T03.cpp", "epd/GxEPD2_290_BS.cpp")
OFF, EPAPER_37, EPAPER_29 = "0", "1", "2"  # RaceLinkStartblock::Display; the panels have the same numbers


def _gxepd2_src() -> Path | None:
    named = os.environ.get("GXEPD2_SRC")
    found = [Path(named)] if named else sorted(
        (ROOT / "external" / "WLED" / ".pio" / "libdeps").glob("*_llcc68*/GxEPD2/src")
    )
    if named and not (found[0] / DRIVERS[0]).is_file():
        raise FileNotFoundError(f"GXEPD2_SRC={named} has no {DRIVERS[0]}")
    return next((path for path in found if (path / DRIVERS[0]).is_file()), None)


GXEPD2 = _gxepd2_src()


@unittest.skipUnless(GXX, "g++ is not available")
@unittest.skipUnless(GXEPD2, "the sources of GxEPD2 are not available")
class EpaperTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(tmp.cleanup)
        cls.folder = Path(tmp.name)
        cls.exe = cls.build("program")

    @classmethod
    def build(cls, name: str, *flags: str) -> Path:
        exe = cls.folder / name
        host = ROOT / "tests" / "epaper_host"
        build = subprocess.run(
            [GXX, "-std=gnu++11", "-O1", "-w", "-DESP32", *flags, "-I", str(host / "stubs"),
             "-I", str(GXEPD2), str(host / "epaper.cpp"), str(GXEPD2 / "GxEPD2_EPD.cpp"),
             *(str(GXEPD2 / driver) for driver in DRIVERS), "-o", str(exe)],
            capture_output=True, text=True,
        )
        if build.returncode:
            raise AssertionError(build.stderr[-4000:])
        return exe

    def run_program(self, display: str, connected: str, scenario: str, exe: Path | None = None) -> None:
        result = subprocess.run([str(exe or self.exe), display, connected, scenario],
                                capture_output=True, text=True, timeout=60)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_only_what_is_new_is_drawn_and_in_full(self) -> None:
        for display in (EPAPER_37, EPAPER_29):
            with self.subTest(display=display):
                self.run_program(display, display, "pictures")

    def test_partial_refreshes_are_cleaned_up_once(self) -> None:
        exe = self.build("partial", "-DRACELINK_EPAPER_PARTIAL_REFRESH_LIMIT=5")
        self.run_program(EPAPER_29, EPAPER_29, "clean up", exe)

    def test_a_panel_that_is_connected_later_shows_the_next_pilot(self) -> None:
        for display in (EPAPER_37, EPAPER_29):
            with self.subTest(display=display):
                self.run_program(display, OFF, "later")

    def test_nothing_runs_while_the_function_is_off(self) -> None:
        self.run_program(OFF, OFF, "off")

    def test_without_memory_nothing_starts(self) -> None:
        self.run_program(EPAPER_37, EPAPER_37, "memory")


if __name__ == "__main__":
    unittest.main()
