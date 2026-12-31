"""The start block as a function of the node firmware (racelink_startblock.h).

The rule what a node is after reading its settings runs on the host as C++11 and
needs g++. The rest checks the places in racelink_wled.cpp that must agree on it.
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


def _code(path: str) -> str:
    return re.sub(r"//.*", "", (ROOT / path).read_text(encoding="utf-8"))


class StartblockTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.source = _code("racelink_wled.cpp")

    @unittest.skipUnless(GXX, "g++ is not available")
    def test_what_a_node_is_by_its_settings(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "program"
            build = subprocess.run(
                [GXX, "-std=gnu++11", "-O1", "-Wall", "-Wextra", "-I", str(ROOT),
                 "-I", str(ROOT / "tests" / "epaper_host" / "stubs"),
                 str(ROOT / "tests" / "startblock_host" / "startblock.cpp"), "-o", str(exe)],
                capture_output=True, text=True,
            )
            self.assertEqual(build.returncode, 0, build.stderr)
            result = subprocess.run([str(exe)], capture_output=True, text=True, timeout=60)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_the_command_saves_before_it_restarts(self) -> None:
        handler = self.source.split("p.option == 0x8E", 1)[1].split("unknown", 1)[0].split("#endif", 1)[0]
        self.assertNotIn("ESP.restart", handler)
        self.assertNotIn("doReboot", handler)  # would not wait for the answer to the host
        self.assertLess(handler.index("startblockDisplay.set("), handler.index("serializeConfigToFS()"))
        self.assertLess(handler.index("serializeConfigToFS()"), handler.index("rfRestart.request("))

    def test_the_display_is_known_before_anything_can_stop_the_start(self) -> None:
        setup = self.source.split("void UsermodRaceLink::setup()", 1)[1].split("\n}", 1)[0]
        load = setup.index("if (startblockDisplay.load()) configNeedsWrite = true;")
        self.assertLess(load, setup.index("return;"))
        self.assertLess(load, setup.index("beginStartblock();"))

    def test_the_status_reports_what_runs_and_not_what_is_set(self) -> None:
        status = self.source.split("void UsermodRaceLink::sendStatusReplyTo", 1)[1].split("\n}", 1)[0]
        self.assertIn("if (isStartblock()) cfg |= RACELINK_CFG_STARTBLOCK;", status)
        self.assertNotIn("startblockDisplay", status)
        self.assertRegex(_code("racelink_wled.h"), r"bool isStartblock\(\) const \{ return startblockRunning != ")

    def test_it_is_a_start_block_only_if_it_could_start(self) -> None:
        begin = self.source.split("void UsermodRaceLink::beginStartblock()", 1)[1].split("\n}", 1)[0]
        runs = begin.index("startblockRunning =")
        for reason in ('"its pins are in use"', '"not enough memory"'):
            self.assertRegex(begin[begin.index(reason):runs], r"return;\s*\}")
        self.assertEqual(self.source.count("startblockRunning ="), 1)

    def test_only_a_start_block_answers_to_a_group(self) -> None:
        stream = self.source.split("bool UsermodRaceLink::handleStreamPacket", 1)[1].split("\n}", 1)[0]
        self.assertIn("bool confirm = !RaceLinkTransport::isBroadcast3(h.receiver);", stream)
        self.assertIn("confirm = confirm || isStartblock();", stream)

    def test_the_boards_with_pins_for_a_display_can_do_it(self) -> None:
        profiles = {path.name: path.read_text(encoding="utf-8") for path in (ROOT / "build_profiles").glob("RaceLink_Node_*.ini")}
        able = {re.search(r"-D DEV_TYPE=(\d+)", text).group(1) for text in profiles.values() if "-D RACELINK_EPAPER\n" in text}
        self.assertEqual(able, {"11", "12", "51"})


if __name__ == "__main__":
    unittest.main()
