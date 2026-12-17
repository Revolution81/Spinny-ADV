#pragma once
#include <M5Cardputer.h>
#include "settings.h"

struct Theme {
    const char* name;
    uint32_t bg, bg2, panel, accent, accent2, body, text, dim, cheek;
};
static const int THEME_COUNT = 4;
extern const Theme THEMES[THEME_COUNT];

// What the screens need to know about the world
struct View {
    bool  connected   = false;
    bool  knobPresent = false;
    bool  clutch      = false;
    float pos         = 0.5f;  // calibrated knob position 0..1
    float speed       = 0;     // sweeps per second, signed
    int   batt        = -1;    // %, -1 unknown
    const Profile* prof = nullptr;
    const char* btName = "";
    uint8_t bonds     = 0;
    uint32_t now      = 0;
    bool  mascotAnim  = true;
    bool  advertising = false;
    const char* btAddr = "";
    bool  linking     = false;   // PC connected, link not secured yet
    uint32_t linkSecs = 0;
};

enum Mood { MOOD_HAPPY, MOOD_EXCITED, MOOD_CONFUSED, MOOD_SAD, MOOD_SLEEPY };

namespace ui {
extern M5Canvas cv;

void begin();
void setTheme(int i);
uint16_t col(uint32_t rgb);
uint16_t C_BG(); uint16_t C_BG2(); uint16_t C_PANEL(); uint16_t C_ACC(); uint16_t C_ACC2();
uint16_t C_BODY(); uint16_t C_TEXT(); uint16_t C_DIM(); uint16_t C_CHEEK();
void push();

// pieces
void background(uint32_t t);
void spinny(int cx, int cy, int r, float knobDeg, float look, Mood mood, bool blink);
void btIcon(int x, int y, uint16_t c);
void battery(int x, int y, int pct);
void statusBar(const View& v);
void chip(int x, int y, const char* txt, uint16_t bg, uint16_t fg);
void burst(int x, int y, int n, int kind);   // kind 0 star, 1 heart
void particles();
void toast(const char* msg, uint32_t until);

// full screens
void drawSplash(uint32_t t);
void drawPairing(const View& v);
void drawPlay(const View& v);
}
