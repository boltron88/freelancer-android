#pragma once

#include "fldata/system.h"

#include <string>
#include <vector>

namespace fldata::tradelane {

constexpr float kMountRange = 900.0f;
constexpr float kAlignDuration = 0.35f;
constexpr float kEnterSpeed = 400.0f;
constexpr float kCruiseSpeed = 4500.0f;
constexpr float kAccel = 3500.0f;
constexpr float kExitOffset = 350.0f;

enum class Role { Start, Middle, End };
const char* roleName(Role role);

struct RingNode {
    int objectIndex = -1;
    std::string nickname;
    std::string prevNickname;
    std::string nextNickname;
    int laneId = 0;
    int idsName = 0;
    Role role = Role::Middle;
    int prevIndex = -1;
    int nextIndex = -1;
    int originTextId = 0;
    int destinationTextId = 0;
    float pos[3] = {0, 0, 0};
};

struct Lane {
    int id = 0;
    std::vector<int> rings;  // node indices in start->end order
    int originTextId = 0;
    int destinationTextId = 0;
};

struct RingGraph {
    std::vector<RingNode> rings;
    std::vector<Lane> lanes;
    // Rings rejected while building the graph (dangling/mislinked/cyclic).
    std::vector<std::string> unresolved;
    int findRingByObject(int objectIndex) const;
    int findRingByNickname(const std::string& nickname) const;
    const Lane* findLane(int id) const;
};

RingGraph buildRingGraph(const SystemDefinition& def);

enum class Phase { Idle, Align, Transit };
const char* phaseName(Phase phase);

struct TransitState {
    Phase phase = Phase::Idle;
    int laneId = 0;
    int destinationTextId = 0;
    int entryRing = -1;
    std::vector<int> path;       // graph node indices, entry ring .. far ring
    int segment = 0;             // target node index in path (starts at 1)
    float phaseTime = 0.0f;
    float speed = 0.0f;
    float pos[3] = {0, 0, 0};
    float dir[3] = {0, 0, -1};
    float yaw = 0.0f;
    float pitch = 0.0f;
    float startPos[3] = {0, 0, 0};
};

bool transitActive(const TransitState& t);

// Mount a targeted ring when in range. Picks the direction whose next ring is
// closer to the ship's forward vector, so both lane directions work.
bool requestEnter(TransitState& t, const RingGraph& g, int ringObjectIndex,
                  const float shipPos[3], const float shipForward[3],
                  float shipYaw, float shipPitch);

// Advance ship through Align/Transit. Returns true on arrival at the far ring
// (phase becomes Idle again).
bool step(TransitState& t, const RingGraph& g, float dt);

void cancel(TransitState& t);

}  // namespace fldata::tradelane
