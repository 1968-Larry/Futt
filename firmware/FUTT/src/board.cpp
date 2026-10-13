#include "board.h"

#include <SPI.h>
#if __has_include(<esp_mac.h>)
#include <esp_mac.h>  // esp_read_mac() on ESP-IDF 5 based cores
#endif

#include "../hw_config.h"

static SPIClass loraSpi(HSPI);

SX1262 radio = new Module(hwcfg::kLoraNssPin, hwcfg::kLoraDio1Pin, hwcfg::kLoraResetPin,
                          hwcfg::kLoraBusyPin, loraSpi);

SSD1306Wire oled(hwcfg::kOledI2cAddress, hwcfg::kOledSdaPin, hwcfg::kOledSclPin, GEOMETRY_128_64);

HardwareSerial DisplaySerial(1);

void hwInitBoard() {
  Serial.begin(115200);

  // Vext powers the OLED. Without it the panel is fed parasitically through
  // the I2C lines and only glows faintly.
  pinMode(hwcfg::kVextPin, OUTPUT);
  digitalWrite(hwcfg::kVextPin, LOW);
  delay(50);

  // OLED reset pulse, as the board requires before init.
  pinMode(hwcfg::kOledResetPin, OUTPUT);
  digitalWrite(hwcfg::kOledResetPin, HIGH);
  delay(1);
  digitalWrite(hwcfg::kOledResetPin, LOW);
  delay(20);
  digitalWrite(hwcfg::kOledResetPin, HIGH);

  oled.init();
  oled.setContrast(255);
  oled.flipScreenVertically();
}

int hwInitRadio(int8_t txPowerDbm) {
  loraSpi.begin(hwcfg::kLoraSckPin, hwcfg::kLoraMisoPin, hwcfg::kLoraMosiPin, hwcfg::kLoraNssPin);
  int state =
      radio.begin(hwcfg::kLoraFreqMhz, hwcfg::kLoraBandwidthKhz, hwcfg::kLoraSpreadingFactor,
                  hwcfg::kLoraCodingRate, hwcfg::kLoraSyncWord, txPowerDbm);
  if (state != RADIOLIB_ERR_NONE) return state;
  // The radio's own CRC-16 on top of the frame's CRC-32.
  return radio.setCRC(2);
}

void hwReadMac(uint8_t* mac) {
  esp_read_mac(mac, ESP_MAC_WIFI_STA);
}

void hwRestart() {
  Serial.flush();
  DisplaySerial.flush();
  delay(200);
  ESP.restart();
}
