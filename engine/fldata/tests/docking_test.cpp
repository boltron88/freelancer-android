#include "fldata/docking.h"

#include <cassert>
#include <cmath>

using namespace fldata::docking;

int main() {
    State s;
    assert(s.phase == Phase::Free);

    // Reject invalid requests while Free.
    assert(!requestDock(s, 3, true, false));
    assert(!requestDock(s, 3, false, true));
    assert(!requestDock(s, -1, true, true));
    assert(s.phase == Phase::Free);
    assert(!requestLaunch(s));
    assert(s.phase == Phase::Free);

    // Valid dock request -> Docking; repeated request is ignored.
    assert(requestDock(s, 7, true, true));
    assert(s.phase == Phase::Docking);
    assert(s.targetIndex == 7);
    assert(s.dockedIndex == -1);
    assert(!requestDock(s, 8, true, true));

    // Timer waits for kDockDuration, then Docked.
    step(s, kDockDuration * 0.5f);
    assert(s.phase == Phase::Docking);
    step(s, 0.0f);
    assert(s.phase == Phase::Docking);
    step(s, kDockDuration * 0.5f);
    assert(s.phase == Phase::Docked);
    assert(s.dockedIndex == 7);
    assert(s.timer == 0.0f);
    assert(!requestDock(s, 8, true, true));

    // Launch only from Docked.
    assert(requestLaunch(s));
    assert(s.phase == Phase::Launching);
    assert(!requestLaunch(s));
    step(s, kLaunchDuration * 0.99f);
    assert(s.phase == Phase::Launching);
    // dockedIndex remains available during Launching for launch positioning.
    assert(s.dockedIndex == 7);
    step(s, kLaunchDuration * 0.02f);
    assert(s.phase == Phase::Free);
    assert(s.targetIndex == -1);
    assert(s.dockedIndex == -1);

    // Can dock again after launch.
    assert(requestDock(s, 2, true, true));
    assert(s.phase == Phase::Docking);
    step(s, kDockDuration);
    assert(s.phase == Phase::Docked);
    assert(s.dockedIndex == 2);

    return 0;
}
