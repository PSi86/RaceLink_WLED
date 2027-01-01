"""The offset mode of a node (racelink_offset.h) and the colours that wait for a SYNC.

The program in offset_host/ is built from the functions of racelink_wled.cpp
themselves, so that these tests see what the firmware does with a message. WLED
and the radio are replaced.

It is built as C++11, the standard the Arduino core of the node uses. Without
g++ the tests are skipped.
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
HEADER = (ROOT / "racelink_wled.h").read_text(encoding="utf-8")

CASES = ("OPC_SET_GROUP", "OPC_PRESET", "OPC_CONTROL", "OPC_SYNC", "OPC_OFFSET")
FUNCTIONS = ("handlePreset", "parseControlBody", "handleControl", "handleSync", "serviceDeferredApply",
             "applyEffectClock", "setActivePhaseOffsetMs")


def between(text: str, start: str, end: str, *, with_end: bool = True) -> str:
    first = text.index(start)
    last = text.index(end, first)
    return text[first:last + (len(end) if with_end else 0)]


def build_node(folder: Path) -> Path:
    """Write the parts of the firmware into FOLDER and build the program there."""
    functions = [re.search(rf"^[\w ]+ UsermodRaceLink::{name}\([^{{]*\{{.*?^\}}", SOURCE, re.S | re.M).group() for name in FUNCTIONS]
    parts = {
        "types.inc": [between(HEADER, start, "\n};") for start in ("struct AdvancedFields {", "struct DeviceState {", "enum GateCfgFlags")],
        "members.inc": [between(HEADER, "  struct PendingControl {", "  RaceLinkClock::EffectClock effectClock", with_end=False),
                        between(HEADER, "  // ===== Offset", "  // Master filter options", with_end=False)],
        "methods.inc": [f[:f.index("{")].replace("UsermodRaceLink::", "").strip() + ";" for f in functions],
        "functions.inc": functions,
        "cases.inc": [between(SOURCE, f"    case {name}: {{", "\n    } break;") for name in CASES],
    }
    for name, texts in parts.items():
        (folder / name).write_text("\n".join(texts) + "\n", encoding="utf-8")
    exe = folder / "node"
    build = subprocess.run(
        [GXX, "-std=gnu++11", "-O1", "-Wall", "-I", str(ROOT), "-I", str(folder), str(ROOT / "tests" / "offset_host" / "node.cpp"), "-o", str(exe)],
        capture_output=True, text=True,
    )
    if build.returncode:
        raise AssertionError(build.stderr)
    return exe


# ---- messages -------------------------------------------------------------

ALL = 255
ARM, OFFSET = 0x02, 0x20


def rx(opcode: int, *body: int) -> str:
    return "rx " + bytes((opcode, *body)).hex()


def words(*values: int) -> list[int]:
    return [b for v in values for b in (v & 0xFF, (v >> 8) & 0xFF)]


def colour(effect: int, group: int = ALL, flags: int = 0) -> str:
    return rx(0x08, group, flags | 0x05, 0x03, 100, effect)


def preset(number: int, group: int = ALL, flags: int = 0) -> str:
    return rx(0x04, group, flags | 0x05, number, 100)


def linear(step: int, group: int = ALL, base: int = 0) -> str:
    return rx(0x09, group, 2, *words(base, step))


def explicit(ms: int, group: int) -> str:
    return rx(0x09, group, 1, *words(ms))


NONE = rx(0x09, ALL, 0)
SYNC, PERIODIC_SYNC = rx(0x06, 0, 0, 0, 0, 0x05), rx(0x06, 0, 0, 0, 0, 0x04)


@unittest.skipUnless(GXX, "g++ is not available")
class OffsetTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.folder = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.folder.cleanup)
        cls.exe = build_node(Path(cls.folder.name))

    def play(self, group: int, *events: str) -> list[tuple[int, int]]:
        """What a node of GROUP shows at every "show": effect and offset in ms."""
        result = subprocess.run([str(self.exe)], input="\n".join((f"node {group}", *events)), capture_output=True, text=True, timeout=30)
        self.assertEqual(result.returncode, 0, result.stderr)
        return [tuple(map(int, line.split())) for line in result.stdout.splitlines()]

    def test_a_colour_takes_the_offset_that_was_set_last(self) -> None:
        for name, send in (("colour", colour), ("preset", lambda n, **kw: preset(n - 1000, **kw))):
            with self.subTest(name):
                self.assertEqual(
                    self.play(17, linear(60), send(1001 if name == "preset" else 1, flags=OFFSET), "show",
                              linear(20), send(1002 if name == "preset" else 2, flags=OFFSET), "show"),
                    [(1001, 1020), (1002, 340)] if name == "preset" else [(1, 1020), (2, 340)])

    def test_a_new_offset_alone_changes_nothing(self) -> None:
        self.assertEqual(
            self.play(4, linear(10), colour(1, flags=OFFSET), linear(20), PERIODIC_SYNC, SYNC, "wait 200", "show", NONE, SYNC, "wait 200", "show"),
            [(1, 40), (1, 40)])

    def test_a_normal_colour_is_always_shown_and_leaves_the_setting_alone(self) -> None:
        self.assertEqual(
            self.play(4, linear(10), colour(1, flags=OFFSET), colour(2), "show", preset(3), "show", colour(4, flags=ARM), SYNC, "show",
                      colour(5, flags=OFFSET), "show"),
            [(2, 0), (1003, 0), (4, 0), (5, 40)])

    def test_a_colour_with_offset_is_only_for_nodes_that_have_one(self) -> None:
        self.assertEqual(
            self.play(4, colour(1), colour(2, flags=OFFSET), preset(3, flags=OFFSET), colour(4, flags=OFFSET | ARM), SYNC, "show",
                      linear(10), NONE, colour(5, flags=OFFSET), "show"),
            [(1, 0), (1, 0)])

    def test_different_colours_with_and_without_offset_start_with_one_sync(self) -> None:
        """What makes "Arm on SYNC" worth having: everything is laid ready first."""
        messages = (
            colour(1), "show",
            NONE, explicit(40, 4), colour(10, flags=ARM | OFFSET),            # offset group for 4
            NONE, explicit(90, 5), colour(11, flags=ARM | OFFSET),            # another one for 5
            colour(12, group=6, flags=ARM),                                   # 6 without an offset
            "wait 500", PERIODIC_SYNC, "show",                                # nothing may start by itself
            SYNC, "show", "wait 39", "show", "wait 1", "show", "wait 49", "show", "wait 1", "show")
        before = [(1, 0), (1, 0)]
        self.assertEqual(self.play(4, *messages), before + [(1, 0), (1, 0), (10, 40), (10, 40), (10, 40)])
        self.assertEqual(self.play(5, *messages), before + [(1, 0), (1, 0), (1, 0), (1, 0), (11, 90)])
        self.assertEqual(self.play(6, *messages), before + [(12, 0)] * 5)
        self.assertEqual(self.play(7, *messages), before + [(1, 0)] * 5)

    def test_a_waiting_colour_keeps_the_offset_it_came_with(self) -> None:
        for later in (NONE, linear(50)):
            with self.subTest(later):
                self.assertEqual(self.play(4, linear(10), colour(1, flags=ARM | OFFSET), later, SYNC, "wait 300", "show"), [(1, 40)])

    def test_another_group_has_no_offset(self) -> None:
        moved, same = rx(0x02, 5), rx(0x02, 4)
        self.assertEqual(self.play(4, explicit(40, 4), moved, colour(1, flags=OFFSET), "show"), [(-1, 0)])
        self.assertEqual(self.play(4, explicit(40, 4), same, colour(1, flags=OFFSET), "show"), [(1, 40)])

    def test_the_formulas(self) -> None:
        for group, body, want in (
            (4, (1, *words(700)), 700), (4, (1, *words(65535)), 65535),
            (4, (2, *words(100, 20)), 180), (4, (2, *words(100, -20)), 20), (4, (2, *words(0, -20)), 0),
            (254, (2, *words(32767, 32767)), 65535),
            (4, (3, *words(10, 50), 6), 110), (9, (3, *words(10, 50), 6), 160), (9, (3, *words(200, -50), 6), 50),
            (9, (4, *words(5, 30), 4), 35), (9, (4, *words(5, 30), 0), 5),
        ):
            with self.subTest(group=group, body=body):
                self.assertEqual(self.play(group, rx(0x09, ALL, *body), colour(1, flags=OFFSET), "show"), [(1, want)])

    def test_a_message_that_is_not_understood_changes_nothing(self) -> None:
        for body in ((), (ALL,), (ALL, 0, 1), (ALL, 1, 5), (ALL, 2, 1, 0, 1), (ALL, 3, *words(1, 1)), (ALL, 9), (5, 1, *words(300))):
            with self.subTest(body=body):
                self.assertEqual(self.play(4, linear(10), rx(0x09, *body), colour(1, flags=OFFSET), "show"), [(1, 40)])


if __name__ == "__main__":
    unittest.main()
