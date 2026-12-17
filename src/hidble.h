#pragma once
// Bluetooth LE HID: one device that is a mouse + keyboard + gamepad at once,
// so switching modes never needs re-pairing.
#include <Arduino.h>

namespace hid {
void begin(const char* name, bool withGamepad);
bool connected();
bool ready();               // connected AND encrypted: reports can flow
uint32_t linkSecs();        // seconds since connect (0 if none)
void maintain();            // call often from the UI loop
bool advertising();
void ensureAdvertising();   // restarts advertising if it stopped while not connected
const char* address();     // "AA:BB:CC:DD:EE:FF"
uint8_t bondCount();
void forgetAll();
void setBattery(uint8_t pct);

bool mouse(uint8_t buttons, int8_t dx, int8_t dy);
bool keyboard(uint8_t modifiers, const uint8_t keys[6]);
bool gamepad(uint16_t buttons, int16_t x, int16_t y);
}
