#include "fldata/tradelane.h"
#include "fldata/vfs.h"

#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

using namespace fldata;

static SystemObject makeRing(const std::string& nick, int idsName, float z,
                             const std::string& prev, const std::string& next,
                             const std::string& spaceName = "") {
    SystemObject o;
    o.nickname = nick;
    o.archetype = "Trade_Lane_Ring";
    o.archetypeType = "TRADELANE_RING";
    o.isTradelaneRing = true;
    o.idsName = idsName;
    o.prevRing = prev;
    o.nextRing = next;
    o.tradelaneSpaceName = spaceName;
    o.pos[0] = 0.0f;
    o.pos[1] = 0.0f;
    o.pos[2] = z;
    return o;
}

static SystemDefinition makeChain() {
    SystemDefinition d;
    d.objects.push_back(makeRing("R1", 260920, 0, "", "R2", "100"));
    d.objects.push_back(makeRing("R2", 260920, 5000, "R1", "R3"));
    d.objects.push_back(makeRing("R3", 260920, 10000, "R2", "R4"));
    d.objects.push_back(makeRing("R4", 260920, 15000, "R3", "", "200"));
    return d;
}

int main() {
    // Valid graph: one lane, roles, endpoints and positions.
    {
        SystemDefinition d = makeChain();
        auto g = tradelane::buildRingGraph(d);
        assert(g.unresolved.empty());
        assert(g.rings.size() == 4);
        assert(g.lanes.size() == 1);
        assert(g.lanes[0].id == 260920);
        assert(g.lanes[0].originTextId == 100);
        assert(g.lanes[0].destinationTextId == 200);
        assert(g.rings[0].role == tradelane::Role::Start);
        assert(g.rings[1].role == tradelane::Role::Middle);
        assert(g.rings[2].role == tradelane::Role::Middle);
        assert(g.rings[3].role == tradelane::Role::End);
        assert(g.rings[0].laneId == 260920);
        assert(g.rings[3].destinationTextId == 200);
        assert(g.findRingByObject(2) == 2);
        assert(g.findRingByNickname("R3") == 2);
        assert(g.findLane(260920) != nullptr);
    }
    // Dangling and asymmetric links are reported and excluded.
    {
        SystemDefinition d = makeChain();
        d.objects.push_back(makeRing("BadDangling", 260921, 20000, "", "Missing"));
        d.objects.push_back(makeRing("BadA", 260922, 25000, "", "BadB"));
        d.objects.push_back(makeRing("BadB", 260922, 30000, "", ""));
        auto g = tradelane::buildRingGraph(d);
        assert(g.lanes.size() == 1);
        assert(g.rings.size() == 4);
        auto has = [&](const std::string& n) {
            for (const auto& u : g.unresolved) {
                if (u == n) return true;
            }
            return false;
        };
        assert(has("BadDangling"));
        assert(has("BadA"));
        assert(has("BadB"));
    }
    // A closed cycle has no start ring and must be reported, not admitted.
    {
        SystemDefinition d = makeChain();
        d.objects.push_back(makeRing("CycA", 260923, 40000, "CycB", "CycB"));
        d.objects.push_back(makeRing("CycB", 260923, 45000, "CycA", "CycA"));
        auto g = tradelane::buildRingGraph(d);
        assert(g.lanes.size() == 1);
        bool cyc = false;
        for (const auto& u : g.unresolved) {
            if (u == "CycA" || u == "CycB") cyc = true;
        }
        assert(cyc);
    }

    SystemDefinition d = makeChain();
    auto g = tradelane::buildRingGraph(d);
    float forward[3] = {0, 0, 1};
    float backward[3] = {0, 0, -1};
    float shipPos[3] = {0, 0, 100};

    // Out of range rejected.
    {
        tradelane::TransitState t;
        float farPos[3] = {0, 0, -1200};
        assert(!tradelane::requestEnter(t, g, 0, farPos, forward, 0.0f, 0.0f));
        assert(t.phase == tradelane::Phase::Idle);
    }
    // Forward travel to the far end.
    {
        tradelane::TransitState t;
        assert(tradelane::requestEnter(t, g, 0, shipPos, forward, 0.0f, 0.0f));
        assert(t.phase == tradelane::Phase::Align);
        assert(t.path.size() == 4);
        assert(t.destinationTextId == 200);
        bool alignedSeen = false;
        bool transitSeen = false;
        float maxSpeed = 0.0f;
        bool done = false;
        for (int i = 0; i < 4000 && !done; ++i) {
            if (t.phase == tradelane::Phase::Transit) transitSeen = true;
            alignedSeen = alignedSeen || t.phase == tradelane::Phase::Align;
            done = tradelane::step(t, g, 1.0f / 60.0f);
            maxSpeed = std::max(maxSpeed, t.speed);
        }
        assert(alignedSeen && transitSeen);
        assert(done);
        assert(t.phase == tradelane::Phase::Idle);
        assert(t.speed == 0.0f);
        assert(maxSpeed > tradelane::kEnterSpeed);
        assert(t.pos[2] > 15000.0f + tradelane::kExitOffset - 1.0f);
    }
    // Reverse direction works from the same mid-lane setup and exits at start.
    {
        tradelane::TransitState t;
        float midPos[3] = {0, 0, 10300};
        assert(tradelane::requestEnter(t, g, 2, midPos, backward, 3.14159f, 0.0f));
        assert(t.phase == tradelane::Phase::Align);
        assert(t.path.size() == 3);  // R3 -> R2 -> R1
        assert(t.destinationTextId == 100);
        bool done = false;
        for (int i = 0; i < 4000 && !done; ++i) done = tradelane::step(t, g, 1.0f / 60.0f);
        assert(done);
        assert(t.pos[2] < -tradelane::kExitOffset + 1.0f);
    }
    // Early exit mid-lane restores idle state at the current position.
    {
        tradelane::TransitState t;
        assert(tradelane::requestEnter(t, g, 0, shipPos, forward, 0.0f, 0.0f));
        for (int i = 0; i < 30; ++i) tradelane::step(t, g, 1.0f / 60.0f);
        assert(t.phase == tradelane::Phase::Transit);
        float midPos[3] = {t.pos[0], t.pos[1], t.pos[2]};
        tradelane::cancel(t);
        assert(t.phase == tradelane::Phase::Idle);
        assert(t.path.empty());
        assert(std::fabs(t.pos[0] - midPos[0]) < 1e-4f);
        // Can re-enter a ring after cancelling.
        shipPos[0] = 0;
        shipPos[1] = 0;
        shipPos[2] = 14750;
        assert(tradelane::requestEnter(t, g, 3, shipPos, backward, 3.14159f, 0.0f));
    }

    // Retail Li01 check when the game data is available (skipped in CI).
    const char* root = std::getenv("FL_RETAIL_ROOT");
    if (!root) root = "/storage/emulated/0/Download/Program Files (x86)/Microsoft Games/Freelancer";
    Vfs vfs(root);
    SystemDefinition def;
    std::string err;
    if (loadSystem(vfs, "Li01", def, &err)) {
        auto retail = tradelane::buildRingGraph(def);
        assert(retail.rings.size() == 78);
        assert(retail.lanes.size() == 10);
        assert(retail.unresolved.empty());
        for (const auto& lane : retail.lanes) {
            assert(lane.rings.size() >= 2);
            assert(lane.originTextId > 0 && lane.destinationTextId > 0);
            assert(lane.originTextId != lane.destinationTextId);
            const auto& first = retail.rings[lane.rings.front()];
            const auto& last = retail.rings[lane.rings.back()];
            assert(first.role == tradelane::Role::Start);
            assert(last.role == tradelane::Role::End);
            assert(first.laneId == lane.id && last.laneId == lane.id);
        }
        std::printf("retail Li01: %zu rings, %zu lanes verified\n",
                    retail.rings.size(), retail.lanes.size());
    } else {
        std::printf("retail Li01 not present (%s); skipped\n", err.c_str());
    }
    return 0;
}
