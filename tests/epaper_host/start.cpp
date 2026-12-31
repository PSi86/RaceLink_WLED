// The start picture of a start block, drawn with the real Adafruit GFX library.
//
//   start <width> <height> <build target> <version>   writes a PBM picture
#define RACELINK_EPAPER
#define WLED_RELEASE_NAME "TEST"
#include <cstdlib>
#include "../../racelink_epaper.cpp"

uint32_t g_now = 0;
SerialStub Serial;
SPIClass SPI;
void (*g_worker)(void*) = nullptr;
void pinMode(int, int) {}
void digitalWrite(int, int) {}
int digitalRead(int) { return HIGH; }
void panelByte(uint8_t) {}

int main(int argc, char** argv) {
  if (argc != 5) return 2;
  GFXcanvas1 paper(atoi(argv[1]), atoi(argv[2]));
  paper.fillScreen(GxEPD_WHITE);
  drawStartPicture(paper, argv[3], argv[4]);
  printf("P1\n%d %d\n", paper.width(), paper.height());
  for (int y = 0; y < paper.height(); y++) {
    for (int x = 0; x < paper.width(); x++) putchar(paper.getPixel(x, y) ? '0' : '1');
    putchar('\n');
  }
  return 0;
}
