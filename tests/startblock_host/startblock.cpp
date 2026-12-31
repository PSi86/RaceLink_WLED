#include <cstdio>
#include "racelink_startblock.h"
using namespace RaceLinkStartblock;

static int errors = 0;
static void is(int saved, bool hadSlots, Display wanted) {
  const Display got = fromConfig(saved, hadSlots);
  if (got != wanted) { errors++; printf("FAILED: saved %d, slots %d: %d\n", saved, hadSlots, got); }
}

// ---- a node: what is in its cfg.json, over restarts and other files ----
static const int NONE = -1;                       // the file does not have the setting
struct File { bool there; int display; bool slots; };
static File file;
static Setting* node = nullptr;

static Display start() {
  delete node;
  node = new Setting();
  if (file.there) node->read(file.display, file.slots);  // WLED asks the usermod only if the file has a part for it
  const bool other = node->load();
  if (other || !file.there || file.display == NONE) file = {true, (Display)*node, true};
  return *node;
}

static void check(bool ok, const char* what) { if (!ok) { errors++; printf("FAILED: %s\n", what); } }

static void newNode(File first) { g_nvs.clear(); file = first; }

static void sequences() {
  const File NOTHING = {false, NONE, false};
  const File NODE_1_0 = {true, NONE, false}, STARTBLOCK_1_0 = {true, NONE, true};
  const File NODE_1_1 = {true, 0, true}, STARTBLOCK_1_1 = {true, 1, true};

  newNode(NOTHING);
  check(start() == DISPLAY_OFF, "a new node is no start block");
  newNode(NODE_1_0);
  check(start() == DISPLAY_OFF && start() == DISPLAY_OFF, "a node from before 1.1.0 is none either");

  for (const File& other : {NOTHING, NODE_1_0, NODE_1_1}) {
    newNode(STARTBLOCK_1_0);
    check(start() == DISPLAY_EPAPER_37, "a start block from before 1.1.0 stays one");
    file = other;  // a factory reset, or the file of another node
    check(start() == DISPLAY_EPAPER_37, "also without its own file");
    check(file.display == DISPLAY_EPAPER_37, "and the file says so again");
  }
  for (const File& other : {STARTBLOCK_1_0, STARTBLOCK_1_1}) {
    newNode(NODE_1_0);
    start();
    file = other;
    check(start() == DISPLAY_OFF, "the file of a start block does not make a node one");
    check(file.display == DISPLAY_OFF, "and the file says so");
  }

  newNode(NOTHING);
  start();
  check(node->read(2, true) && *node == DISPLAY_EPAPER_29, "set on the settings page, needs a restart");
  check(!node->read(2, true), "saved again, needs none");
  check(!node->read(NONE, false) && *node == DISPLAY_EPAPER_29, "settings without this one leave it alone");
  check(!node->read(3, true) && *node == DISPLAY_EPAPER_29, "so does a display that is not known");
  file = NODE_1_1;
  check(start() == DISPLAY_EPAPER_29, "the setting survives the restart, whatever the file says");
  check(node->set(DISPLAY_OFF) && !node->set(DISPLAY_OFF), "switched off by the host");
  file = STARTBLOCK_1_1;
  check(start() == DISPLAY_OFF, "off after the restart as well");
}

int main() {
  sequences();
  is(0, true, DISPLAY_OFF);
  is(1, true, DISPLAY_EPAPER_37);
  is(2, true, DISPLAY_EPAPER_29);
  is(-1, false, DISPLAY_OFF);       // a node that never was a start block
  is(-1, true, DISPLAY_EPAPER_37);  // a start block from before 1.1.0
  is(3, true, DISPLAY_OFF);         // a display that this firmware does not know
  is(255, true, DISPLAY_OFF);
  if (known(DISPLAY_COUNT) || known(DISPLAY_BUILT_IN) || known(-1)) { errors++; puts("FAILED: known"); }
  return errors ? 1 : 0;
}
