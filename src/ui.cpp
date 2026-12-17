#include "ui.h"

const Theme THEMES[THEME_COUNT] = {
    // name        bg        bg2       panel     accent    accent2   body      text      dim       cheek
    { "Bubblegum", 0x2B1B3D, 0x3A2754, 0x4E3775, 0xFF7EB6, 0x7FE7FF, 0xFFD45C, 0xFFFFFF, 0xC4B2E6, 0xFF8FB8 },
    { "Mint",      0x0F2B2A, 0x16403D, 0x1F5A55, 0x5CF2B5, 0xFFD166, 0x9AF7D6, 0xFFFFFF, 0xA8D8CF, 0xFF9AA2 },
    { "Sunset",    0x341A22, 0x4A2430, 0x66313F, 0xFF9F43, 0xFFE66D, 0xFF8A65, 0xFFFFFF, 0xF0C2B0, 0xFF6F91 },
    { "Night",     0x0B1020, 0x141B34, 0x1F2A4D, 0x6C8CFF, 0xB18CFF, 0xA9BDFF, 0xFFFFFF, 0x9AA6CC, 0xFF8FB8 },
};

namespace ui {

M5Canvas cv(&M5Cardputer.Display);
static const Theme* T = &THEMES[0];
static uint16_t cBG, cBG2, cPANEL, cACC, cACC2, cBODY, cTEXT, cDIM, cCHEEK, cDARK, cBODYD, cWHITE;

uint16_t col(uint32_t rgb) { return lgfx::color565((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF); }

static uint32_t shade(uint32_t rgb, float k) {
    int r = ((rgb >> 16) & 0xFF) * k, g = ((rgb >> 8) & 0xFF) * k, b = (rgb & 0xFF) * k;
    return (uint32_t)(min(r, 255) << 16 | min(g, 255) << 8 | min(b, 255));
}

uint16_t C_BG() { return cBG; }     uint16_t C_BG2() { return cBG2; }   uint16_t C_PANEL() { return cPANEL; }
uint16_t C_ACC() { return cACC; }   uint16_t C_ACC2() { return cACC2; } uint16_t C_BODY() { return cBODY; }
uint16_t C_TEXT() { return cTEXT; } uint16_t C_DIM() { return cDIM; }   uint16_t C_CHEEK() { return cCHEEK; }

void setTheme(int i) {
    T = &THEMES[constrain(i, 0, THEME_COUNT - 1)];
    cBG = col(T->bg); cBG2 = col(T->bg2); cPANEL = col(T->panel);
    cACC = col(T->accent); cACC2 = col(T->accent2); cBODY = col(T->body);
    cTEXT = col(T->text); cDIM = col(T->dim); cCHEEK = col(T->cheek);
    cDARK = col(0x2A1E2E); cBODYD = col(shade(T->body, 0.72f)); cWHITE = col(0xFFFFFF);
}

void begin() {
    cv.setColorDepth(16);
    cv.createSprite(M5Cardputer.Display.width(), M5Cardputer.Display.height());
    cv.setTextWrap(false);
    setTheme(0);
}

void push() { cv.pushSprite(0, 0); }

// ---------------- particles ----------------
struct P { float x, y, vx, vy; int16_t life; uint8_t kind; uint16_t c; };
static P parts[28];

void burst(int x, int y, int n, int kind) {
    for (auto& p : parts) {
        if (n <= 0) break;
        if (p.life > 0) continue;
        float a = random(0, 628) / 100.0f, s = random(8, 22) / 10.0f;
        p = { (float)x, (float)y, cosf(a) * s, sinf(a) * s - 1.2f, (int16_t)random(18, 34), (uint8_t)kind,
              (random(2) ? cACC : (kind ? cCHEEK : cACC2)) };
        n--;
    }
}

static void star(int x, int y, int s, uint16_t c) {
    cv.drawFastHLine(x - s, y, 2 * s + 1, c);
    cv.drawFastVLine(x, y - s, 2 * s + 1, c);
    cv.drawPixel(x - 1, y - 1, c); cv.drawPixel(x + 1, y - 1, c);
    cv.drawPixel(x - 1, y + 1, c); cv.drawPixel(x + 1, y + 1, c);
}

static void heart(int x, int y, uint16_t c) {
    cv.fillCircle(x - 2, y, 2, c);
    cv.fillCircle(x + 2, y, 2, c);
    cv.fillTriangle(x - 4, y + 1, x + 4, y + 1, x, y + 6, c);
}

void particles() {
    for (auto& p : parts) {
        if (p.life <= 0) continue;
        p.x += p.vx; p.y += p.vy; p.vy += 0.08f; p.life--;
        if (p.kind == 1) heart(p.x, p.y, p.c);
        else star(p.x, p.y, p.life > 10 ? 3 : 2, p.c);
    }
}

// ---------------- toast ----------------
static char toastMsg[40] = "";
static uint32_t toastUntil = 0;
void toast(const char* msg, uint32_t until) { strlcpy(toastMsg, msg, sizeof(toastMsg)); toastUntil = until; }
static void drawToast(uint32_t now) {
    if (now > toastUntil || !toastMsg[0]) return;
    cv.setFont(&fonts::Font2);
    int w = cv.textWidth(toastMsg) + 20;
    int x = (cv.width() - w) / 2, y = cv.height() - 26;
    cv.fillRoundRect(x, y, w, 21, 10, cACC);
    cv.setTextColor(cDARK);
    cv.setTextDatum(middle_center);
    cv.drawString(toastMsg, cv.width() / 2, y + 11);
}

// arc that may wrap past 360 degrees (a1 can be > 360)
static void arc(int x, int y, int r0, int r1, float a0, float a1, uint16_t c) {
    while (a0 >= 360) { a0 -= 360; a1 -= 360; }
    if (a1 <= a0) a1 += 360;
    if (a1 > 360) { cv.fillArc(x, y, r0, r1, a0, 360, c); cv.fillArc(x, y, r0, r1, 0, a1 - 360, c); }
    else cv.fillArc(x, y, r0, r1, a0, a1, c);
}

// ---------------- pieces ----------------
void background(uint32_t t) {
    cv.fillScreen(cBG);
    // slow drifting polka dots
    int off = (t / 60) % 24;
    for (int y = -24; y < cv.height() + 24; y += 24)
        for (int x = -24; x < cv.width() + 24; x += 24) {
            int xx = x + off + ((y / 24) & 1 ? 12 : 0), yy = y + off / 2;
            cv.fillCircle(xx, yy, 2, cBG2);
        }
}

void spinny(int cx, int cy, int r, float knobDeg, float look, Mood mood, bool blink) {
    // shadow
    cv.fillEllipse(cx, cy + r + 4, r * 0.8f, 4, cBG2);
    // knurled ring (rotates with the real knob)
    const int N = 18;
    for (int i = 0; i < N; i++) {
        float a = (knobDeg + i * 360.0f / N - 90) * DEG_TO_RAD;
        cv.fillCircle(cx + cosf(a) * r * 0.93f, cy + sinf(a) * r * 0.93f, max(2, r / 7), cBODYD);
    }
    cv.fillCircle(cx, cy, r * 0.9f, cBODY);
    // glossy highlight
    cv.fillArc(cx, cy, r * 0.8f, r * 0.68f, 200, 250, cWHITE);
    // pointer notch showing knob angle
    float pa = (knobDeg - 90) * DEG_TO_RAD;
    cv.fillCircle(cx + cosf(pa) * r * 0.74f, cy + sinf(pa) * r * 0.74f, max(2, r / 9), cACC);

    // face
    int ex = r * 0.32f, ey = cy - r * 0.08f;
    float lx = constrain(look, -1.0f, 1.0f) * r * 0.08f;
    for (int s = -1; s <= 1; s += 2) {
        int x = cx + s * ex;
        if (blink || mood == MOOD_SLEEPY) {
            cv.fillRoundRect(x - r * 0.15f, ey, r * 0.3f, 3, 1, cDARK);
        } else if (mood == MOOD_EXCITED) {
            // happy ^ ^ eyes
            cv.drawArc(x, ey + 3, r * 0.14f, r * 0.14f - 3, 200, 340, cDARK);
        } else {
            cv.fillEllipse(x, ey, r * 0.17f, r * 0.21f, cWHITE);
            int px = x + lx, py = ey + (mood == MOOD_SAD ? 3 : 1);
            cv.fillCircle(px, py, r * 0.1f, cDARK);
            cv.fillCircle(px - r * 0.04f, py - r * 0.05f, max(1, r / 22), cWHITE);
        }
    }
    // cheeks
    cv.fillEllipse(cx - r * 0.55f, cy + r * 0.18f, r * 0.12f, r * 0.07f, cCHEEK);
    cv.fillEllipse(cx + r * 0.55f, cy + r * 0.18f, r * 0.12f, r * 0.07f, cCHEEK);
    // mouth
    int my = cy + r * 0.22f, mr = r * 0.16f;
    switch (mood) {
        case MOOD_HAPPY:   cv.fillArc(cx, my - mr / 2, mr, mr - 3, 20, 160, cDARK); break;
        case MOOD_EXCITED: cv.fillEllipse(cx, my, mr * 0.8f, mr * 0.75f, cDARK);
                           cv.fillEllipse(cx, my + mr * 0.35f, mr * 0.5f, mr * 0.3f, cCHEEK); break;
        case MOOD_SAD:     cv.fillArc(cx, my + mr, mr, mr - 3, 200, 340, cDARK); break;
        case MOOD_CONFUSED:cv.fillRoundRect(cx - mr / 2, my, mr, 3, 1, cDARK);
                           cv.setFont(&fonts::FreeSansBold9pt7b); cv.setTextColor(cACC2);
                           cv.setTextDatum(middle_center); cv.drawString("?", cx + r * 0.95f, cy - r * 0.85f); break;
        case MOOD_SLEEPY:  cv.fillCircle(cx, my + 2, 3, cDARK);
                           cv.setFont(&fonts::Font2); cv.setTextColor(cDIM);
                           cv.setTextDatum(middle_center); cv.drawString("z", cx + r * 0.9f, cy - r * 0.8f);
                           cv.drawString("Z", cx + r * 1.15f, cy - r * 1.1f); break;
    }
}

void btIcon(int x, int y, uint16_t c) {
    for (int o = 0; o < 2; o++) {   // 2 px thick
        cv.drawLine(x + o, y - 7, x + o, y + 7, c);
        cv.drawLine(x + o, y - 7, x + 4 + o, y - 3, c);
        cv.drawLine(x + 4 + o, y - 3, x - 4 + o, y + 4, c);
        cv.drawLine(x + o, y + 7, x + 4 + o, y + 3, c);
        cv.drawLine(x + 4 + o, y + 3, x - 4 + o, y - 4, c);
    }
}

void battery(int x, int y, int pct) {
    cv.drawRoundRect(x, y, 20, 10, 2, cDIM);
    cv.fillRect(x + 20, y + 3, 2, 4, cDIM);
    if (pct < 0) return;
    uint16_t c = pct < 20 ? col(0xFF5A5A) : (pct < 50 ? cACC2 : col(0x7CF29A));
    cv.fillRoundRect(x + 2, y + 2, 16 * constrain(pct, 0, 100) / 100, 6, 1, c);
}

void chip(int x, int y, const char* txt, uint16_t bg, uint16_t fg) {
    cv.setFont(&fonts::Font0);
    int w = cv.textWidth(txt) + 10;
    cv.fillRoundRect(x, y, w, 12, 6, bg);
    cv.setTextColor(fg);
    cv.setTextDatum(middle_left);
    cv.drawString(txt, x + 5, y + 6);
}

void statusBar(const View& v) {
    cv.fillRect(0, 0, cv.width(), 16, cBG2);
    btIcon(8, 8, v.connected ? cACC2 : cDIM);
    cv.setFont(&fonts::Font0);
    cv.setTextDatum(middle_left);
    cv.setTextColor(v.connected ? cTEXT : cDIM);
    cv.drawString(v.connected ? "Connected" : v.linking ? "Connecting" : "Waiting...", 18, 8);
    if (v.prof) {
        char buf[24];
        snprintf(buf, sizeof(buf), "%s", v.prof->name);
        chip(92, 2, buf, cACC, cDARK);
    }
    battery(cv.width() - 26, 3, v.batt);
}

// ---------------- screens ----------------
void drawSplash(uint32_t t) {
    background(t);
    float k = min(1.0f, t / 600.0f);
    float bounce = (1 - k) * 60 * fabsf(cosf(k * 9));
    spinny(cv.width() / 2, 58 - bounce, 34, t * 0.4f, sinf(t / 300.0f), k < 1 ? MOOD_EXCITED : MOOD_HAPPY, false);
    cv.setFont(&fonts::FreeSansBold12pt7b);
    cv.setTextDatum(middle_center);
    cv.setTextColor(cACC);
    cv.drawString("Spinny", cv.width() / 2, 112);
    cv.setFont(&fonts::Font0);
    cv.setTextColor(cDIM);
    cv.drawString("rotary spinner controller", cv.width() / 2, 128);
    if ((t / 150) % 3 == 0) burst(random(20, 220), random(10, 60), 1, 0);
    particles();
    push();
}

void drawPairing(const View& v) {
    uint32_t t = v.now;
    background(t);
    statusBar(v);

    // Spinny with bluetooth ripples
    int sx = 52, sy = 70 + (v.mascotAnim ? sinf(t / 280.0f) * 3 : 0);
    for (int i = 0; i < 3; i++) {
        float ph = fmodf(t / 900.0f + i / 3.0f, 1.0f);
        int rr = 30 + ph * 28;
        uint16_t c = ph < 0.5f ? cACC2 : cPANEL;
        arc(sx, sy, rr, rr - 2, 300, 420, c);
    }
    bool blink = (t % 3200) < 140;
    spinny(sx, sy, 28, sinf(t / 700.0f) * 40, sinf(t / 900.0f), v.knobPresent ? MOOD_HAPPY : MOOD_CONFUSED, blink);

    // step card
    int cx = 104, cy = 20, cw = 132, ch = 112;
    cv.fillRoundRect(cx, cy, cw, ch, 8, cPANEL);
    cv.setFont(&fonts::FreeSansBold9pt7b);
    cv.setTextDatum(top_left);
    cv.setTextColor(cACC);
    cv.drawString("Let's pair!", cx + 8, cy + 5);

    const char* steps[3] = { "Open Bluetooth", "Add device", "Choose:" };
    cv.setFont(&fonts::Font2);
    for (int i = 0; i < 3; i++) {
        int y = cy + 26 + i * 18;
        bool active = ((t / 900) % 3) == (uint32_t)i;
        cv.fillCircle(cx + 15, y + 7, 7, active ? cACC2 : cBG2);
        cv.setTextDatum(middle_center);
        char n[2] = { char('1' + i), 0 };
        cv.setTextColor(active ? col(0x202020) : cTEXT);
        cv.drawString(n, cx + 15, y + 8);
        cv.setTextDatum(middle_left);
        cv.setTextColor(cTEXT);
        cv.drawString(steps[i], cx + 27, y + 8);
    }
    // the name to pick, in its own pill so long names fit
    if (cv.textWidth(v.btName) > cw - 24) cv.setFont(&fonts::Font0);
    cv.fillRoundRect(cx + 8, cy + 80, cw - 16, 16, 8, cBG2);
    cv.setTextColor(cACC2);
    cv.setTextDatum(middle_center);
    cv.drawString(v.btName, cx + cw / 2, cy + 88);

    cv.setFont(&fonts::Font0);
    cv.setTextDatum(middle_center);
    if (!v.knobPresent) {
        cv.setTextColor(cCHEEK);
        cv.drawString("Plug knob into Grove port", cx + cw / 2, cy + ch - 5);
    } else if (v.linking) {
        cv.setTextColor(v.linkSecs > 10 ? cCHEEK : cACC2);
        cv.drawString(v.linkSecs > 10 ? "Stuck? Remove + re-pair on PC" : "PC found, connecting...", cx + cw / 2, cy + ch - 5);
    } else if (!v.advertising) {
        cv.setTextColor(cCHEEK);
        cv.drawString("Bluetooth not broadcasting!", cx + cw / 2, cy + ch - 5);
    } else {
        // show "visible" + the last part of the Bluetooth address so it can be spotted in scanner apps
        char b[32];
        const char* a = v.btAddr;
        size_t n = strlen(a);
        snprintf(b, sizeof(b), "Visible  ..%s", n > 8 ? a + n - 8 : a);
        cv.setTextColor(cDIM);
        cv.drawString(b, cx + cw / 2, cy + ch - 5);
    }
    particles();
    drawToast(t);
    push();
}

void drawPlay(const View& v) {
    uint32_t t = v.now;
    background(t);
    statusBar(v);

    // ---- left: gauge + Spinny ----
    int gx = 58, gy = 78;
    float knobDeg = (v.pos - 0.5f) * 270.0f;
    // gauge track (from 135 deg to 45 deg, clockwise through the bottom-excluded top)
    arc(gx, gy, 52, 46, 135, 405, cBG2);
    float endA = 135 + v.pos * 270;
    if (v.knobPresent && v.pos > 0.004f) arc(gx, gy, 52, 46, 135, endA, v.clutch ? cDIM : cACC);
    // ticks
    for (int i = 0; i <= 10; i++) {
        float a = (135 + i * 27) * DEG_TO_RAD;
        cv.drawLine(gx + cosf(a) * 55, gy + sinf(a) * 55, gx + cosf(a) * 58, gy + sinf(a) * 58, cDIM);
    }
    Mood mood = !v.knobPresent ? MOOD_CONFUSED : (fabsf(v.speed) > 1.2f ? MOOD_EXCITED : MOOD_HAPPY);
    if (!v.connected && v.knobPresent) mood = MOOD_SAD;
    bool blink = (t % 3500) < 130;
    spinny(gx, gy, 32, knobDeg, (v.pos - 0.5f) * 2, mood, blink);

    if (v.mascotAnim && fabsf(v.speed) > 1.0f && random(100) < 35)
        burst(gx + (v.speed > 0 ? 40 : -40), gy - 30, 1, 0);

    // ---- right: info card ----
    int cx = 120, cy = 22, cw = 116, ch = 108;
    cv.fillRoundRect(cx, cy, cw, ch, 8, cPANEL);
    cv.setTextDatum(top_left);
    cv.setFont(&fonts::FreeSansBold9pt7b);
    cv.setTextColor(cACC);
    cv.drawString(v.prof ? OUT_SHORT[v.prof->mode] : "", cx + 8, cy + 5);

    // position bar
    int bx = cx + 8, by = cy + 28, bw = cw - 16;
    cv.fillRoundRect(bx, by, bw, 10, 5, cBG2);
    if (v.knobPresent) {
        int px = bx + 3 + v.pos * (bw - 18);
        cv.fillRoundRect(px, by + 1, 12, 8, 4, v.clutch ? cDIM : cACC2);
    }

    // spin speed meter
    cv.setFont(&fonts::Font0);
    cv.setTextColor(cDIM);
    cv.drawString("spin", bx, by + 16);
    int mw = bw - 28;
    cv.fillRoundRect(bx + 26, by + 15, mw, 8, 4, cBG2);
    int sp = constrain(fabsf(v.speed) / 3.0f, 0.0f, 1.0f) * mw;
    if (sp > 2) cv.fillRoundRect(bx + 26, by + 15, sp, 8, 4, cCHEEK);

    char buf[32];
    if (v.prof) {
        if (v.prof->mode == OUT_GAMEPAD) snprintf(buf, sizeof(buf), "Range  %d%%", v.prof->sens);
        else snprintf(buf, sizeof(buf), "Sens   %d", v.prof->sens);
        cv.setFont(&fonts::Font2);
        cv.setTextColor(cTEXT);
        cv.drawString(buf, bx, by + 30);
        snprintf(buf, sizeof(buf), "Fire   %s", FIRE_NAMES[v.prof->fire]);
        cv.setFont(&fonts::Font0);
        cv.setTextColor(cDIM);
        cv.drawString(buf, bx, by + 50);
        if (v.prof->invert) chip(cx + cw - 36, cy + 6, "INV", cACC2, col(0x202020));
    }
    cv.setTextColor(cDIM);
    cv.drawString(v.clutch ? "CLUTCH: knob paused" : "OPT = settings", bx, by + 64);

    if (!v.knobPresent) {
        cv.fillRoundRect(4, 112, 112, 20, 6, cCHEEK);
        cv.setTextColor(col(0x202020));
        cv.setTextDatum(middle_center);
        cv.drawString("Plug in the knob!", 60, 122);
    }
    particles();
    drawToast(t);
    push();
}

}  // namespace ui
