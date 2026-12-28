#pragma once

// Jump gate/hole activation and transition state machine.
// Pure logic so goto resolution and timing stay unit-testable.

#include "fldata/system.h"
#include <algorithm>
#include <string>

namespace fldata {
namespace jump {

constexpr float kJumpDuration = 2.5f;
constexpr float kFadeLead = 0.8f;
constexpr float kJumpRange = 1000.0f;  // metres outside hull radius

enum class Phase { Idle, Approach };

struct State {
    Phase phase = Phase::Idle;
    int gateIndex = -1;
    float elapsed = 0.0f;
    std::string destSystem;
    std::string exitObject;
};

inline float surfaceDistance(float dist, float radius) {
    return std::max(0.0f, dist - radius);
}

inline bool inRange(float dist, float radius) {
    return surfaceDistance(dist, radius) <= kJumpRange;
}

inline bool validTarget(const SystemObject& o) {
    return (o.isJumpGate || o.isJumpHole) && !o.gotoSystem.empty() && !o.gotoObject.empty();
}

inline bool requestJump(State& s, int gateIndex, const SystemObject& o, bool freeAndInRange) {
    if (s.phase != Phase::Idle || gateIndex < 0 || !freeAndInRange || !validTarget(o)) return false;
    s.phase = Phase::Approach;
    s.gateIndex = gateIndex;
    s.elapsed = 0.0f;
    s.destSystem = o.gotoSystem;
    s.exitObject = o.gotoObject;
    return true;
}

// Returns true when the approach completes this step.
inline bool step(State& s, float dt) {
    if (s.phase != Phase::Approach || dt <= 0.0f) return false;
    s.elapsed += dt;
    if (s.elapsed >= kJumpDuration) {
        s.elapsed = kJumpDuration;
        return true;
    }
    return false;
}

inline float fade(const State& s) {
    if (s.phase != Phase::Approach) return 0.0f;
    return std::max(0.0f, std::min(1.0f, (s.elapsed - (kJumpDuration - kFadeLead)) / kFadeLead));
}

inline void reset(State& s) {
    s.phase = Phase::Idle;
    s.gateIndex = -1;
    s.elapsed = 0.0f;
    s.destSystem.clear();
    s.exitObject.clear();
}

}  // namespace jump
}  // namespace fldata
