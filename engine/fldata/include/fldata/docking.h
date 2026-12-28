#pragma once

// Targeting/docking state machine: Free -> Docking -> Docked -> Launching -> Free.
// Geometry and dockability checks are caller inputs so this stays unit-testable.

namespace fldata {
namespace docking {

enum class Phase { Free, Docking, Docked, Launching };

constexpr float kDockDuration = 1.2f;
constexpr float kLaunchDuration = 1.0f;

struct State {
    Phase phase = Phase::Free;
    int targetIndex = -1;
    int dockedIndex = -1;
    float timer = 0.0f;
};

inline bool requestDock(State& s, int targetIndex, bool dockable, bool inRange) {
    if (s.phase != Phase::Free || targetIndex < 0 || !dockable || !inRange) return false;
    s.phase = Phase::Docking;
    s.targetIndex = targetIndex;
    s.timer = 0.0f;
    return true;
}

inline bool requestLaunch(State& s) {
    if (s.phase != Phase::Docked) return false;
    s.phase = Phase::Launching;
    s.timer = 0.0f;
    return true;
}

inline void step(State& s, float dt) {
    if (dt <= 0.0f) return;
    if (s.phase == Phase::Docking) {
        s.timer += dt;
        if (s.timer >= kDockDuration) {
            s.phase = Phase::Docked;
            s.dockedIndex = s.targetIndex;
            s.timer = 0.0f;
        }
    } else if (s.phase == Phase::Launching) {
        s.timer += dt;
        if (s.timer >= kLaunchDuration) {
            s.phase = Phase::Free;
            s.targetIndex = -1;
            s.dockedIndex = -1;
            s.timer = 0.0f;
        }
    }
}

inline const char* phaseName(Phase p) {
    switch (p) {
        case Phase::Free: return "Free";
        case Phase::Docking: return "Docking";
        case Phase::Docked: return "Docked";
        case Phase::Launching: return "Launching";
    }
    return "Free";
}

}  // namespace docking
}  // namespace fldata
