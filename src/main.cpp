/*
  Spinny — Cardputer ADV + M5Stack Angle Unit (U005) Bluetooth spinner controller.

  Plug the Angle Unit into the Cardputer's Grove port (its knob signal is on the
  white wire = GPIO1). The Cardputer appears on your PC as "Spinny": a Bluetooth
  mouse + keyboard + gamepad. Turning the knob drives the paddle.

  Play-mode keys
    Space / G0 button   Fire (configurable: mouse button, pad A, Space, Ctrl, Z, X)
    other keys          sent to the PC as a keyboard (Enter = start in RetroArch,
                        5 = coin and 1 = start in MAME, Fn+` = Esc, Fn+1..= = F1..F12)
    OPT (tap)           open settings
    OPT + ; / .         sensitivity up / down
    OPT + , / /         previous / next profile
    OPT + 1..8          jump to profile 1..8
    OPT + i             invert direction
    FN (hold alone)     clutch: knob moves are not sent (re-centre the knob)
*/
#include <M5Cardputer.h>
#include "driver/gpio.h"
#include "esp_ota_ops.h"
#include "esp_partition.h"
#include "settings.h"
#include "hidble.h"
#include "ui.h"
#include "match.h"

// ---------------------------------------------------------------- config
static const int      POT_PIN     = 1;     // G1, white Grove wire
static const uint32_t OUT_TICK_MS = 8;     // HID report rate ~125 Hz
static const uint8_t  BRIGHT[5]   = { 30, 70, 120, 180, 255 };
static const uint8_t  VOLUME[6]   = { 0, 40, 80, 130, 190, 255 };

Settings S;

// ---------------------------------------------------------------- shared state (UI <-> knob task)
static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
static volatile float sRawMv   = 0;     // filtered knob voltage
static volatile float sPos     = 0.5f;  // calibrated 0..1
static volatile float sSpeed   = 0;     // sweeps / s
static volatile bool  sPresent = false;
static volatile bool  sClutch  = false;
static volatile bool  sFire    = false;
static volatile bool  sPaused  = true;  // no output while in menus / splash
static volatile bool  sResetOut = true; // ask task to resync + release everything
static Match paddle;
static void cancelMatch() {
    portENTER_CRITICAL(&mux);
    paddle.cancel();
    portEXIT_CRITICAL(&mux);
}
static uint8_t sPassMods = 0;
static uint8_t sPassKeys[6] = { 0 };

// ---------------------------------------------------------------- knob helpers
static float readMv(int n = 8) {
    uint32_t s = 0;
    for (int i = 0; i < n; i++) s += analogReadMilliVolts(POT_PIN);
    return (float)s / n;
}

// A floating pin follows the internal pull resistors rail-to-rail; a pot wiper doesn't.
static bool probeKnob() {
    gpio_set_pull_mode((gpio_num_t)POT_PIN, GPIO_PULLUP_ONLY);
    delayMicroseconds(400);
    float up = readMv(4);
    gpio_set_pull_mode((gpio_num_t)POT_PIN, GPIO_PULLDOWN_ONLY);
    delayMicroseconds(400);
    float down = readMv(4);
    gpio_set_pull_mode((gpio_num_t)POT_PIN, GPIO_FLOATING);
    delayMicroseconds(400);
    return (up - down) < 900;
}

static float calPos(float mv) {
    float p = (mv - S.calMin) / float(max(200, S.calMax - S.calMin));
    // The Angle Unit's voltage falls as you turn clockwise, so flip it:
    // 0 = fully counter-clockwise (left), 1 = fully clockwise (right).
    return 1.0f - constrain(p, 0.0f, 1.0f);
}

static uint8_t fireKeyCode(uint8_t f) {
    switch (f) {
        case FIRE_KEY_SPACE: return 0x2C;
        case FIRE_KEY_Z:     return 0x1D;
        case FIRE_KEY_X:     return 0x1B;
        default:             return 0;
    }
}

// ---------------------------------------------------------------- knob + HID task
static void knobTask(void*) {
    analogSetPinAttenuation(POT_PIN, ADC_11db);
    float filt = readMv(16), hyst = filt;
    bool present = probeKnob();
    sPresent = present;
    uint32_t lastProbe = millis(), lastOut = millis(), lastPadSend = 0;
    float lastOutPos = calPos(hyst), lastSpeedPos = lastOutPos, speed = 0;
    uint32_t lastSpeedT = millis();
    float acc = 0;
    uint8_t lastBtn = 0, lastMods = 0, lastKeys[6] = { 0 };
    int16_t lastPadX = 0; uint16_t lastPadBtn = 0;
    int tapPhase = 0; uint8_t tapKey = 0;
    uint8_t lastMode = 255;

    for (;;) {
        uint32_t now = millis();

        // --- presence probe (only when idle so play isn't disturbed)
        if (now - lastProbe > (present ? 2500u : 700u) && fabsf(speed) < 0.05f) {
            lastProbe = now;
            bool p = probeKnob();
            // Preserve the dead band across idle probes to avoid a phantom step.
            if (p != present) { filt = hyst = readMv(16); present = p; lastOutPos = calPos(hyst); acc = 0; }
            sPresent = present;
        }

        // --- read + filter
        const Profile& P = S.prof[S.active];
        float mv = readMv(8);
        float alpha = 1.0f - P.smooth * 0.085f;           // smooth 0..10 -> alpha 1..0.15
        filt += alpha * (mv - filt);
        float db = P.jitter;
        if (filt > hyst + db) hyst = filt - db;
        else if (filt < hyst - db) hyst = filt + db;
        float pos = present ? calPos(hyst) : 0.5f;
        sRawMv = filt;
        sPos = pos;

        // speed estimate (for the UI + probe gating)
        if (now - lastSpeedT >= 40) {
            float inst = (pos - lastSpeedPos) * 1000.0f / (now - lastSpeedT);
            speed += 0.4f * (inst - speed);
            lastSpeedPos = pos; lastSpeedT = now;
            sSpeed = speed;
        }

        // --- HID output tick
        if (now - lastOut >= OUT_TICK_MS) {
            lastOut = now;
            bool reset = sResetOut || P.mode != lastMode;
            if (reset) {
                sResetOut = false;
                lastMode = P.mode;
                acc = 0; tapPhase = 0; tapKey = 0;
                lastOutPos = pos;
                uint8_t z[6] = { 0 };
                hid::mouse(0, 0, 0); hid::keyboard(0, z); hid::gamepad(0, 0, 0);
                lastBtn = 0; lastMods = 0; memset(lastKeys, 0, 6); lastPadX = 0; lastPadBtn = 0;
            }

            // Match-paddle helper: send queued counts (works while the menu is open)
            bool ready = hid::ready();
            portENTER_CRITICAL(&mux);
            if (!ready && paddle.phase != Match::Idle) paddle.cancel();
            auto report = paddle.next();
            portEXIT_CRITICAL(&mux);
            if (report.delta) {
                int c = report.delta;
                if (hid::mouse(0, P.axis ? 0 : c, P.axis ? c : 0)) {
                    portENTER_CRITICAL(&mux);
                    paddle.sent(report);
                    portEXIT_CRITICAL(&mux);
                }
                lastOutPos = pos;
            } else if (!sPaused && ready) {
                float dpos = pos - lastOutPos;
                lastOutPos = pos;
                bool clutch = sClutch || !present;
                float dir = P.invert ? -1.0f : 1.0f;
                bool fire = sFire;

                uint8_t mods; uint8_t keys[6];
                portENTER_CRITICAL(&mux);
                mods = sPassMods; memcpy(keys, sPassKeys, 6);
                portEXIT_CRITICAL(&mux);
                auto addKey = [&](uint8_t k) {
                    if (!k) return;
                    for (int i = 0; i < 6; i++) if (keys[i] == k) return;
                    for (int i = 0; i < 6; i++) if (!keys[i]) { keys[i] = k; return; }
                };

                if (P.mode == OUT_MOUSE || P.mode == OUT_KEYS) {
                    if (clutch) { acc = 0; } else {
                        acc += dpos * P.sens * dir;
                        if (P.edgeSync) {   // hold the paddle against the wall at the end stops
                            float step = max(1.0f, P.sens / 150.0f);
                            if (pos <= 0.01f) acc -= step * dir;
                            if (pos >= 0.99f) acc += step * dir;
                        }
                    }
                }

                if (P.mode == OUT_MOUSE) {
                    if (fabsf(acc) > 2000) acc = copysignf(2000, acc);   // cap the backlog, never throw movement away
                    int mv8 = constrain((int)acc, -127, 127);
                    uint8_t btn = 0;
                    if (fire && P.fire == FIRE_MOUSE_L) btn |= 1;
                    if (fire && P.fire == FIRE_MOUSE_R) btn |= 2;
                    if (mv8 || btn != lastBtn) {
                        if (hid::mouse(btn, P.axis ? 0 : mv8, P.axis ? mv8 : 0)) {   // only count it if it went out
                            acc -= mv8;
                            lastBtn = btn;
                        }
                    }
                } else if (P.mode == OUT_KEYS) {
                    if (fabsf(acc) > 60) acc = copysignf(60, acc);
                    if (tapPhase == 0 && fabsf(acc) >= 1) {
                        tapKey = acc > 0 ? 0x4F : 0x50;        // Right / Left arrow
                        acc -= acc > 0 ? 1 : -1;
                        tapPhase = 1;
                    } else if (tapPhase == 1) {
                        tapKey = 0; tapPhase = 0;
                    }
                    addKey(tapKey);
                    uint8_t btn = (fire && P.fire == FIRE_MOUSE_L) ? 1 : (fire && P.fire == FIRE_MOUSE_R) ? 2 : 0;
                    if (btn != lastBtn && hid::mouse(btn, 0, 0)) lastBtn = btn;
                } else {  // GAMEPAD paddle (absolute)
                    float range = constrain(P.sens, 20, 100) / 100.0f;
                    float x = (pos - 0.5f) / (range / 2) * dir;
                    int16_t px = (int16_t)(constrain(x, -1.0f, 1.0f) * 32767);
                    if (clutch) px = lastPadX;
                    uint16_t pb = (fire && P.fire == FIRE_PAD_A) ? 1 : 0;
                    if (abs(px - lastPadX) > 40 || pb != lastPadBtn || now - lastPadSend > 250) {
                        if (hid::gamepad(pb, px, 0)) { lastPadX = px; lastPadBtn = pb; lastPadSend = now; }
                    }
                    uint8_t btn = (fire && P.fire == FIRE_MOUSE_L) ? 1 : (fire && P.fire == FIRE_MOUSE_R) ? 2 : 0;
                    if (btn != lastBtn && hid::mouse(btn, 0, 0)) lastBtn = btn;
                }

                // fire as a keyboard key?
                if (fire) {
                    if (P.fire == FIRE_KEY_LCTRL) mods |= 0x01;
                    addKey(fireKeyCode(P.fire));
                }
                if (mods != lastMods || memcmp(keys, lastKeys, 6) != 0) {
                    if (hid::keyboard(mods, keys)) { lastMods = mods; memcpy(lastKeys, keys, 6); }
                }
            } else {
                lastOutPos = pos;
                acc = 0;
            }
        }
        vTaskDelay(1);
    }
}

// ---------------------------------------------------------------- sound
static void sfx(int kind) {
    if (!S.volume) return;
    auto& sp = M5Cardputer.Speaker;
    switch (kind) {
        case 0: sp.tone(1800, 25); break;                                             // click
        case 1: sp.tone(1320, 70); sp.tone(1760, 70, -1, false); sp.tone(2640, 120, -1, false); break; // connect
        case 2: sp.tone(880, 90); sp.tone(660, 90, -1, false); sp.tone(440, 160, -1, false); break;    // disconnect
        case 3: sp.tone(1046, 60); sp.tone(1318, 60, -1, false); sp.tone(1568, 60, -1, false);
                sp.tone(2093, 140, -1, false); break;                                   // boot
        case 4: sp.tone(2400, 40); sp.tone(3000, 60, -1, false); break;               // ok
    }
}

static void applyHardware() {
    M5Cardputer.Display.setBrightness(BRIGHT[constrain(S.brightness, 1, 5) - 1]);
    M5Cardputer.Speaker.setVolume(VOLUME[constrain(S.volume, 0, 5)]);
    ui::setTheme(S.theme);
}

// ---------------------------------------------------------------- key edges
// Simple "what was newly pressed this frame" tracking.
struct Keys {
    bool down[128] = { false };     // printable chars
    bool enter = false, back = false, up = false, dn = false, left = false, right = false, opt = false, fn = false, space = false;
};
static Keys kNow, kPrev;

static void readKeys() {
    kPrev = kNow;
    kNow = Keys();
    if (!M5Cardputer.Keyboard.isPressed()) return;
    auto& st = M5Cardputer.Keyboard.keysState();
    for (char c : st.word) kNow.down[(uint8_t)tolower(c) & 0x7F] = true;
    kNow.enter = st.enter;
    kNow.back  = st.backspace || st.esc || st.del || kNow.down['`'];
    kNow.up    = st.up || kNow.down[';'];
    kNow.dn    = st.down || kNow.down['.'];
    kNow.left  = st.left || kNow.down[','];
    kNow.right = st.right || kNow.down['/'];
    kNow.opt   = st.opt;
    kNow.fn    = st.fn;
    kNow.space = st.space;
}
static bool hit(char c) { return kNow.down[(uint8_t)c] && !kPrev.down[(uint8_t)c]; }
#define EDGE(f) (kNow.f && !kPrev.f)

// ---------------------------------------------------------------- app state
enum Screen { SCR_SPLASH, SCR_HOME, SCR_MENU, SCR_CALIB, SCR_TEXT, SCR_CONFIRM, SCR_HELP, SCR_MATCH };
static Screen scr = SCR_SPLASH;
static uint32_t scrSince = 0;
static bool wasConnected = false;
static uint32_t lastActivity = 0;
static bool dimmed = false;
static int battPct = -1;
static bool settingsDirty = false;

static void go(Screen s) { scr = s; scrSince = millis(); }

static void markDirty() { settingsDirty = true; }

static void toastf(const char* fmt, ...) {
    char b[40];
    va_list ap; va_start(ap, fmt); vsnprintf(b, sizeof(b), fmt, ap); va_end(ap);
    ui::toast(b, millis() + 1400);
}

static Profile& prof() { return S.prof[S.active]; }

static void stepSens(int d) {
    Profile& p = prof();
    if (p.mode == OUT_GAMEPAD) p.sens = constrain((int)p.sens + d * 5, 20, 100);
    else {
        int step = max(10, (int)p.sens / 10 / 10 * 10);      // ~10 % per press
        p.sens = constrain((int)p.sens + d * step, 25, 8000);
    }
    markDirty();
}

// ---------------------------------------------------------------- M5Launcher support
// When Spinny is installed by M5Launcher, find the Launcher's app partition so the
// menu can offer "Back to Launcher". Returns nullptr when running stand-alone.
static const esp_partition_t* findLauncher() {
    const esp_partition_t* running = esp_ota_get_running_partition();
    const esp_partition_t* byLabel = nullptr;
    const esp_partition_t* factory = nullptr;
    const esp_partition_t* first   = nullptr;
    esp_partition_iterator_t it = esp_partition_find(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_ANY, NULL);
    while (it) {
        const esp_partition_t* p = esp_partition_get(it);
        it = esp_partition_next(it);            // releases the iterator at the end
        if (!running || p->address == running->address) continue;
        esp_app_desc_t d;
        if (esp_ota_get_partition_description(p, &d) != ESP_OK) continue;   // must hold a valid app
        char l[17]; strlcpy(l, p->label, sizeof(l));
        for (char* c = l; *c; c++) *c = tolower(*c);
        if (strstr(l, "launch") || strstr(d.project_name, "auncher")) { byLabel = p; }
        if (p->subtype == ESP_PARTITION_SUBTYPE_APP_FACTORY) factory = p;
        if (p->address == 0x10000) first = p;
    }
    if (it) esp_partition_iterator_release(it);
    if (byLabel) return byLabel;
    if (factory) return factory;
    return first;   // older Launcher layouts keep the Launcher in the first app slot
}
static const esp_partition_t* launcherPart = nullptr;

static void bootLauncher() {
    if (!launcherPart) return;
    if (settingsDirty) saveSettings(S);
    if (esp_ota_set_boot_partition(launcherPart) == ESP_OK) { delay(100); ESP.restart(); }
}

// ---------------------------------------------------------------- menu
enum ItemId {
    IT_PROFILE, IT_OUTPUT, IT_SENS, IT_DIR, IT_AXIS, IT_SMOOTH, IT_JITTER, IT_EDGE, IT_FIRE, IT_PASS,
    IT_MATCH, IT_CALIB, IT_RENAME_PROF, IT_ADD_PROF, IT_DEL_PROF, IT_RESET_PROF,
    IT_BRIGHT, IT_VOLUME, IT_THEME, IT_DIM, IT_ANIM,
    IT_BTNAME, IT_PADDEV, IT_FORGET, IT_HELP, IT_FACTORY, IT_LAUNCHER, IT_EXIT
};
static int menuSel = 0, menuTop = 0;
static ItemId items[32];
static int itemCount = 0;

static void buildMenu() {
    itemCount = 0;
    auto add = [](ItemId i) { items[itemCount++] = i; };
    add(IT_PROFILE); add(IT_OUTPUT); add(IT_SENS);
    if (prof().mode == OUT_MOUSE) add(IT_MATCH);
    add(IT_DIR);
    if (prof().mode == OUT_MOUSE) add(IT_AXIS);
    add(IT_SMOOTH); add(IT_JITTER);
    if (prof().mode != OUT_GAMEPAD) add(IT_EDGE);
    add(IT_FIRE); add(IT_PASS); add(IT_CALIB);
    add(IT_RENAME_PROF); add(IT_ADD_PROF); add(IT_DEL_PROF); add(IT_RESET_PROF);
    add(IT_BRIGHT); add(IT_VOLUME); add(IT_THEME); add(IT_DIM); add(IT_ANIM);
    add(IT_BTNAME); add(IT_PADDEV); add(IT_FORGET); add(IT_HELP); add(IT_FACTORY);
    if (launcherPart) add(IT_LAUNCHER);
    add(IT_EXIT);
    menuSel = constrain(menuSel, 0, itemCount - 1);
}

static const char* itemLabel(ItemId i) {
    switch (i) {
        case IT_PROFILE: return "Profile";       case IT_OUTPUT: return "Acts as";
        case IT_SENS:    return prof().mode == OUT_GAMEPAD ? "Knob range" : "Sensitivity";
        case IT_DIR:     return "Direction";     case IT_AXIS: return "Spin axis";
        case IT_SMOOTH:  return "Smoothing";     case IT_JITTER: return "Jitter filter";
        case IT_EDGE:    return "Edge sync";     case IT_FIRE: return "Fire button";
        case IT_PASS:    return "Keys to PC";    case IT_CALIB: return "Calibrate knob";
        case IT_MATCH:   return "Match paddle to screen";
        case IT_RENAME_PROF: return "Rename profile"; case IT_RESET_PROF: return "Reset profile";
        case IT_ADD_PROF: return "Add profile";      case IT_DEL_PROF: return "Delete profile";
        case IT_BRIGHT:  return "Brightness";    case IT_VOLUME: return "Sound";
        case IT_THEME:   return "Theme";         case IT_DIM: return "Screen dim";
        case IT_ANIM:    return "Sparkles";      case IT_BTNAME: return "Bluetooth name";
        case IT_FORGET:  return "Forget PCs";    case IT_PADDEV: return "Gamepad device";    case IT_HELP: return "Key guide";
        case IT_FACTORY: return "Factory reset"; case IT_LAUNCHER: return "Back to Launcher"; case IT_EXIT: return "Save & exit";
    }
    return "";
}

static bool itemAdjustable(ItemId i) { return i <= IT_PASS || (i >= IT_BRIGHT && i <= IT_ANIM); }

static void itemValue(ItemId i, char* b, size_t n) {
    Profile& p = prof();
    b[0] = 0;
    switch (i) {
        case IT_PROFILE: snprintf(b, n, "%d/%d %s", S.active + 1, S.count, p.name); break;
        case IT_ADD_PROF: snprintf(b, n, "%d of %d", S.count, MAX_PROFILES); break;
        case IT_DEL_PROF: snprintf(b, n, "%s", S.count > 1 ? p.name : ""); break;
        case IT_OUTPUT:  snprintf(b, n, "%s", OUT_NAMES[p.mode]); break;
        case IT_SENS:    if (p.mode == OUT_GAMEPAD) snprintf(b, n, "%d%%", p.sens); else snprintf(b, n, "%d", p.sens); break;
        case IT_DIR:     snprintf(b, n, "%s", p.invert ? "Reversed" : "Normal"); break;
        case IT_AXIS:    snprintf(b, n, "%s", p.axis ? "Vertical" : "Horizontal"); break;
        case IT_SMOOTH:  snprintf(b, n, "%d", p.smooth); break;
        case IT_JITTER:  snprintf(b, n, "%d mV", p.jitter); break;
        case IT_EDGE:    snprintf(b, n, "%s", p.edgeSync ? "On" : "Off"); break;
        case IT_FIRE:    snprintf(b, n, "%s", FIRE_NAMES[p.fire]); break;
        case IT_PASS:    snprintf(b, n, "%s", p.passthru ? "On" : "Off"); break;
        case IT_BRIGHT:  snprintf(b, n, "%d / 5", S.brightness); break;
        case IT_VOLUME:  if (S.volume) snprintf(b, n, "%d / 5", S.volume); else snprintf(b, n, "Off"); break;
        case IT_THEME:   snprintf(b, n, "%s", THEMES[S.theme].name); break;
        case IT_DIM:     snprintf(b, n, "%s", DIM_NAMES[S.dim]); break;
        case IT_ANIM:    snprintf(b, n, "%s", S.mascotAnim ? "On" : "Off"); break;
        case IT_BTNAME:  snprintf(b, n, "%s", S.btName); break;
        case IT_FORGET:  snprintf(b, n, "%d saved", hid::bondCount()); break;
        case IT_PADDEV:  snprintf(b, n, "%s", S.padDevice ? "On" : "Off"); break;
        default: break;
    }
}

static int wrap(int v, int d, int n) { return ((v + d) % n + n) % n; }

static void itemAdjust(ItemId i, int d) {
    Profile& p = prof();
    switch (i) {
        case IT_PROFILE: S.active = wrap(S.active, d, S.count); sResetOut = true; break;
        case IT_OUTPUT:
            p.mode = wrap(p.mode, d, OUT_COUNT);
            if (p.mode == OUT_GAMEPAD && !S.padDevice) {
                p.mode = wrap(p.mode, d, OUT_COUNT);
                toastf("Turn on 'Gamepad device' first");
            }
            if (p.mode == OUT_GAMEPAD) { if (p.sens > 100) p.sens = 100; if (p.fire == FIRE_MOUSE_L) p.fire = FIRE_PAD_A; }
            else { if (p.sens <= 100) p.sens = 600; if (p.fire == FIRE_PAD_A) p.fire = FIRE_MOUSE_L; }
            break;
        case IT_SENS:   stepSens(d); break;
        case IT_DIR:    p.invert ^= 1; break;
        case IT_AXIS:   p.axis ^= 1; break;
        case IT_SMOOTH: p.smooth = constrain(p.smooth + d, 0, 10); break;
        case IT_JITTER: p.jitter = constrain(p.jitter + d * 2, 0, 40); break;
        case IT_EDGE:   p.edgeSync ^= 1; break;
        case IT_FIRE:   do { p.fire = wrap(p.fire, d, FIRE_COUNT); }
                      while (p.fire == FIRE_PAD_A && p.mode != OUT_GAMEPAD);
                      break;
        case IT_PASS:   p.passthru ^= 1; break;
        case IT_BRIGHT: S.brightness = constrain(S.brightness + d, 1, 5); break;
        case IT_VOLUME: S.volume = constrain(S.volume + d, 0, 5); break;
        case IT_THEME:  S.theme = wrap(S.theme, d, THEME_COUNT); break;
        case IT_DIM:    S.dim = wrap(S.dim, d, DIM_COUNT); break;
        case IT_ANIM:   S.mascotAnim ^= 1; break;
        default: return;
    }
    markDirty();
    applyHardware();
    buildMenu();
    sfx(0);
}

// text entry + confirm dialogs
enum TextTarget { TXT_BTNAME, TXT_PROFNAME };
static TextTarget txtTarget;
static char txtBuf[20];
enum ConfirmWhat { CF_FORGET, CF_FACTORY, CF_RESET_PROF, CF_PADDEV, CF_DEL_PROF };
static ConfirmWhat cfWhat;

static bool txtNewProfile = false;   // naming a just-added profile: start with an empty box
static void openText(TextTarget t, bool newProfile = false) {
    txtTarget = t;
    txtNewProfile = newProfile;
    if (newProfile) txtBuf[0] = 0;
    else strlcpy(txtBuf, t == TXT_BTNAME ? S.btName : prof().name, t == TXT_BTNAME ? 20 : 12);
    go(SCR_TEXT);
}

static void exitMenu() {
    if (settingsDirty) { saveSettings(S); settingsDirty = false; toastf("Saved!"); }
    sResetOut = true;
    sPaused = false;
    go(SCR_HOME);
    sfx(4);
}

// New profile = copy of the current one, so it starts from settings that already work.
static void addProfile() {
    if (S.count >= MAX_PROFILES) { toastf("Max %d profiles", MAX_PROFILES); sfx(2); return; }
    Profile np = prof();
    for (int k = 1; k < 100; k++) {                 // first free "Custom N" name
        snprintf(np.name, sizeof(np.name), "Custom %d", k);
        bool used = false;
        for (int i = 0; i < S.count; i++) if (!strcmp(S.prof[i].name, np.name)) used = true;
        if (!used) break;
    }
    S.prof[S.count] = np;
    S.active = S.count++;
    sResetOut = true;
    markDirty(); buildMenu(); sfx(4);
    openText(TXT_PROFNAME, true);                   // let them name it right away
}

static void deleteProfile() {
    if (S.count <= 1) return;
    for (int i = S.active; i < S.count - 1; i++) S.prof[i] = S.prof[i + 1];
    S.count--;
    memset(&S.prof[S.count], 0, sizeof(Profile));
    if (S.active >= S.count) S.active = S.count - 1;
    sResetOut = true;
    markDirty(); buildMenu();
}

static void itemActivate(ItemId i) {
    switch (i) {
        case IT_CALIB:       go(SCR_CALIB); break;
        case IT_MATCH:       go(SCR_MATCH); break;
        case IT_RENAME_PROF: openText(TXT_PROFNAME); break;
        case IT_BTNAME:      openText(TXT_BTNAME); break;
        case IT_RESET_PROF:  cfWhat = CF_RESET_PROF; go(SCR_CONFIRM); break;
        case IT_ADD_PROF:    addProfile(); break;
        case IT_DEL_PROF:
            if (S.count <= 1) { toastf("Need at least 1 profile"); sfx(2); }
            else { cfWhat = CF_DEL_PROF; go(SCR_CONFIRM); }
            break;
        case IT_FORGET:      cfWhat = CF_FORGET; go(SCR_CONFIRM); break;
        case IT_PADDEV:      cfWhat = CF_PADDEV; go(SCR_CONFIRM); break;
        case IT_FACTORY:     cfWhat = CF_FACTORY; go(SCR_CONFIRM); break;
        case IT_HELP:        go(SCR_HELP); break;
        case IT_LAUNCHER:    bootLauncher(); break;
        case IT_EXIT:        exitMenu(); break;
        default:             itemAdjust(i, +1); break;
    }
}

static void openMenu() {
    sPaused = true;
    sResetOut = true;
    buildMenu();
    go(SCR_MENU);
    sfx(0);
}

// ---------------------------------------------------------------- drawing: menu & dialogs
using namespace ui;

static void header(const char* title) {
    cv.fillRect(0, 0, cv.width(), 18, C_BG2());
    cv.setFont(&fonts::FreeSansBold9pt7b);
    cv.setTextDatum(middle_left);
    cv.setTextColor(C_ACC());
    cv.drawString(title, 6, 9);
    char b[20];
    snprintf(b, sizeof(b), "P%d %s", S.active + 1, prof().name);
    cv.setFont(&fonts::Font0);
    int w = cv.textWidth(b) + 10;
    chip(cv.width() - w - 4, 3, b, C_ACC2(), col(0x202020));
}

static void footer(const char* hint) {
    cv.setFont(&fonts::Font0);
    cv.setTextDatum(bottom_center);
    cv.setTextColor(C_DIM());
    cv.drawString(hint, cv.width() / 2, cv.height() - 1);
}

static void drawMenu(uint32_t now) {
    background(now);
    header("Settings");
    const int rowH = 17, top = 21, rows = 6;
    if (menuSel < menuTop) menuTop = menuSel;
    if (menuSel >= menuTop + rows) menuTop = menuSel - rows + 1;
    char val[28];
    for (int r = 0; r < rows && menuTop + r < itemCount; r++) {
        int idx = menuTop + r;
        ItemId it = items[idx];
        int y = top + r * rowH;
        bool sel = idx == menuSel;
        if (sel) cv.fillRoundRect(3, y, cv.width() - 12, rowH - 1, 6, C_ACC());
        else if (r % 2 == 0) cv.fillRoundRect(3, y, cv.width() - 12, rowH - 1, 6, C_BG2());
        uint16_t fg = sel ? col(0x221A2A) : C_TEXT();
        cv.setFont(&fonts::Font2);
        cv.setTextDatum(middle_left);
        cv.setTextColor(fg);
        cv.drawString(itemLabel(it), 10, y + rowH / 2);
        itemValue(it, val, sizeof(val));
        cv.setTextDatum(middle_right);
        cv.setTextColor(sel ? fg : C_ACC2());
        if (val[0]) {
            if (sel && itemAdjustable(it)) {
                char b[34]; snprintf(b, sizeof(b), "< %s >", val);
                cv.drawString(b, cv.width() - 14, y + rowH / 2);
            } else cv.drawString(val, cv.width() - 14, y + rowH / 2);
        } else if (sel) cv.drawString(">", cv.width() - 14, y + rowH / 2);
    }
    // scrollbar
    int trackH = rows * rowH;
    cv.fillRoundRect(cv.width() - 6, top, 4, trackH, 2, C_BG2());
    int th = max(10, trackH * rows / itemCount);
    int ty = top + (trackH - th) * menuTop / max(1, itemCount - rows);
    cv.fillRoundRect(cv.width() - 6, ty, 4, th, 2, C_ACC2());
    footer(";. move   ,/ change   ENTER ok   ` back");
    particles();
    push();
}

static void drawCalib(uint32_t now) {
    static float mn = 9999, mx = 0;
    static uint32_t session = 0;
    if (session != scrSince) { session = scrSince; mn = 9999; mx = 0; }
    float mv = sRawMv;
    if (sPresent) { mn = min(mn, mv); mx = max(mx, mv); }
    background(now);
    header("Calibrate");
    spinny(44, 72, 28, (0.5f - mv / 2500.0f) * 270, sinf(now / 200.0f), sPresent ? MOOD_EXCITED : MOOD_CONFUSED, false);
    cv.fillRoundRect(86, 24, 148, 92, 8, C_PANEL());
    cv.setFont(&fonts::Font2);
    cv.setTextDatum(top_left);
    cv.setTextColor(C_TEXT());
    cv.drawString("Turn the knob all", 94, 28);
    cv.drawString("the way both ways", 94, 44);
    char b[32];
    cv.setTextColor(C_ACC2());
    snprintf(b, sizeof(b), "now %4d mV", (int)mv);  cv.drawString(b, 94, 64);
    cv.setTextColor(C_DIM());
    snprintf(b, sizeof(b), "min %4d  max %4d", mn > 9000 ? 0 : (int)mn, (int)mx); cv.drawString(b, 94, 82);
    bool good = mx - mn > 1200;
    cv.setTextColor(good ? C_ACC() : C_DIM());
    cv.drawString(good ? "ENTER to save!" : "keep turning...", 94, 98);
    footer("ENTER save   ` cancel");
    push();

    if (EDGE(enter) && good) {
        S.calMin = mn + 15; S.calMax = mx - 15;   // tiny margin so the ends are reachable
        markDirty(); sfx(4); toastf("Calibrated!"); go(SCR_MENU);
    } else if (EDGE(back)) go(SCR_MENU);
}


// "Match paddle to screen": push the paddle to the left wall, let the user walk it to the
// right wall with the arrow keys, and use the number of counts that took as the sensitivity.
static void drawMatch(uint32_t now) {
    static uint32_t lastStep = 0, heldSince = 0;
    portENTER_CRITICAL(&mux);
    Match state = paddle;
    portEXIT_CRITICAL(&mux);
    bool stage = state.phase == Match::Walking;
    int total = state.total;

    background(now);
    header("Match paddle");
    bool ready = hid::ready();
    spinny(40, 76, 26, (stage ? (min((int)total, 3000) / 3000.0f) * 270 - 135 : 0), stage ? 1 : 0,
           ready ? MOOD_HAPPY : MOOD_CONFUSED, false);
    cv.fillRoundRect(78, 22, 156, 94, 8, C_PANEL());
    cv.setFont(&fonts::Font2);
    cv.setTextDatum(top_left);
    cv.setTextColor(C_TEXT());
    char b[40];
    if (!ready) {
        cv.drawString("Connect to your PC", 86, 28);
        cv.drawString("first, then come", 86, 44);
        cv.drawString("back here.", 86, 60);
    } else if (state.phase == Match::Homing) {
        cv.drawString("Finding start...", 86, 28);
        cv.drawString("Wait for controls", 86, 48);
        cv.drawString("to appear.", 86, 64);
    } else if (!stage) {
        cv.drawString("1. Start your game", 86, 28);
        cv.drawString("   so the paddle shows", 86, 44);
        cv.drawString("2. Press ENTER: it", 86, 62);
        cv.drawString("   goes to the left wall", 86, 78);
    } else {
        cv.drawString("Hold / to move right", 86, 28);
        cv.drawString(", moves back left", 86, 44);
        cv.drawString("ENTER at right wall", 86, 62);
        cv.setTextColor(C_ACC2());
        snprintf(b, sizeof(b), "%ld counts", (long)total);
        cv.drawString(b, 86, 84);
    }
    footer(state.phase == Match::Homing ? "` cancel" : stage ? "/ right  , left  ENTER done  ` quit" : "ENTER start   ` cancel");
    push();

    if (EDGE(back) && !kNow.down['/'] && !kNow.down[',']) {
        cancelMatch(); go(SCR_MENU); return;
    }
    if (!ready) { cancelMatch(); return; }
    if (state.phase == Match::Idle && EDGE(enter)) {
        portENTER_CRITICAL(&mux);
        paddle.start();
        portEXIT_CRITICAL(&mux);
        sfx(4);
        return;
    }
    if (!stage) { heldSince = lastStep = now; return; }
    bool r = kNow.down['/'] || kNow.right, l = kNow.down[','] || kNow.left;
    if (r == l) heldSince = now;
    if (r != l && !EDGE(enter)) {
        bool fresh = r ? !(kPrev.down['/'] || kPrev.right) : !(kPrev.down[','] || kPrev.left);
        if (fresh) heldSince = now;
        uint32_t held = now - heldSince;
        int step = held > 2000 ? 60 : held > 800 ? 25 : 8;
        if (fresh || now - lastStep >= 40) {
            lastStep = now;
            portENTER_CRITICAL(&mux);
            paddle.step(r ? step : -step);
            portEXIT_CRITICAL(&mux);
        }
    }
    if (EDGE(enter)) {
        portENTER_CRITICAL(&mux);
        bool save = paddle.canSave();
        int value = paddle.total;
        if (save) paddle.cancel();
        portEXIT_CRITICAL(&mux);
        if (!save) { toastf(state.pending ? "Wait, then press Enter" : "Minimum 25 counts"); return; }
        prof().sens = value;
        markDirty(); sfx(1);
        toastf("Sensitivity set: %d", prof().sens);
        go(SCR_MENU);
    }
}

static void drawText(uint32_t now) {
    background(now);
    header(txtTarget == TXT_BTNAME ? "Bluetooth name" : txtNewProfile ? "New profile" : "Profile name");
    cv.fillRoundRect(8, 34, cv.width() - 16, 30, 8, C_PANEL());
    cv.setFont(&fonts::FreeSansBold9pt7b);
    cv.setTextDatum(middle_left);
    cv.setTextColor(C_TEXT());
    cv.drawString(txtBuf, 16, 49);
    if ((now / 400) % 2) cv.fillRect(18 + cv.textWidth(txtBuf), 41, 2, 16, C_ACC());
    cv.setFont(&fonts::Font2);
    cv.setTextColor(C_DIM());
    cv.setTextDatum(top_left);
    if (txtNewProfile) {
        char b[40];
        cv.drawString("Name your new profile.", 12, 74);
        snprintf(b, sizeof(b), "Cancel keeps \"%s\"", prof().name);
        cv.drawString(b, 12, 90);
    } else cv.drawString("Type a new name.", 12, 74);
    if (txtTarget == TXT_BTNAME) cv.drawString("Spinny restarts to apply it.", 12, 90);
    footer("ENTER save   DEL erase   ` cancel");
    push();

    size_t maxLen = txtTarget == TXT_BTNAME ? 19 : 11;
    auto& st = M5Cardputer.Keyboard.keysState();
    if (EDGE(enter)) {
        if (!txtBuf[0]) return;
        if (txtTarget == TXT_PROFNAME) { strlcpy(prof().name, txtBuf, sizeof(prof().name)); markDirty(); go(SCR_MENU); }
        else {
            strlcpy(S.btName, txtBuf, sizeof(S.btName));
            saveSettings(S);
            hid::forgetAll();   // PC would otherwise remember the old name
            delay(150); ESP.restart();
        }
        return;
    }
    if (kNow.down['`'] && !kPrev.down['`']) { go(SCR_MENU); return; }
    static bool prevBs = false;
    bool bs = M5Cardputer.Keyboard.isPressed() && st.backspace;
    if (bs && !prevBs) { size_t l = strlen(txtBuf); if (l) txtBuf[l - 1] = 0; }
    prevBs = bs;
    if (M5Cardputer.Keyboard.isPressed() && !st.fn && !st.opt) {
        for (char c : st.word) {
            char lc = tolower(c);
            if (!kPrev.down[(uint8_t)lc] && c >= 32 && c < 127 && c != '`' && strlen(txtBuf) < maxLen) {
                size_t l = strlen(txtBuf); txtBuf[l] = c; txtBuf[l + 1] = 0;
            }
        }
    }
}

static void drawConfirm(uint32_t now) {
    background(now);
    header("Are you sure?");
    static char delQ[24];
    snprintf(delQ, sizeof(delQ), "%s?", prof().name);
    const char* q1 = cfWhat == CF_DEL_PROF ? "Delete profile" :
                     cfWhat == CF_FORGET ? "Forget all" : cfWhat == CF_FACTORY ? "Reset" :
                     cfWhat == CF_PADDEV ? (S.padDevice ? "Remove the" : "Add a") : "Reset this";
    const char* q2 = cfWhat == CF_DEL_PROF ? delQ :
                     cfWhat == CF_FORGET ? "paired PCs?" : cfWhat == CF_FACTORY ? "everything?" :
                     cfWhat == CF_PADDEV ? "gamepad?" : "profile?";
    const char* sub = cfWhat == CF_DEL_PROF ? "Its settings go too." :
                      cfWhat == CF_FORGET ? "Then pair again." :
                      cfWhat == CF_FACTORY ? "Wipes settings + pairing." :
                      cfWhat == CF_PADDEV ? "Re-pair needed afterwards." : "Back to its preset.";
    spinny(40, 74, 26, 0, 0, MOOD_CONFUSED, false);
    cv.fillRoundRect(78, 26, 156, 88, 8, C_PANEL());
    cv.setFont(&fonts::FreeSansBold9pt7b);
    cv.setTextDatum(top_left);
    cv.setTextColor(C_TEXT());
    cv.drawString(q1, 86, 31);
    cv.drawString(q2, 86, 49);
    cv.setFont(&fonts::Font0);
    cv.setTextColor(C_DIM());
    cv.drawString(sub, 86, 72);
    chip(86, 92, "ENTER = yes", C_ACC(), col(0x202020));
    chip(166, 92, "` = no", C_BG2(), C_TEXT());
    push();

    if (EDGE(enter)) {
        if (cfWhat == CF_DEL_PROF) { char nm[12]; strlcpy(nm, prof().name, sizeof(nm)); deleteProfile(); toastf("Deleted %s", nm); go(SCR_MENU); }
        else if (cfWhat == CF_RESET_PROF) { prof() = resetProfileFor(prof()); markDirty(); buildMenu(); toastf("Profile reset"); go(SCR_MENU); }
        else if (cfWhat == CF_FORGET) { hid::forgetAll(); delay(100); ESP.restart(); }
        else if (cfWhat == CF_PADDEV) {
            S.padDevice ^= 1;
            if (!S.padDevice) for (auto& p : S.prof) if (p.mode == OUT_GAMEPAD) { p.mode = OUT_MOUSE; p.sens = 600; p.fire = FIRE_MOUSE_L; }
            saveSettings(S); hid::forgetAll(); delay(100); ESP.restart();
        }
        else { defaultSettings(S); saveSettings(S); hid::forgetAll(); delay(100); ESP.restart(); }
    } else if (EDGE(back)) go(SCR_MENU);
}

static void drawHelp(uint32_t now) {
    background(now);
    header("Key guide");
    static const char* lines[] = {
        "SPACE / G0   fire",
        "OPT          settings",
        "OPT + ; .    sensitivity",
        "OPT + , /    switch profile",
        "OPT + i      reverse knob",
        "FN (hold)    clutch",
        "other keys   go to the PC",
    };
    cv.fillRoundRect(6, 22, cv.width() - 12, 100, 8, C_PANEL());
    cv.setFont(&fonts::Font0);
    cv.setTextDatum(top_left);
    for (int i = 0; i < 7; i++) {
        cv.setTextColor(i % 2 ? C_TEXT() : C_ACC2());
        cv.drawString(lines[i], 14, 28 + i * 13);
    }
    footer("any key: back");
    push();
    if (now - scrSince > 300 && (EDGE(enter) || EDGE(back) || hit(' '))) go(SCR_MENU);
}

// ---------------------------------------------------------------- home-screen key handling
static bool optCombo = false;

static void homeKeys() {
    auto& st = M5Cardputer.Keyboard.keysState();
    bool any = M5Cardputer.Keyboard.isPressed();
    Profile& p = prof();

    // OPT: tap alone opens settings; held with keys = quick tweaks
    if (EDGE(opt)) optCombo = false;
    if (kNow.opt) {
        if (hit(';') || EDGE(up))  { stepSens(+1); optCombo = true; toastf(p.mode == OUT_GAMEPAD ? "Range %d%%" : "Sens %d", p.sens); sfx(0); }
        if (hit('.') || EDGE(dn))  { stepSens(-1); optCombo = true; toastf(p.mode == OUT_GAMEPAD ? "Range %d%%" : "Sens %d", p.sens); sfx(0); }
        if (hit(',')) { S.active = wrap(S.active, -1, S.count); markDirty(); sResetOut = true; optCombo = true; toastf("Profile: %s", prof().name); sfx(4); }
        if (hit('/')) { S.active = wrap(S.active, +1, S.count); markDirty(); sResetOut = true; optCombo = true; toastf("Profile: %s", prof().name); sfx(4); }
        for (int i = 0; i < S.count; i++)
            if (hit('1' + i)) { S.active = i; markDirty(); sResetOut = true; optCombo = true; toastf("Profile: %s", prof().name); sfx(4); }
        if (hit('i')) { p.invert ^= 1; markDirty(); optCombo = true; toastf(p.invert ? "Reversed" : "Normal direction"); sfx(0); }
    }
    if (!kNow.opt && kPrev.opt && !optCombo) { openMenu(); return; }
    if (!kNow.opt && kPrev.opt && settingsDirty) { saveSettings(S); settingsDirty = false; }

    // clutch = Fn held on its own
    bool fnAlone = kNow.fn && st.hid_keys.empty();
    sClutch = fnAlone;

    // fire
    sFire = kNow.space || M5Cardputer.BtnA.isPressed();

    // keyboard pass-through
    uint8_t mods = 0, keys[6] = { 0 };
    if (p.passthru && any && !kNow.opt) {
        mods = st.modifiers;
        int n = 0;
        for (uint8_t k : st.hid_keys) {
            if (k == 0x2C) continue;                // Space is the fire button
            if (n < 6) keys[n++] = k;
        }
    }
    portENTER_CRITICAL(&mux);
    sPassMods = mods; memcpy(sPassKeys, keys, 6);
    portEXIT_CRITICAL(&mux);
}

static void menuKeys() {
    if (EDGE(up))    { menuSel = wrap(menuSel, -1, itemCount); sfx(0); }
    if (EDGE(dn))    { menuSel = wrap(menuSel, +1, itemCount); sfx(0); }
    ItemId it = items[menuSel];
    if (EDGE(left)  && itemAdjustable(it)) itemAdjust(it, -1);
    if (EDGE(right) && itemAdjustable(it)) itemAdjust(it, +1);
    if (EDGE(enter)) itemActivate(it);
    if (EDGE(back) || (EDGE(opt))) exitMenu();
}

// ---------------------------------------------------------------- setup / loop
void setup() {
    auto cfg = M5.config();
    M5Cardputer.begin(cfg, true);
    // Landscape: older M5GFX needs rotation 1, newer M5GFX (0.3+) already is landscape at 0.
    M5Cardputer.Display.setRotation(1);
    if (M5Cardputer.Display.width() < M5Cardputer.Display.height()) M5Cardputer.Display.setRotation(0);
    loadSettings(S);
    ui::begin();
    applyHardware();

    xTaskCreatePinnedToCore(knobTask, "knob", 6144, nullptr, 3, nullptr, 0);
    launcherPart = findLauncher();
    hid::begin(S.btName, S.padDevice);
    sfx(3);
    scrSince = millis();
    lastActivity = millis();
}

void loop() {
    uint32_t now = millis();
    M5Cardputer.update();
    readKeys();

    bool keyActive = M5Cardputer.Keyboard.isPressed() || M5Cardputer.BtnA.isPressed();
    if (keyActive || fabsf(sSpeed) > 0.08f) {
        lastActivity = now;
        if (dimmed) { dimmed = false; applyHardware(); }
    } else if (S.dim && !dimmed && now - lastActivity > DIM_SECS[S.dim] * 1000UL) {
        dimmed = true;
        M5Cardputer.Display.setBrightness(8);
    }

    // keep advertising alive while waiting for a PC
    static uint32_t lastAdvCheck = 0;
    if (now - lastAdvCheck > 2000) { lastAdvCheck = now; hid::ensureAdvertising(); }

    // connection events
    hid::maintain();
    bool conn = hid::ready();
    if (conn != wasConnected) {
        wasConnected = conn;
        sResetOut = true;
        if (conn) { sfx(1); ui::burst(58, 60, 14, 1); toastf("Hi PC! Ready to spin"); }
        else      { cancelMatch(); sfx(2); toastf("Disconnected"); }
        lastActivity = now;
        if (dimmed) { dimmed = false; applyHardware(); }
    }

    static uint32_t lastBatt = 0;
    if (now - lastBatt > 10000 || lastBatt == 0) {
        lastBatt = now;
        int b = M5Cardputer.Power.getBatteryLevel();
        battPct = (b >= 0 && b <= 100) ? b : -1;
        if (battPct >= 0) hid::setBattery(battPct);
    }

    View v;
    v.connected = conn; v.knobPresent = sPresent; v.clutch = sClutch;
    v.pos = sPos; v.speed = sSpeed; v.batt = battPct; v.prof = &prof();
    v.btName = S.btName; v.bonds = hid::bondCount(); v.now = now; v.mascotAnim = S.mascotAnim;
    v.advertising = hid::advertising(); v.btAddr = hid::address();
    v.linking = hid::connected() && !conn; v.linkSecs = hid::linkSecs();

    switch (scr) {
        case SCR_SPLASH:
            ui::drawSplash(now - scrSince);
            if (now - scrSince > 1600) { sPaused = false; sResetOut = true; go(SCR_HOME); }
            break;
        case SCR_HOME:
            homeKeys();
            if (scr == SCR_HOME) { if (conn) ui::drawPlay(v); else ui::drawPairing(v); }
            break;
        case SCR_MENU:    menuKeys(); if (scr == SCR_MENU) drawMenu(now); break;
        case SCR_CALIB:   drawCalib(now); break;
        case SCR_MATCH:   drawMatch(now); break;
        case SCR_TEXT:    drawText(now); break;
        case SCR_CONFIRM: drawConfirm(now); break;
        case SCR_HELP:    drawHelp(now); break;
    }

    // keep the frame rate sane (~40 fps) and leave CPU for BLE
    static uint32_t lastFrame = 0;
    uint32_t spent = millis() - lastFrame;
    if (spent < 25) delay(25 - spent);
    lastFrame = millis();
}
