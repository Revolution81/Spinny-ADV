#pragma once
// Bluetooth LE HID: one device that is a mouse + keyboard + gamepad at once,
// so switching modes never needs re-pairing.
#include <Arduino.h>

namespace hid {
void begin(const char* name, bool withGamepad);
bool connected();
bool advertising();
void ensureAdvertising();   // restarts advertising if it stopped while not connected
const char* address();     // "AA:BB:CC:DD:EE:FF"
uint8_t bondCount();
void forgetAll();
void setBattery(uint8_t pct);

void mouse(uint8_t buttons, int8_t dx, int8_t dy);
void keyboard(uint8_t modifiers, const uint8_t keys[6]);
void gamepad(uint16_t buttons, int16_t x, int16_t y);
}
