#pragma once
// Host stand-in for the parts of the ESP32 Arduino core the firmware uses.
#include <math.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define IRAM_ATTR
#define HIGH 1
#define LOW 0
#define INPUT 0x01
#define OUTPUT 0x03
#define INPUT_PULLUP 0x05
#define FALLING 0x02
#define RISING 0x01
#define CHANGE 0x03

uint32_t millis();
void delay(uint32_t ms);
void pinMode(uint8_t pin, uint8_t mode);
#define ADC_11db 3
inline void analogSetPinAttenuation(uint8_t pin, int att) {
  (void)pin;
  (void)att;
}
uint32_t analogReadMilliVolts(uint8_t pin);
void digitalWrite(uint8_t pin, uint8_t value);
int digitalRead(uint8_t pin);
inline int digitalPinToInterrupt(uint8_t pin) {
  return pin;
}
void attachInterrupt(uint8_t pin, void (*isr)(void), int mode);
void attachInterruptArg(uint8_t pin, void (*isr)(void*), void* arg, int mode);
void detachInterrupt(uint8_t pin);
void noInterrupts();
void interrupts();
long random(long howBig);
long random(long howSmall, long howBig);
void randomSeed(unsigned long seed);
uint32_t esp_random();

template <typename T>
T constrain(T v, T lo, T hi) {
  return v < lo ? lo : (v > hi ? hi : v);
}
inline long map(long x, long inMin, long inMax, long outMin, long outMax) {
  return (x - inMin) * (outMax - outMin) / (inMax - inMin) + outMin;
}

void configTzTime(const char* tz, const char* server1, const char* server2 = nullptr,
                  const char* server3 = nullptr);

class EspClass {
 public:
  void restart();
  uint32_t getFreeHeap();
};
extern EspClass ESP;

typedef int portMUX_TYPE;
#define portMUX_INITIALIZER_UNLOCKED 0
#define portENTER_CRITICAL(m) ((void)(m))
#define portEXIT_CRITICAL(m) ((void)(m))

// FreeRTOS: a task runs once, gHttpLatencyMs after it was created, from
// delay() in the main loop.
typedef int BaseType_t;
typedef void* TaskHandle_t;
#define pdPASS 1
BaseType_t xTaskCreatePinnedToCore(void (*fn)(void*), const char* name, uint32_t stack, void* arg,
                                   unsigned priority, TaskHandle_t* handle, BaseType_t core);
inline void vTaskDelete(TaskHandle_t task) {
  (void)task;
}

#include "HardwareSerial.h"
#include "WString.h"
