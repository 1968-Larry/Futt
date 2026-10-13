// Host build of the BLE signal tester sketch: the radio and display UART
// the shared stubs expect, plus a main that runs setup() and a few loops.
#include "board.h"

static SPIClass gSpi(HSPI);
SX1262 radio = new Module(0, 0, 0, 0, gSpi);
HardwareSerial DisplaySerial(1);

void setup();
void loop();

int main() {
  setup();
  for (int i = 0; i < 10; i++) loop();
  return 0;
}
