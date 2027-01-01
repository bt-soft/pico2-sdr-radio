#pragma once

#include <cstdint>

enum PinStatus { LOW = 0, HIGH = 1 };
constexpr uint8_t INPUT = 0;
constexpr uint8_t INPUT_PULLUP = 1;

#define constrain(value, low, high) ((value) < (low) ? (low) : ((value) > (high) ? (high) : (value)))

void pinMode(uint8_t pin, uint8_t mode);
int digitalRead(uint8_t pin);
unsigned long millis();
