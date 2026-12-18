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

static const int MAX_PROFILES = 8;      // user can add / delete profiles
static const int PRESET_COUNT = 3;      // Arcade, NES, Atari

struct Settings {
    uint16_t magic;
    uint8_t  active;
    uint8_t  count;                // how many profiles are in use (1..MAX_PROFILES)
    Profile  prof[MAX_PROFILES];
    uint16_t calMin, calMax;   // knob calibration in mV
    uint8_t  brightness;       // 1..5
    uint8_t  volume;           // 0..5 (0 = mute)
    uint8_t  theme;            // index into THEMES
    uint8_t  dim;              // index into DIM_SECS
    uint8_t  mascotAnim;       // 0/1 extra animation
    uint8_t  padDevice;        // 1 = also expose a gamepad (needs re-pair to change)
    char     btName[20];
};

// Layout used by v1.5.1 (3 fixed profiles). Only read when upgrading.
struct SettingsV7 {
    uint16_t magic;
    uint8_t  active;
    Profile  prof[3];
    uint16_t calMin, calMax;
    uint8_t  brightness, volume, theme, dim, mascotAnim, padDevice;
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

static const uint16_t SETTINGS_MAGIC = 0x5B08;
static const uint16_t DIM_SECS[] = { 0, 30, 60, 120, 300 };
static const char* const DIM_NAMES[] = { "Never", "30 s", "1 min", "2 min", "5 min" };
static const int THEME_COUNT = 4;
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
    s.count = PRESET_COUNT;
    for (int i = 0; i < PRESET_COUNT; i++) s.prof[i] = presetProfile(i);
    s.calMin = 40; s.calMax = 2460;
    s.brightness = 4; s.volume = 2; s.theme = 0; s.dim = 2; s.mascotAnim = 1; s.padDevice = 0;
    strcpy(s.btName, "Spinny");
}

// Copies the settings that every version has in common.
template <class Old> inline void copyCommon(Settings& s, const Old& o) {
    s.calMin = o.calMin; s.calMax = o.calMax;
    s.brightness = o.brightness; s.volume = o.volume; s.theme = o.theme;
    s.dim = o.dim; s.mascotAnim = o.mascotAnim; s.padDevice = o.padDevice;
    memcpy(s.btName, o.btName, sizeof(s.btName));
}

inline void loadSettings(Settings& s) {
    static uint8_t raw[sizeof(Settings) + sizeof(SettingsV6)];
    Preferences p;
    p.begin("spinny", true);
    size_t n = p.getBytes("cfg", raw, sizeof(raw));
    p.end();

    uint16_t magic = 0;
    if (n >= sizeof(magic)) memcpy(&magic, raw, sizeof(magic));
    bool upgraded = false;
    if (n == sizeof(Settings) && magic == SETTINGS_MAGIC) {
        memcpy(&s, raw, sizeof(s));
    } else if (n == sizeof(SettingsV7) && magic == 0x5B07) {
        // v1.5.1: Arcade, NES, Atari -> same three, now editable
        SettingsV7 o; memcpy(&o, raw, sizeof(o));
        memset(&s, 0, sizeof(s));
        s.count = 3;
        for (int i = 0; i < 3; i++) s.prof[i] = o.prof[i];
        s.active = o.active < 3 ? o.active : 0;
        copyCommon(s, o);
        upgraded = true;
    } else if (n == sizeof(SettingsV6)) {
        // v1.0-v1.5 (4 profiles), keeping everything the user tuned
        SettingsV6 o; memcpy(&o, raw, sizeof(o));
        for (auto& q : o.prof) q.name[sizeof(q.name) - 1] = 0;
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
            s.count = 3;
            s.prof[0] = arcade; s.prof[1] = nes; s.prof[2] = atari;
            s.active = o.active;
            copyCommon(s, o);
            upgraded = true;
        } else defaultSettings(s);
    } else {
        defaultSettings(s);
    }
    s.magic = SETTINGS_MAGIC;
    if (s.count < 1 || s.count > MAX_PROFILES) { s.count = PRESET_COUNT; for (int i = 0; i < PRESET_COUNT; i++) s.prof[i] = presetProfile(i); }
    // Validate before the UI uses persisted values as array indices.
    s.btName[sizeof(s.btName) - 1] = 0;
    if (!s.btName[0]) strcpy(s.btName, "Spinny");
    if (s.theme >= THEME_COUNT) s.theme = 0;
    if (s.dim >= DIM_COUNT) s.dim = 2;
    if (s.brightness < 1 || s.brightness > 5) s.brightness = 4;
    if (s.volume > 5) s.volume = 2;
    if (s.padDevice > 1) s.padDevice = 0;
    for (int i = 0; i < s.count; ++i) {
        Profile& q = s.prof[i];
        q.name[sizeof(q.name) - 1] = 0;
        if (q.mode >= OUT_COUNT || (q.mode == OUT_GAMEPAD && !s.padDevice)) q.mode = OUT_MOUSE;
        if (q.fire >= FIRE_COUNT || (q.fire == FIRE_PAD_A && q.mode != OUT_GAMEPAD)) q.fire = FIRE_MOUSE_L;
        if (q.mode == OUT_GAMEPAD) {
            if (q.sens < 20 || q.sens > 100) q.sens = 100;
        } else if (q.sens < 25 || q.sens > 8000) q.sens = 600;
        if (q.smooth > 10) q.smooth = 4;
        if (q.jitter > 40) q.jitter = 6;
    }
    if (s.active >= s.count) s.active = 0;
    if (s.calMax <= s.calMin + 200) { s.calMin = 40; s.calMax = 2460; }
    if (upgraded) { Preferences w; w.begin("spinny", false); w.putBytes("cfg", &s, sizeof(s)); w.end(); }
}

// What "Reset profile" goes back to: the matching preset by name, or Arcade's values for custom ones.
inline Profile resetProfileFor(const Profile& cur) {
    for (int i = 0; i < PRESET_COUNT; i++) {
        Profile p = presetProfile(i);
        if (!strcmp(p.name, cur.name)) return p;
    }
    Profile p = presetProfile(0);
    strlcpy(p.name, cur.name, sizeof(p.name));
    return p;
}

inline void saveSettings(const Settings& s) {
    Preferences p;
    p.begin("spinny", false);
    p.putBytes("cfg", &s, sizeof(s));
    p.end();
}
