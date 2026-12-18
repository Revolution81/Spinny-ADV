#include "settings.h"
#include "match.h"
#include <cassert>

int main() {
    Match m;
    m.start();
    auto stale = m.next();
    m.step(60);
    assert(m.pending == -8000 && !m.canSave());
    m.cancel();
    m.sent(stale);
    assert(!m.next().delta && !m.canSave());
    m.start();
    m.sent(stale);
    int distance = 0;
    while (m.phase == Match::Homing) {
        auto r = m.next();
        assert(r.delta >= -127 && r.delta < 0);
        distance += r.delta;
        m.sent(r);
    }
    assert(distance == -8000 && m.total == 0);
    m.step(-8);
    assert(!m.pending);
    m.step(24);
    m.sent(m.next());
    assert(!m.canSave());
    m.step(8);
    auto retry = m.next(); // simulate rejected notification
    assert(!m.canSave() && m.next().delta == retry.delta && m.total == 24);
    m.sent(m.next());
    assert(m.canSave() && m.total == 32);
    for (int i=0; i<140; ++i) { m.step(60); m.sent(m.next()); }
    assert(m.total == 8000 && !m.pending);
    m.step(-25);
    m.sent(m.next());
    assert(m.total == 7975);
    m.cancel();
    assert(!m.canSave());

    Settings s{};
    loadSettings(s);
    assert(s.count == 3 && s.prof[2].sens == 1600);
    for (int v=4; v<=6; ++v) {
        SettingsV6 o{};
        o.magic = 0x5B00 + v;
        o.active = v == 6 ? 1 : 2;
        o.prof[o.active] = presetProfile(1);
        o.prof[o.active].invert = 1;
        o.prof[o.active].sens = 473;
        Preferences().putBytes("cfg", &o, sizeof(o));
        loadSettings(s);
        assert(s.active == 1 && s.prof[1].sens == 473 && s.prof[1].invert == (v!=4));
        assert(blob.size() == sizeof(s));
    }
    SettingsV7 old{};
    old.magic = 0x5B07;
    old.active = 2;
    old.prof[2] = presetProfile(2);
    Preferences().putBytes("cfg", &old, sizeof(old));
    loadSettings(s);
    assert(s.active == 2 && s.prof[2].sens == 1600);
    defaultSettings(s);
    s.count = 8; s.active = 7; s.padDevice = 1;
    for (int i=3; i<8; ++i) s.prof[i] = presetProfile(0);
    s.prof[7].mode = OUT_GAMEPAD; s.prof[7].sens = 65; s.prof[7].fire = FIRE_PAD_A;
    saveSettings(s);
    Settings copy{};
    loadSettings(copy);
    assert(!memcmp(&s, &copy, sizeof(s)));
    s.theme = s.dim = s.active = s.prof[0].mode = s.prof[1].fire = 255;
    s.prof[0].fire = FIRE_PAD_A;
    memset(s.btName,'X',sizeof(s.btName));
    saveSettings(s);
    loadSettings(copy);
    assert(copy.theme < THEME_COUNT && copy.dim < DIM_COUNT && copy.active == 0);
    assert(copy.prof[0].mode == OUT_MOUSE && copy.prof[0].fire == FIRE_MOUSE_L);
    assert(copy.prof[1].fire < FIRE_COUNT && copy.btName[19] == 0);
    assert(copy.prof[7].sens == 65);
    puts("Match paddle and settings checks passed");
}
