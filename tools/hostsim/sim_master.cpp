// Simulation hooks that reach into the master firmware's hardware objects.

#include "board.h"
#include "sim.h"

namespace sim {

void receive(const std::vector<uint8_t>& frame) {
  radio.rx = frame;
  if (radio.dio1 != nullptr) radio.dio1();
}

std::vector<std::vector<uint8_t>>& sentFrames() {
  return radio.sent;
}

void displayInput(const std::string& line) {
  DisplaySerial.input += line + "\n";
}

std::vector<std::string>& displayOutput() {
  return DisplaySerial.lines;
}

}  // namespace sim
