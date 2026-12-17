#pragma once
// Settings, profiles and presets — stored in flash (NVS) so they survive power-off.
#include <Arduino.h>
#include <Preferences.h>

enum OutMode : uint8_t { OUT_MOUSE = 0, OUT_GAMEPAD, OUT_KEYS, OUT_COUNT };
enum FireMap : uint8_t { FIRE_MOUSE_L = 0, FIRE_MOUSE_R, FIRE_PAD_A, FIRE_KEY_SPACE,
                         FIRE_KEY_LCTRL, FIRE_KEY_Z, FIRE_KEY_X, FIRE_COUNT };

static const char* const OUT_NAMES[OUT_COUNT]   = { "Mouse spinner", "Gamepad paddle", "Arrow keys" };
static const char* const OUT_SHORT[OUT_COUNT]   = { "MOUSE", "PADDLE", "KEYS" };
static const char* const FIRE_NAMES[FIRE_COUNT] = { "Mouse left", "Mouse right", "Pad button A",
                                                    "Space", "Left Ctrl", "Z key", "X key" };

struct Profile {
    char     name[12];
    uint8_t  mode;       // OutMode
    uint16_t sens;       // mouse/keys: counts per full knob sweep. gamepad: % of sweep used
    uint8_t  invert;     // 0/1
    uint8_t  smooth;     // 0..10
    uint8_t  jitter;     // mV dead-band 0..40
    uint8_t  edgeSync;   // push against the wall at the knob's end stops
    uint8_t  fire;       // FireMap
    uint8_t  axis;       // mouse: 0 = horizontal, 1 = vertical
    uint8_t  passthru;   // Cardputer keys act as a PC keyboard
};

static const int NUM_PROFILES = 4;

struct Settings {
    uint16_t magic;
    uint8_t  active;
    Profile  prof[NUM_PROFILES];
    uint16_t calMin, calMax;   // knob calibration in mV
    uint8_t  brightness;       // 1..5
    uint8_t  volume;           // 0..5 (0 = mute)
    uint8_t  theme;            // index into THEMES
    uint8_t  dim;              // index into DIM_SECS
    uint8_t  mascotAnim;       // 0/1 extra animation
    uint8_t  padDevice;        // 1 = also expose a gamepad (needs re-pair to change)
    char     btName[20];
};

static const uint16_t SETTINGS_MAGIC = 0x5B06;
static const uint16_t DIM_SECS[] = { 0, 30, 60, 120, 300 };
static const char* const DIM_NAMES[] = { "Never", "30 s", "1 min", "2 min", "5 min" };
static const int DIM_COUNT = 5;

inline Profile presetProfile(int i) {
    Profile p{};
    switch (i) {
        default:
        case 0: strcpy(p.name, "Arcade");  p.mode = OUT_MOUSE; p.sens = 900;  p.fire = FIRE_MOUSE_L;   break;  // MAME + RetroArch arcade cores
        case 1: strcpy(p.name, "NES");     p.mode = OUT_MOUSE; p.sens = 450;  p.fire = FIRE_MOUSE_L;   break;  // Arkanoid (Vaus) controller
        case 2: strcpy(p.name, "Atari");   p.mode = OUT_MOUSE; p.sens = 1600; p.fire = FIRE_MOUSE_L;   break;  // 2600 paddles: Kaboom, Breakout...
        case 3: strcpy(p.name, "Arrows");  p.mode = OUT_KEYS;  p.sens = 120;  p.fire = FIRE_KEY_SPACE; break;
    }
    p.invert = 0; p.smooth = 4; p.jitter = 6; p.edgeSync = 1; p.axis = 0; p.passthru = 1;
    return p;
}

inline void defaultSettings(Settings& s) {
    memset(&s, 0, sizeof(s));
    s.magic = SETTINGS_MAGIC;
    s.active = 0;
    for (int i = 0; i < NUM_PROFILES; i++) s.prof[i] = presetProfile(i);
    s.calMin = 40; s.calMax = 2460;
    s.brightness = 4; s.volume = 2; s.theme = 0; s.dim = 2; s.mascotAnim = 1; s.padDevice = 0;
    strcpy(s.btName, "Spinny");
}

inline void loadSettings(Settings& s) {
    Preferences p;
    p.begin("spinny", true);
    size_t n = p.getBytes("cfg", &s, sizeof(s));
    p.end();
    if (n == sizeof(s) && s.magic == 0x5B04) {
        // v1.3 -> v1.4: knob direction was flipped in firmware, so clear old "Reversed" flags
        for (auto& p : s.prof) p.invert = 0;
        s.magic = 0x5B05;
    }
    if (n == sizeof(s) && s.magic == 0x5B05) {
        // v1.4 -> v1.5: profiles become Arcade / NES / Atari / Arrows.
        // Keep what the user tuned: old MAME -> Arcade, old RA NES -> NES, Arrows stays.
        Profile old[NUM_PROFILES];
        memcpy(old, s.prof, sizeof(old));
        s.prof[0] = old[0]; if (!strcmp(old[0].name, "MAME"))   strcpy(s.prof[0].name, "Arcade");
        s.prof[1] = old[2]; if (!strcmp(old[2].name, "RA NES")) strcpy(s.prof[1].name, "NES");
        s.prof[2] = presetProfile(2);
        s.prof[3] = old[3];
        static const uint8_t remap[NUM_PROFILES] = { 0, 0, 1, 3 };
        s.active = remap[s.active % NUM_PROFILES];
        s.magic = SETTINGS_MAGIC;
        Preferences w; w.begin("spinny", false); w.putBytes("cfg", &s, sizeof(s)); w.end();
    }
    if (n != sizeof(s) || s.magic != SETTINGS_MAGIC) defaultSettings(s);
    if (s.active >= NUM_PROFILES) s.active = 0;
    if (s.calMax <= s.calMin + 200) { s.calMin = 40; s.calMax = 2460; }
}

inline void saveSettings(const Settings& s) {
    Preferences p;
    p.begin("spinny", false);
    p.putBytes("cfg", &s, sizeof(s));
    p.end();
}
