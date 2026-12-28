#include "fldata/flight.h"

#include <cassert>
#include <cmath>
#include <cstdio>

using fldata::flight::Input;
using fldata::flight::State;

static bool nearf(float a, float b, float eps = 1e-3f) {
    return std::fabs(a - b) <= eps;
}

int main() {
    // Identity basis faces -Z and moves straight ahead at the given speed.
    State s;
    float f[3];
    fldata::flight::forward(s, f);
    assert(nearf(f[0], 0.0f) && nearf(f[1], 0.0f) && nearf(f[2], -1.0f));

    s.speed = 60.0f;
    fldata::flight::step(s, Input{}, fldata::flight::kFixedDt);
    assert(nearf(s.pos[0], 0.0f));
    assert(nearf(s.pos[2], -60.0f * fldata::flight::kFixedDt));
    assert(nearf(s.speed, 60.0f));

    // Yaw right turns toward +X while maintaining speed.
    State y;
    y.speed = 50.0f;
    Input right;
    right.steerX = 1.0f;
    for (int i = 0; i < 120; ++i) fldata::flight::step(y, right, fldata::flight::kFixedDt);
    assert(y.yaw > 0.5f);
    assert(y.pos[0] > 0.0f);
    assert(y.roll < 0.0f);  // banks right wing down

    // Pitch up raises the nose and climbs, clamped at kMaxPitch.
    State p;
    p.speed = 50.0f;
    Input up;
    up.steerY = 1.0f;
    for (int i = 0; i < 1000; ++i) fldata::flight::step(p, up, fldata::flight::kFixedDt);
    assert(nearf(p.pitch, fldata::flight::kMaxPitch));
    assert(p.pos[1] > 0.0f);

    // Throttle accelerates and brake decelerates; speed clamps to [min,max].
    State t;
    t.speed = 30.0f;
    Input go;
    go.throttle = 1.0f;
    for (int i = 0; i < 240; ++i) fldata::flight::step(t, go, fldata::flight::kFixedDt);
    assert(nearf(t.speed, 110.0f, 0.05f));
    Input stop;
    stop.throttle = -1.0f;
    for (int i = 0; i < 10000; ++i) fldata::flight::step(t, stop, fldata::flight::kFixedDt);
    assert(nearf(t.speed, fldata::flight::kMinSpeed));
    for (int i = 0; i < 10000; ++i) fldata::flight::step(t, go, fldata::flight::kFixedDt);
    assert(nearf(t.speed, fldata::flight::kMaxSpeed));

    // Zero dt is a no-op; fixed-dt accumulator-equivalent steps are deterministic.
    State a, b;
    fldata::flight::step(a, right, 0.0f);
    assert(nearf(a.pos[0], 0.0f) && nearf(a.yaw, 0.0f));
    for (int i = 0; i < 240; ++i) fldata::flight::step(b, right, fldata::flight::kFixedDt);
    assert(nearf(b.yaw, 2.0f * fldata::flight::kMaxYawRate, 1e-2f));

    std::puts("flight_test OK (fixed dt = 1/120 s)");
    return 0;
}
