"""Restart after a channel change or new settings (racelink_deferred_restart.h).

The node must not restart while its answer to the host is still waiting or on
the air. The rule itself runs on the host as C++11, the standard the Arduino
core of the node uses; that part needs g++ and is skipped without it. The rest
checks that the handler of the radio command uses the rule.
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


class DeferredRestartTest(unittest.TestCase):
    @unittest.skipUnless(GXX, "g++ is not available")
    def test_rule(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "program"
            build = subprocess.run(
                [GXX, "-std=gnu++11", "-O1", "-Wall", "-Wextra", "-I", str(ROOT),
                 str(ROOT / "tests" / "deferred_restart_host" / "deferred_restart.cpp"),
                 "-o", str(exe)],
                capture_output=True, text=True,
            )
            self.assertEqual(build.returncode, 0, build.stderr)
            result = subprocess.run([str(exe)], capture_output=True, text=True, timeout=60)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_radio_command_waits_for_its_answer(self) -> None:
        source = (ROOT / "racelink_wled.cpp").read_text(encoding="utf-8")
        handler = source.split("case OPC_RF_CONFIG:", 1)[1].split("case OPC_GET_RF_CONFIG:", 1)[0]
        code = re.sub(r"//.*", "", handler)
        self.assertNotIn("ESP.restart", code)
        self.assertNotIn("delay(", code)
        self.assertIn("rfRestart.request(", code)

        loop = source.split("void UsermodRaceLink::loop()", 1)[1].split("\n}", 1)[0]
        loop = re.sub(r"//.*", "", loop)
        self.assertRegex(loop, r"rfRestart\.due\([^;]*rl\.txPending\)\)\s*ESP\.restart\(\)")
        self.assertLess(loop.index("RaceLinkTransport::service("), loop.index("rfRestart.due("))

    def test_new_settings_restart_the_node(self) -> None:
        """WLED takes doReboot back after readFromConfig(), so that must not be used there."""
        source = re.sub(r"//.*", "", (ROOT / "racelink_wled.cpp").read_text(encoding="utf-8"))
        settings = source.split("bool UsermodRaceLink::readFromConfig(", 1)[1].split("\n}", 1)[0]
        self.assertNotIn("doReboot", settings)
        self.assertEqual(settings.count("settingsRestart.request("), 3)  # display, LoRa pins, Ethernet pins
        loop = source.split("void UsermodRaceLink::loop()", 1)[1].split("\n}", 1)[0]
        self.assertRegex(loop, r"settingsRestart\.due\(nowMs, configNeedsWrite\)\) doReboot = true")
        self.assertLess(loop.index("settingsRestart.due("), loop.index("if (!radio) return"))


if __name__ == "__main__":
    unittest.main()
