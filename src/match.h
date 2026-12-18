#pragma once
#include <stdint.h>

// Both tasks access this through mux. Never hold the lock across BLE calls.
class Match {
public:
    enum Phase { Idle, Homing, Walking };
    struct Report { uint32_t generation; int delta; };
    Phase phase = Idle;
    int total = 0;
    int pending = 0;

    void cancel() {
        ++generation;
        phase = Idle;
        total = pending = 0;
    }
    void start() {
        cancel();
        phase = Homing;
        pending = -8000; // cover the maximum selectable sweep
    }
    void step(int d) {
        if (phase != Walking || pending) return;
        pending = d < -total ? -total : d > 8000 - total ? 8000 - total : d;
    }
    Report next() const {
        return {generation, pending < -127 ? -127 : pending > 127 ? 127 : pending};
    }
    void sent(Report r) {
        if (generation != r.generation) return; // cancelled during notify
        pending -= r.delta;
        if (phase == Walking) total += r.delta;
        if (phase == Homing && !pending) phase = Walking;
    }
    bool canSave() const { return phase == Walking && !pending && total >= 25; }
private:
    uint32_t generation = 0;
};
