#include "fldata/tradelane.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <unordered_map>
#include <unordered_set>

namespace fldata::tradelane {
namespace {

int parseInt(const std::string& s) {
    if (s.empty()) return 0;
    char* end = nullptr;
    long v = std::strtol(s.c_str(), &end, 10);
    if (end == s.c_str()) return 0;
    return static_cast<int>(v);
}

float length3(const float* v) { return std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); }

void normalize3(float* v) {
    float len = length3(v);
    if (len > 1e-6f) {
        v[0] /= len;
        v[1] /= len;
        v[2] /= len;
    }
}

void dirToAngles(const float* dir, float& yaw, float& pitch) {
    yaw = std::atan2(dir[0], -dir[2]);
    pitch = std::asin(std::max(-1.0f, std::min(1.0f, dir[1])));
}

void anglesToDir(float yaw, float pitch, float* out) {
    float cp = std::cos(pitch);
    out[0] = std::sin(yaw) * cp;
    out[1] = std::sin(pitch);
    out[2] = -std::cos(yaw) * cp;
}

}  // namespace

const char* roleName(Role role) {
    switch (role) {
        case Role::Start: return "Start";
        case Role::Middle: return "Middle";
        case Role::End: return "End";
    }
    return "?";
}

const char* phaseName(Phase phase) {
    switch (phase) {
        case Phase::Idle: return "Idle";
        case Phase::Align: return "Align";
        case Phase::Transit: return "Transit";
    }
    return "?";
}

int RingGraph::findRingByObject(int objectIndex) const {
    for (size_t i = 0; i < rings.size(); ++i) {
        if (rings[i].objectIndex == objectIndex) return static_cast<int>(i);
    }
    return -1;
}

int RingGraph::findRingByNickname(const std::string& nickname) const {
    for (size_t i = 0; i < rings.size(); ++i) {
        if (rings[i].nickname == nickname) return static_cast<int>(i);
    }
    return -1;
}

const Lane* RingGraph::findLane(int id) const {
    for (const Lane& lane : lanes) {
        if (lane.id == id) return &lane;
    }
    return nullptr;
}

RingGraph buildRingGraph(const SystemDefinition& def) {
    struct Raw {
        int defIndex = -1;
        const SystemObject* obj = nullptr;
        int prev = -1;
        int next = -1;
        bool bad = false;
    };
    RingGraph out;
    std::vector<Raw> raw;
    std::unordered_map<std::string, int> byName;
    for (size_t i = 0; i < def.objects.size(); ++i) {
        const SystemObject& obj = def.objects[i];
        if (!obj.isTradelaneRing) continue;
        if (byName.count(obj.nickname)) {
            out.unresolved.push_back(obj.nickname);
            continue;
        }
        int idx = static_cast<int>(raw.size());
        byName[obj.nickname] = idx;
        Raw r;
        r.defIndex = static_cast<int>(i);
        r.obj = &obj;
        raw.push_back(r);
    }
    auto resolve = [&](const std::string& name) -> int {
        if (name.empty()) return -1;
        auto it = byName.find(name);
        return it == byName.end() ? -2 : it->second;
    };
    for (Raw& r : raw) {
        r.prev = resolve(r.obj->prevRing);
        r.next = resolve(r.obj->nextRing);
        if (r.prev == -2 || r.next == -2) r.bad = true;
        // A lone ring with neither link is not a usable lane.
        if (r.prev < 0 && r.next < 0) r.bad = true;
    }
    // Every link must be reciprocal; otherwise the chain topology is broken.
    for (size_t i = 0; i < raw.size(); ++i) {
        Raw& r = raw[i];
        if (r.bad) continue;
        if (r.prev >= 0 && raw[r.prev].next != static_cast<int>(i)) r.bad = true;
        if (r.next >= 0 && raw[r.next].prev != static_cast<int>(i)) r.bad = true;
    }
    // Drop rings whose only neighbor was already rejected.
    bool changed = true;
    while (changed) {
        changed = false;
        for (Raw& r : raw) {
            if (r.bad) continue;
            if (r.prev >= 0 && raw[r.prev].bad) {
                r.bad = true;
                changed = true;
            }
            if (r.next >= 0 && raw[r.next].bad) {
                r.bad = true;
                changed = true;
            }
        }
    }
    for (const Raw& r : raw) {
        if (r.bad) out.unresolved.push_back(r.obj->nickname);
    }

    // Walk each chain from its start (no prev) to detect cycles.
    std::vector<std::vector<int>> chains;
    std::vector<bool> visited(raw.size(), false);
    for (size_t i = 0; i < raw.size(); ++i) {
        if (raw[i].bad || raw[i].prev >= 0) continue;
        std::vector<int> chain;
        int cur = static_cast<int>(i);
        while (cur >= 0 && !raw[cur].bad && !visited[cur]) {
            visited[cur] = true;
            chain.push_back(cur);
            cur = raw[cur].next;
        }
        chains.push_back(std::move(chain));
    }
    for (size_t i = 0; i < raw.size(); ++i) {
        if (!raw[i].bad && !visited[i]) {
            out.unresolved.push_back(raw[i].obj->nickname);
            raw[i].bad = true;
        }
    }

    std::vector<int> rawToNode(raw.size(), -1);
    for (const std::vector<int>& chain : chains) {
        for (int ri : chain) {
            if (raw[ri].bad) continue;
            RingNode node;
            node.objectIndex = raw[ri].defIndex;
            node.nickname = raw[ri].obj->nickname;
            node.prevNickname = raw[ri].obj->prevRing;
            node.nextNickname = raw[ri].obj->nextRing;
            node.idsName = raw[ri].obj->idsName;
            for (int a = 0; a < 3; ++a) node.pos[a] = raw[ri].obj->pos[a];
            rawToNode[ri] = static_cast<int>(out.rings.size());
            out.rings.push_back(node);
        }
    }
    for (const std::vector<int>& chain : chains) {
        if (chain.empty()) continue;
        std::vector<int> nodeChain;
        for (int ri : chain) {
            if (raw[ri].bad) continue;
            nodeChain.push_back(rawToNode[ri]);
        }
        if (nodeChain.empty()) continue;
        Lane lane;
        lane.rings = nodeChain;
        lane.id = out.rings[nodeChain.front()].idsName;
        if (lane.id == 0) lane.id = static_cast<int>(out.lanes.size()) + 1;
        lane.originTextId = parseInt(raw[chain.front()].obj->tradelaneSpaceName);
        lane.destinationTextId = parseInt(raw[chain.back()].obj->tradelaneSpaceName);
        const size_t n = nodeChain.size();
        for (size_t k = 0; k < n; ++k) {
            RingNode& node = out.rings[nodeChain[k]];
            int rawIdx = chain[k];
            node.laneId = lane.id;
            node.role = k == 0 ? Role::Start : (k + 1 == n ? Role::End : Role::Middle);
            node.prevIndex = raw[rawIdx].prev >= 0 ? rawToNode[raw[rawIdx].prev] : -1;
            node.nextIndex = raw[rawIdx].next >= 0 ? rawToNode[raw[rawIdx].next] : -1;
            node.originTextId = lane.originTextId;
            node.destinationTextId = lane.destinationTextId;
        }
        out.lanes.push_back(std::move(lane));
    }
    return out;
}

bool transitActive(const TransitState& t) { return t.phase != Phase::Idle; }

bool requestEnter(TransitState& t, const RingGraph& g, int ringObjectIndex,
                  const float shipPos[3], const float shipForward[3],
                  float shipYaw, float shipPitch) {
    if (t.phase != Phase::Idle) return false;
    int nodeIdx = g.findRingByObject(ringObjectIndex);
    if (nodeIdx < 0) return false;
    const RingNode& ring = g.rings[nodeIdx];
    float dx = ring.pos[0] - shipPos[0];
    float dy = ring.pos[1] - shipPos[1];
    float dz = ring.pos[2] - shipPos[2];
    if (std::sqrt(dx * dx + dy * dy + dz * dz) > kMountRange) return false;
    if (ring.nextIndex < 0 && ring.prevIndex < 0) return false;

    bool goForward = true;
    if (ring.nextIndex >= 0 && ring.prevIndex >= 0) {
        auto score = [&](int neighbor) {
            const RingNode& n = g.rings[neighbor];
            float v[3] = {n.pos[0] - ring.pos[0], n.pos[1] - ring.pos[1], n.pos[2] - ring.pos[2]};
            normalize3(v);
            return v[0] * shipForward[0] + v[1] * shipForward[1] + v[2] * shipForward[2];
        };
        goForward = score(ring.nextIndex) >= score(ring.prevIndex);
    } else if (ring.nextIndex < 0) {
        goForward = false;
    }

    const Lane* lane = g.findLane(ring.laneId);
    if (!lane) return false;

    t = TransitState{};
    t.phase = Phase::Align;
    t.laneId = lane->id;
    t.destinationTextId = goForward ? lane->destinationTextId : lane->originTextId;
    t.entryRing = nodeIdx;
    t.path.push_back(nodeIdx);
    int cur = nodeIdx;
    while (true) {
        const RingNode& n = g.rings[cur];
        int nb = goForward ? n.nextIndex : n.prevIndex;
        if (nb < 0) break;
        if (std::find(t.path.begin(), t.path.end(), nb) != t.path.end()) break;
        t.path.push_back(nb);
        cur = nb;
    }
    t.segment = 1;
    t.phaseTime = 0.0f;
    t.speed = 0.0f;
    for (int a = 0; a < 3; ++a) {
        t.pos[a] = shipPos[a];
        t.startPos[a] = shipPos[a];
    }
    t.yaw = shipYaw;
    t.pitch = shipPitch;
    anglesToDir(shipYaw, shipPitch, t.dir);
    if (t.path.size() >= 2) {
        const RingNode& first = g.rings[t.path[0]];
        const RingNode& second = g.rings[t.path[1]];
        for (int a = 0; a < 3; ++a) t.dir[a] = second.pos[a] - first.pos[a];
        normalize3(t.dir);
    }
    return true;
}

bool step(TransitState& t, const RingGraph& g, float dt) {
    if (t.phase == Phase::Idle) return false;
    if (t.phase == Phase::Align) {
        t.phaseTime += dt;
        float alpha = std::min(1.0f, t.phaseTime / kAlignDuration);
        const RingNode& entry = g.rings[t.path[0]];
        for (int a = 0; a < 3; ++a) {
            t.pos[a] = t.startPos[a] + (entry.pos[a] - t.startPos[a]) * alpha;
        }
        dirToAngles(t.dir, t.yaw, t.pitch);
        if (alpha >= 1.0f) {
            if (t.path.size() < 2) {
                t.phase = Phase::Idle;
                t.path.clear();
                return true;
            }
            t.phase = Phase::Transit;
            t.phaseTime = 0.0f;
            t.speed = kEnterSpeed;
            t.segment = 1;
            for (int a = 0; a < 3; ++a) t.pos[a] = entry.pos[a];
        }
        return false;
    }

    t.speed = std::min(kCruiseSpeed, t.speed + kAccel * dt);
    float remaining = t.speed * dt;
    while (remaining > 0.0f && t.segment < static_cast<int>(t.path.size())) {
        const RingNode& target = g.rings[t.path[t.segment]];
        float v[3] = {target.pos[0] - t.pos[0], target.pos[1] - t.pos[1],
                      target.pos[2] - t.pos[2]};
        float dist = length3(v);
        if (dist < 1e-3f) {
            if (t.segment == static_cast<int>(t.path.size()) - 1) {
                for (int a = 0; a < 3; ++a) t.pos[a] = target.pos[a] + t.dir[a] * kExitOffset;
                t.phase = Phase::Idle;
                t.path.clear();
                t.speed = 0.0f;
                return true;
            }
            ++t.segment;
            continue;
        }
        for (int a = 0; a < 3; ++a) t.dir[a] = v[a] / dist;
        dirToAngles(t.dir, t.yaw, t.pitch);
        if (remaining < dist) {
            for (int a = 0; a < 3; ++a) t.pos[a] += t.dir[a] * remaining;
            remaining = 0.0f;
        } else {
            remaining -= dist;
            for (int a = 0; a < 3; ++a) t.pos[a] = target.pos[a];
            if (t.segment == static_cast<int>(t.path.size()) - 1) {
                for (int a = 0; a < 3; ++a) t.pos[a] = target.pos[a] + t.dir[a] * kExitOffset;
                t.phase = Phase::Idle;
                t.path.clear();
                t.speed = 0.0f;
                return true;
            }
            ++t.segment;
        }
    }
    return false;
}

void cancel(TransitState& t) { t = TransitState{}; }

}  // namespace fldata::tradelane
