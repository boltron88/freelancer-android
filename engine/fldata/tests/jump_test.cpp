#include "fldata/jump.h"
#include <cassert>
#include <string>

using namespace fldata;

static SystemObject makeGate() {
    SystemObject o;
    o.nickname = "Li01_to_Li02";
    o.archetypeType = "JUMP_GATE";
    o.isJumpGate = true;
    o.gotoSystem = "Li02";
    o.gotoObject = "Li02_to_Li01";
    o.gotoEffect = "gate_tunnel_bretonia";
    return o;
}

int main() {
    SystemObject gate = makeGate();
    assert(jump::validTarget(gate));
    SystemObject station;
    station.dockable = true;
    assert(!jump::validTarget(station));
    SystemObject unwired = gate;
    unwired.gotoObject.clear();
    assert(!jump::validTarget(unwired));

    // Surface distance <= 1000 m is in range; hull radius is subtracted.
    assert(!jump::inRange(5000.0f, 600.0f));
    assert(jump::inRange(1600.0f, 600.0f));
    assert(jump::inRange(900.0f, 600.0f));

    jump::State s;
    assert(!jump::requestJump(s, 4, gate, false));
    assert(s.phase == jump::Phase::Idle);
    assert(jump::requestJump(s, 4, gate, true));
    assert(s.phase == jump::Phase::Approach);
    assert(s.gateIndex == 4);
    assert(s.destSystem == "Li02");
    assert(s.exitObject == "Li02_to_Li01");
    assert(!jump::requestJump(s, 5, gate, true));
    assert(jump::fade(s) == 0.0f);

    // Halfway: active, no fade yet.
    assert(!jump::step(s, 1.25f));
    assert(jump::fade(s) == 0.0f);
    // Last 0.8 s ramps fade to full.
    assert(!jump::step(s, 0.50f));  // 1.75 s: fade just under way
    assert(jump::fade(s) > 0.0f && jump::fade(s) < 1.0f);
    assert(jump::step(s, 0.35f) == false);  // 2.10 s
    assert(jump::fade(s) > 0.4f && jump::fade(s) < 1.0f);
    assert(jump::step(s, 0.40f));  // 2.50 s completes
    assert(s.elapsed == jump::kJumpDuration);

    jump::reset(s);
    assert(s.phase == jump::Phase::Idle);
    assert(s.gateIndex == -1);
    assert(s.destSystem.empty());
    assert(!jump::step(s, 1.0f));
    return 0;
}
