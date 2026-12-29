#pragma once

// Freelancer system definition loader (universe.ini -> system INI -> archetype
// INI -> model/material paths). Paths are returned relative to the VFS root
// (normally the imported game root, with "DATA/" prefix and '/' separators).

#include "fldata/vfs.h"

#include <string>
#include <vector>

namespace fldata {

struct SystemObject {
    std::string nickname;
    std::string archetype;
    std::string archetypeType;
    std::string base;
    int idsName = 0;
    // Dockable = archetype type STATION with a berth/moor docking_sphere.
    bool dockable = false;
    // Jump devices: archetype type JUMP_GATE/JUMP_HOLE plus [Object] goto line.
    bool isJumpGate = false;
    bool isJumpHole = false;
    std::string gotoSystem;
    std::string gotoObject;
    std::string gotoEffect;
    // Tradelane rings (archetype type TRADELANE_RING) chain via nicknames.
    bool isTradelaneRing = false;
    std::string prevRing;
    std::string nextRing;
    std::string tradelaneSpaceName;
    bool isJump() const { return isJumpGate || isJumpHole; }
    bool canJump() const { return isJump() && !gotoSystem.empty(); }
    float pos[3] = {0.0f, 0.0f, 0.0f};
    float rotate[3] = {0.0f, 0.0f, 0.0f};
    bool hasRotate = false;
    std::string modelPath;
    std::vector<std::string> materialLibraries;
    float solarRadius = 0.0f;
    bool resolved = false;
    std::string error;
};

struct SystemDefinition {
    std::string nickname;
    std::string systemFile;
    int totalObjectSections = 0;
    int resolvedObjects = 0;
    std::vector<SystemObject> objects;
    std::vector<std::string> failures;
};

// Resolve universe.ini [System] nickname -> "DATA/<file>" virtual path.
bool findSystemFile(Vfs& vfs, const std::string& nickname, std::string& outPath,
                    std::string* error = nullptr);

// Load a system by universe.ini nickname (e.g. "Li01"). Never throws; missing
// archetypes/models are recorded per object and in failures.
bool loadSystem(Vfs& vfs, const std::string& nickname, SystemDefinition& out,
                std::string* error = nullptr);

struct UniverseSystem {
    std::string nickname;
    std::string file;
    std::string idsName;
    int posX = 0, posY = 0;
    bool hasPos = false;
    bool visit = false;
};

struct UniverseEdge {
    std::string from, to;
};

struct UniverseGraph {
    std::vector<UniverseSystem> systems;
    std::vector<UniverseEdge> edges;
};

// Parses universe.ini system list/positions and jump-gate destinations from
// each system file. System names are resolved by the caller.
bool loadUniverse(Vfs& vfs, UniverseGraph& out, std::string* error = nullptr);

// Projects a world x/z point into a width x height map canvas centered at
// (centerX, centerZ) with the given half-span.
void projectMapPoint(float x, float z, float centerX, float centerZ, float span,
                     float width, float height, float& outX, float& outY);

// Column-major 4x4 model matrix: T(pos) * Ry(rot.y) * Rx(rot.x) * Rz(rot.z),
// angles in degrees. Also writes the upper-left 3x3 rotation (row-major) to
// rot3 if non-null.
void objectModelMatrix(const SystemObject& obj, float out[16], float rot3[9] = nullptr);

}  // namespace fldata
