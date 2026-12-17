#include "hidble.h"
#include <NimBLEDevice.h>
#include <NimBLEHIDDevice.h>

namespace {

// Report IDs: 1 mouse, 2 keyboard, 3 gamepad
const uint8_t REPORT_MAP[] = {
    // ---- Mouse ----
    0x05, 0x01, 0x09, 0x02, 0xA1, 0x01, 0x85, 0x01,
    0x09, 0x01, 0xA1, 0x00,
    0x05, 0x09, 0x19, 0x01, 0x29, 0x03, 0x15, 0x00, 0x25, 0x01,
    0x95, 0x03, 0x75, 0x01, 0x81, 0x02,
    0x95, 0x01, 0x75, 0x05, 0x81, 0x03,
    0x05, 0x01, 0x09, 0x30, 0x09, 0x31, 0x09, 0x38,
    0x15, 0x81, 0x25, 0x7F, 0x75, 0x08, 0x95, 0x03, 0x81, 0x06,
    0xC0, 0xC0,
    // ---- Keyboard ----
    0x05, 0x01, 0x09, 0x06, 0xA1, 0x01, 0x85, 0x02,
    0x05, 0x07, 0x19, 0xE0, 0x29, 0xE7, 0x15, 0x00, 0x25, 0x01,
    0x75, 0x01, 0x95, 0x08, 0x81, 0x02,
    0x95, 0x01, 0x75, 0x08, 0x81, 0x01,
    0x95, 0x06, 0x75, 0x08, 0x15, 0x00, 0x25, 0x73,
    0x05, 0x07, 0x19, 0x00, 0x29, 0x73, 0x81, 0x00,
    0xC0,
};
const uint8_t PAD_MAP[] = {
    // ---- Gamepad: 16 buttons, X/Y 16-bit absolute ----
    0x05, 0x01, 0x09, 0x05, 0xA1, 0x01, 0x85, 0x03,
    0x05, 0x09, 0x19, 0x01, 0x29, 0x10, 0x15, 0x00, 0x25, 0x01,
    0x75, 0x01, 0x95, 0x10, 0x81, 0x02,
    0x05, 0x01, 0x09, 0x30, 0x09, 0x31,
    0x16, 0x01, 0x80, 0x26, 0xFF, 0x7F,          // -32767..32767
    0x75, 0x10, 0x95, 0x02, 0x81, 0x02,
    0xC0,
};

NimBLEServer*         gServer = nullptr;
NimBLEHIDDevice*      gHid    = nullptr;
NimBLECharacteristic* gMouse  = nullptr;
NimBLECharacteristic* gKeys   = nullptr;
NimBLECharacteristic* gPad    = nullptr;

volatile uint16_t gConn      = BLE_HS_CONN_HANDLE_NONE;
volatile bool     gEncrypted = false;
volatile uint32_t gConnAt    = 0;
bool gAskedSecurity = false, gParamsSet = false;

class ServerCB : public NimBLEServerCallbacks {
    void onConnect(NimBLEServer*, NimBLEConnInfo& ci) override {
        gConn = ci.getConnHandle();
        gEncrypted = ci.isEncrypted();
        gConnAt = millis();
        gAskedSecurity = false; gParamsSet = false;
    }
    void onDisconnect(NimBLEServer*, NimBLEConnInfo&, int) override {
        gConn = BLE_HS_CONN_HANDLE_NONE;
        gEncrypted = false;
    }
    void onAuthenticationComplete(NimBLEConnInfo& ci) override {
        if (ci.isEncrypted()) gEncrypted = true;
    }
};
ServerCB gServerCB;

// Send the report straight to the connected PC.
// (The plain notify() only reaches peers the stack thinks are subscribed, and it sends
//  whatever value is current when the radio gets to it, so quick reports could overwrite
//  each other and, after a reconnect, nothing at all might go out.)
bool send(NimBLECharacteristic* c, const uint8_t* data, size_t len) {
    uint16_t h = gConn;
    if (!c || h == BLE_HS_CONN_HANDLE_NONE || !gEncrypted) return false;
    c->setValue(data, len);                 // keeps reads by the PC consistent
    return c->notify(data, len, h);
}

}  // namespace

namespace hid {

void begin(const char* name, bool withGamepad) {
    NimBLEDevice::init(name);
    NimBLEDevice::setPower(9);                         // dBm, max for ESP32-S3
    NimBLEDevice::setSecurityAuth(true, false, true);  // bond, "just works", secure connections
    NimBLEDevice::setSecurityIOCap(BLE_HS_IO_NO_INPUT_OUTPUT);

    gServer = NimBLEDevice::createServer();
    gServer->setCallbacks(&gServerCB, false);
    gServer->advertiseOnDisconnect(true);

    gHid   = new NimBLEHIDDevice(gServer);
    gMouse = gHid->getInputReport(1);
    gKeys  = gHid->getInputReport(2);
    gPad   = withGamepad ? gHid->getInputReport(3) : nullptr;

    gHid->setManufacturer("Spinny DIY");
    gHid->setPnp(0x02, 0x303A, 0x5350, 0x0100);
    gHid->setHidInfo(0x00, 0x01);
    static uint8_t map[sizeof(REPORT_MAP) + sizeof(PAD_MAP)];
    size_t len = sizeof(REPORT_MAP);
    memcpy(map, REPORT_MAP, len);
    if (withGamepad) { memcpy(map + len, PAD_MAP, sizeof(PAD_MAP)); len += sizeof(PAD_MAP); }
    gHid->setReportMap(map, len);
    gHid->setBatteryLevel(100);
    gServer->start();

    NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
    adv->setAppearance(0x03C2);                        // HID mouse: Windows 11 'Default' discovery lists mice/keyboards
    adv->addServiceUUID(gHid->getHidService()->getUUID());
    adv->setName(name);
    adv->enableScanResponse(true);
    adv->start();
}

bool connected() { return gServer && gServer->getConnectedCount() > 0; }

bool ready() { return connected() && gEncrypted; }

uint32_t linkSecs() { return connected() ? (millis() - gConnAt) / 1000 : 0; }

void maintain() {
    if (!connected()) return;
    uint16_t h = gConn;
    if (h == BLE_HS_CONN_HANDLE_NONE) return;
    // A paired PC normally encrypts the link itself right away; if it hasn't, ask it to.
    if (!gEncrypted && !gAskedSecurity && millis() - gConnAt > 3000) {
        gAskedSecurity = true;
        NimBLEDevice::startSecurity(h);
    }
    // Ask for a short connection interval (7.5-15 ms) for smoother movement.
    if (gEncrypted && !gParamsSet && millis() - gConnAt > 1500) {
        gParamsSet = true;
        gServer->updateConnParams(h, 6, 12, 0, 300);
    }
}

bool advertising() { return gServer && NimBLEDevice::getAdvertising()->isAdvertising(); }

void ensureAdvertising() {
    if (!gServer || connected()) return;
    NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
    if (!adv->isAdvertising()) adv->start();
}

const char* address() {
    static char buf[20] = "";
    if (!buf[0] && gServer) snprintf(buf, sizeof(buf), "%s", NimBLEDevice::getAddress().toString().c_str());
    return buf;
}

uint8_t bondCount() { return (uint8_t)NimBLEDevice::getNumBonds(); }

void forgetAll() { NimBLEDevice::deleteAllBonds(); }

void setBattery(uint8_t pct) {
    if (gHid) gHid->setBatteryLevel(pct, connected());
}

bool mouse(uint8_t buttons, int8_t dx, int8_t dy) {
    uint8_t r[4] = { buttons, (uint8_t)dx, (uint8_t)dy, 0 };
    return send(gMouse, r, sizeof(r));
}

bool keyboard(uint8_t modifiers, const uint8_t keys[6]) {
    uint8_t r[8] = { modifiers, 0, keys[0], keys[1], keys[2], keys[3], keys[4], keys[5] };
    return send(gKeys, r, sizeof(r));
}

bool gamepad(uint16_t buttons, int16_t x, int16_t y) {
    uint8_t r[6] = { (uint8_t)(buttons & 0xFF), (uint8_t)(buttons >> 8),
                     (uint8_t)(x & 0xFF), (uint8_t)((uint16_t)x >> 8),
                     (uint8_t)(y & 0xFF), (uint8_t)((uint16_t)y >> 8) };
    return send(gPad, r, sizeof(r));
}

}  // namespace hid
