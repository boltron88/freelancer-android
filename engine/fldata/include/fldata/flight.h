#pragma once
// Fixed-timestep ship flight model shared by the Vulkan renderer and host tests.
// Units are metres and seconds; +X right, +Y up, -Z forward at identity.
#include <algorithm>
#include <cmath>

namespace fldata {
namespace flight {

constexpr float kFixedDt = 1.0f / 120.0f;
constexpr float kMaxYawRate = 1.1f;       // rad/s
constexpr float kMaxPitchRate = 0.9f;     // rad/s
constexpr float kMaxPitch = 1.2f;         // ~69 deg
constexpr float kMaxBank = 0.55f;         // rad
constexpr float kBankResponse = 4.0f;     // 1/s
constexpr float kThrottleAccel = 40.0f;   // m/s^2 at full deflection
constexpr float kMinSpeed = 0.0f;
constexpr float kMaxSpeed = 250.0f;       // m/s

struct Input {
    float steerX = 0.0f;  // -1 left .. +1 right
    float steerY = 0.0f;  // -1 nose down .. +1 nose up
    float throttle = 0.0f; // -1 brake/reverse thrust .. +1 accelerate
};

struct State {
    float pos[3] = {0.0f, 0.0f, 0.0f};
    float yaw = 0.0f;
    float pitch = 0.0f;
    float roll = 0.0f;
    float speed = 30.0f;
};

inline float clampf(float v, float lo, float hi) {
    return std::max(lo, std::min(hi, v));
}

// Yaw right / pitch up / roll right basis, row-major R = Ry(yaw)*Rx(pitch)*Rz(roll).
inline void basis(const State& s, float r[3][3]) {
    const float cy = std::cos(s.yaw), sy = std::sin(s.yaw);
    const float cp = std::cos(s.pitch), sp = std::sin(s.pitch);
    const float cr = std::cos(s.roll), sr = std::sin(s.roll);
    // Ry uses the right-turn-positive convention: R*(0,0,-1) = (sin yaw,0,-cos yaw).
    r[0][0] = cy * cr - sy * sp * sr;
    r[0][1] = -cy * sr - sy * sp * cr;
    r[0][2] = -sy * cp;
    r[1][0] = cp * sr;
    r[1][1] = cp * cr;
    r[1][2] = -sp;
    r[2][0] = sy * cr + cy * sp * sr;
    r[2][1] = -sy * sr + cy * sp * cr;
    r[2][2] = cy * cp;
}

inline void forward(const State& s, float out[3]) {
    float r[3][3];
    basis(s, r);
    out[0] = -r[0][2];
    out[1] = -r[1][2];
    out[2] = -r[2][2];
}

inline void step(State& s, const Input& in, float dt) {
    if (dt <= 0.0f) return;
    const float sx = clampf(in.steerX, -1.0f, 1.0f);
    const float sy = clampf(in.steerY, -1.0f, 1.0f);
    const float th = clampf(in.throttle, -1.0f, 1.0f);

    s.yaw += sx * kMaxYawRate * dt;
    s.pitch = clampf(s.pitch + sy * kMaxPitchRate * dt, -kMaxPitch, kMaxPitch);
    // Bank into turns; hold attitude when steering is neutral.
    const float targetRoll = -sx * kMaxBank;
    const float blend = clampf(kBankResponse * dt, 0.0f, 1.0f);
    s.roll += (targetRoll - s.roll) * blend;

    s.speed = clampf(s.speed + th * kThrottleAccel * dt, kMinSpeed, kMaxSpeed);
    float f[3];
    forward(s, f);
    s.pos[0] += f[0] * s.speed * dt;
    s.pos[1] += f[1] * s.speed * dt;
    s.pos[2] += f[2] * s.speed * dt;
}

}  // namespace flight
}  // namespace fldata
