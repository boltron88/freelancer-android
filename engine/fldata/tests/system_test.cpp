#include "fldata/system.h"
#include "fldata/vfs.h"

#include <cassert>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

namespace fs = std::filesystem;

static void writeFile(const fs::path& p, const std::string& text) {
    fs::create_directories(p.parent_path());
    std::ofstream out(p, std::ios::binary);
    out << text;
}

int main() {
    fs::path root = fs::temp_directory_path() / "fldata_system_test";
    fs::remove_all(root);
    fs::create_directories(root);

    writeFile(root / "DATA/UNIVERSE/universe.ini",
        "[System]\n"
        "nickname = Li01\n"
        "file = Systems\\Li01\\Li01.ini\n"
        "pos = 7, 8\n"
        "strid_name = 196609\n"
        "visit = 1\n"
        "[System]\n"
        "nickname = Other\n"
        "file = Universe\\Systems\\Other\\Other.ini\n"
        "pos = 3, 4\n"
        "strid_name = 196610\n");
    writeFile(root / "DATA/UNIVERSE/SYSTEMS/OTHER/Other.ini",
        "[Object]\n"
        "nickname = gate_back\n"
        "pos = 0, 0, 0\n"
        "Archetype = gate_a\n"
        "goto = Li01, Li01_to_Other, gate_tunnel\n");
    writeFile(root / "DATA/UNIVERSE/SYSTEMS/LI01/Li01.ini",
        "[Object]\n"
        "nickname = st1\n"
        "pos = 10, 20, 30\n"
        "rotate = 0, 90, 0\n"
        "Archetype = station_a\n"
        "[Object]\n"
        "nickname = ship1\n"
        "pos = -1, 2, 3\n"
        "Archetype = ship_a\n"
        "[Object]\n"
        "nickname = ghost\n"
        "pos = 0, 0, 0\n"
        "Archetype = missing_a\n"
        "[Object]\n"
        "nickname = badmodel\n"
        "pos = 0, 0, 0\n"
        "Archetype = bad_model_a\n"
        "[Object]\n"
        "nickname = gate_to_other\n"
        "pos = 100, 0, 200\n"
        "Archetype = gate_a\n"
        "goto = Other, Other_exit, gate_tunnel\n"
        "[Object]\n"
        "nickname = hole_to_other\n"
        "pos = -100, 0, -200\n"
        "Archetype = hole_a\n"
        "goto = Other, Other_hole_exit\n");
    writeFile(root / "DATA/SOLAR/solararch.ini",
        "[Solar]\n"
        "nickname = station_a\n"
        "type = STATION\n"
        "DA_archetype = solar\\station.cmp\n"
        "material_library = solar\\station.mat\n"
        "solar_radius = 600\n"
        "[Solar]\n"
        "nickname = bad_model_a\n"
        "DA_archetype = solar\\does_not_exist.cmp\n"
        "[Solar]\n"
        "nickname = gate_a\n"
        "type = JUMP_GATE\n"
        "DA_archetype = solar\\station.cmp\n"
        "material_library = solar\\station.mat\n"
        "solar_radius = 600\n"
        "[Solar]\n"
        "nickname = hole_a\n"
        "type = JUMP_HOLE\n"
        "DA_archetype = solar\\station.cmp\n");
    writeFile(root / "DATA/SHIPS/shiparch.ini",
        "[Ship]\n"
        "nickname = ship_a\n"
        "DA_archetype = ships\\fighter.cmp\n"
        "material_library = ships\\fighter.mat\n");
    writeFile(root / "DATA/SOLAR/station.cmp", "dummy");
    writeFile(root / "DATA/SOLAR/station.mat", "dummy");
    writeFile(root / "DATA/SHIPS/fighter.cmp", "dummy");
    writeFile(root / "DATA/SHIPS/fighter.mat", "dummy");

    fldata::Vfs vfs(root.string());
    std::string err;
    std::string sysPath;
    assert(fldata::findSystemFile(vfs, "li01", sysPath, &err));
    assert(sysPath == "DATA/UNIVERSE/Systems/Li01/Li01.ini");
    assert(!fldata::findSystemFile(vfs, "Nope", sysPath, &err));

    fldata::SystemDefinition def;
    assert(fldata::loadSystem(vfs, "Li01", def, &err));
    assert(def.totalObjectSections == 6);
    assert(def.resolvedObjects == 4);
    assert(def.objects.size() == 6);
    assert(def.objects[0].resolved);
    assert(def.objects[0].nickname == "st1");
    assert(def.objects[0].archetypeType == "STATION");
    assert(def.objects[0].modelPath == "DATA/solar/station.cmp");
    assert(def.objects[0].materialLibraries.size() == 1);
    assert(def.objects[0].materialLibraries[0] == "DATA/solar/station.mat");
    assert(std::fabs(def.objects[0].pos[0] - 10.0f) < 1e-4f);
    assert(std::fabs(def.objects[0].rotate[1] - 90.0f) < 1e-4f);
    assert(def.objects[0].hasRotate);
    assert(def.objects[1].resolved);
    assert(def.objects[1].modelPath == "DATA/ships/fighter.cmp");
    assert(!def.objects[2].resolved);
    assert(def.objects[2].error.find("archetype not found") != std::string::npos);
    assert(!def.objects[3].resolved);
    assert(def.objects[3].error.find("model not found") != std::string::npos);
    assert(def.failures.size() == 2);
    assert(def.failures[0].find("ghost") != std::string::npos);
    assert(def.failures[1].find("badmodel") != std::string::npos);
    const auto& gate = def.objects[4];
    assert(gate.resolved && gate.isJumpGate && !gate.isJumpHole && gate.canJump());
    assert(gate.gotoSystem == "Other");
    assert(gate.gotoObject == "Other_exit");
    assert(gate.gotoEffect == "gate_tunnel");
    const auto& hole = def.objects[5];
    assert(hole.resolved && !hole.isJumpGate && hole.isJumpHole && hole.canJump());
    assert(hole.gotoSystem == "Other");
    assert(hole.gotoObject == "Other_hole_exit");
    assert(hole.gotoEffect.empty());

    float m[16], r3[9];
    fldata::objectModelMatrix(def.objects[0], m, r3);
    float px = m[0] * 1.0f + m[12];
    float py = m[1] * 1.0f + m[13];
    float pz = m[2] * 1.0f + m[14];
    assert(std::fabs(px - 10.0f) < 1e-3f);
    assert(std::fabs(py - 20.0f) < 1e-3f);
    assert(std::fabs(pz - 29.0f) < 1e-3f);
    assert(std::fabs(r3[2] - 1.0f) < 1e-4f);  // yaw 90: +X -> -Z
    assert(std::fabs(r3[6] + 1.0f) < 1e-4f);  // +X -> -Z

    // Universe map graph + file-format names/positions.
    fldata::UniverseGraph graph;
    assert(fldata::loadUniverse(vfs, graph, &err));
    assert(graph.systems.size() == 2);
    assert(graph.systems[0].nickname == "Li01");
    assert(graph.systems[0].posX == 7 && graph.systems[0].posY == 8);
    assert(graph.systems[0].hasPos && graph.systems[0].visit);
    assert(graph.systems[0].idsName == "196609");
    assert(graph.systems[1].nickname == "Other" && !graph.systems[1].visit);
    assert(graph.edges.size() == 2);
    assert(graph.edges[0].from == "Li01" && graph.edges[0].to == "Other");
    assert(graph.edges[1].from == "Other" && graph.edges[1].to == "Li01");

    // Map projection: center -> canvas center, +x right, +z up, fits bounds.
    float mx = 0, my = 0;
    fldata::projectMapPoint(100, 200, 100, 200, 1000, 800, 600, mx, my);
    assert(std::fabs(mx - 400.0f) < 1e-3f && std::fabs(my - 300.0f) < 1e-3f);
    fldata::projectMapPoint(1100, 200, 100, 200, 1000, 800, 600, mx, my);
    assert(mx > 400.0f && std::fabs(my - 300.0f) < 1e-3f);
    fldata::projectMapPoint(100, 1200, 100, 200, 1000, 800, 600, mx, my);
    assert(my < 300.0f && std::fabs(mx - 400.0f) < 1e-3f);
    assert(mx >= 0.0f && mx <= 800.0f && my >= 0.0f && my <= 600.0f);

    fs::remove_all(root);
    std::cout << "system_test passed\n";
    return 0;
}
