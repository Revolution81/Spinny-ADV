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

static const int NUM_PROFILES = 3;   // Arcade, NES, Atari (any of them can act as arrow keys)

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

// Layout used by v1.0-v1.5, which had 4 profiles. Only read when upgrading.
struct SettingsV6 {
    uint16_t magic;
    uint8_t  active;
    Profile  prof[4];
    uint16_t calMin, calMax;
    uint8_t  brightness, volume, theme, dim, mascotAnim, padDevice;
    char     btName[20];
};

static const uint16_t SETTINGS_MAGIC = 0x5B07;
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
    static uint8_t raw[sizeof(SettingsV6) > sizeof(Settings) ? sizeof(SettingsV6) : sizeof(Settings)];
    Preferences p;
    p.begin("spinny", true);
    size_t n = p.getBytes("cfg", raw, sizeof(raw));
    p.end();

    if (n == sizeof(Settings) && ((Settings*)raw)->magic == SETTINGS_MAGIC) {
        memcpy(&s, raw, sizeof(s));
    } else if (n == sizeof(SettingsV6)) {
        // Upgrade from v1.0-v1.5 (4 profiles), keeping everything the user tuned.
        SettingsV6 o;
        memcpy(&o, raw, sizeof(o));
        bool ok = true;
        if (o.magic == 0x5B04) {                 // v1.3: knob direction was flipped in v1.4
            for (auto& q : o.prof) q.invert = 0;
            o.magic = 0x5B05;
        }
        Profile arcade, nes, atari;
        if (o.magic == 0x5B05) {                 // v1.4: MAME, RA Arcade, RA NES, Arrows
            arcade = o.prof[0]; if (!strcmp(arcade.name, "MAME"))   strcpy(arcade.name, "Arcade");
            nes    = o.prof[2]; if (!strcmp(nes.name, "RA NES"))    strcpy(nes.name, "NES");
            atari  = presetProfile(2);
            static const uint8_t remap[4] = { 0, 0, 1, 0 };
            o.active = remap[o.active & 3];
        } else if (o.magic == 0x5B06) {          // v1.5: Arcade, NES, Atari, Arrows
            arcade = o.prof[0]; nes = o.prof[1]; atari = o.prof[2];
            if (o.active > 2) o.active = 0;
        } else ok = false;

        if (ok) {
            memset(&s, 0, sizeof(s));
            s.magic = SETTINGS_MAGIC;
            s.active = o.active;
            s.prof[0] = arcade; s.prof[1] = nes; s.prof[2] = atari;
            s.calMin = o.calMin; s.calMax = o.calMax;
            s.brightness = o.brightness; s.volume = o.volume; s.theme = o.theme;
            s.dim = o.dim; s.mascotAnim = o.mascotAnim; s.padDevice = o.padDevice;
            memcpy(s.btName, o.btName, sizeof(s.btName));
            Preferences w; w.begin("spinny", false); w.putBytes("cfg", &s, sizeof(s)); w.end();
        } else defaultSettings(s);
    } else {
        defaultSettings(s);
    }
    if (s.active >= NUM_PROFILES) s.active = 0;
    if (s.calMax <= s.calMin + 200) { s.calMin = 40; s.calMax = 2460; }
}

inline void saveSettings(const Settings& s) {
    Preferences p;
    p.begin("spinny", false);
    p.putBytes("cfg", &s, sizeof(s));
    p.end();
}
