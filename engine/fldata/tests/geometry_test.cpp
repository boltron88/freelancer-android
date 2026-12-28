#include "fldata/geometry.h"
#include "fldata/utf.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

namespace {

int failures = 0;

#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            std::cerr << __FILE__ << ":" << __LINE__ << ": CHECK failed: " \
                      << #cond << "\n";                                      \
            ++failures;                                                      \
        }                                                                    \
    } while (false)

#define CHECK_THROWS(expr)                                                \
    do {                                                                  \
        bool threw = false;                                               \
        try {                                                             \
            static_cast<void>(expr);                                      \
        } catch (const std::exception&) {                                 \
            threw = true;                                                 \
        }                                                                 \
        if (!threw) {                                                     \
            std::cerr << __FILE__ << ":" << __LINE__                     \
                      << ": expected exception: " << #expr << "\n";       \
            ++failures;                                                   \
        }                                                                 \
    } while (false)

void appendU16(std::string& out, std::uint16_t value) {
    out.push_back(static_cast<char>(value & 0xffu));
    out.push_back(static_cast<char>((value >> 8) & 0xffu));
}

void appendU32(std::string& out, std::uint32_t value) {
    appendU16(out, static_cast<std::uint16_t>(value & 0xffffu));
    appendU16(out, static_cast<std::uint16_t>(value >> 16));
}

void appendF32(std::string& out, float value) {
    std::uint32_t bits = 0;
    std::memcpy(&bits, &value, sizeof(bits));
    appendU32(out, bits);
}

void patchU16(std::string& out, std::size_t offset, std::uint16_t value) {
    out[offset] = static_cast<char>(value & 0xffu);
    out[offset + 1] = static_cast<char>((value >> 8) & 0xffu);
}

void patchU32(std::string& out, std::size_t offset, std::uint32_t value) {
    out[offset] = static_cast<char>(value & 0xffu);
    out[offset + 1] = static_cast<char>((value >> 8) & 0xffu);
    out[offset + 2] = static_cast<char>((value >> 16) & 0xffu);
    out[offset + 3] = static_cast<char>((value >> 24) & 0xffu);
}

bool near(float a, float b) { return std::fabs(a - b) < 1e-5f; }

struct UtfNodeSpec {
    std::string name;
    bool directory = false;
    std::string data;
    std::vector<UtfNodeSpec> children;
};

UtfNodeSpec dirNode(std::string name, std::vector<UtfNodeSpec> children = {}) {
    UtfNodeSpec node;
    node.name = std::move(name);
    node.directory = true;
    node.children = std::move(children);
    return node;
}

UtfNodeSpec leafNode(std::string name, std::string data) {
    UtfNodeSpec node;
    node.name = std::move(name);
    node.data = std::move(data);
    return node;
}

// Builds a valid full-entry (0x2C) UTF container from a small node tree.
class UtfWriter {
public:
    std::string build(const UtfNodeSpec& root) {
        entries_.clear();
        names_.clear();
        data_.clear();
        names_ = std::string(4, '\0');
        entries_.emplace_back();
        fillNode(0, root);
        const std::uint32_t treeOff = 56;
        const std::uint32_t treeSize =
            static_cast<std::uint32_t>(entries_.size() * 44);
        const std::uint32_t namesOff = treeOff + treeSize;
        const std::uint32_t namesSize = static_cast<std::uint32_t>(names_.size());
        const std::uint32_t dataOff = namesOff + namesSize;
        std::string out;
        appendU32(out, 0x20465455u);
        appendU32(out, 0x101u);
        appendU32(out, treeOff);
        appendU32(out, treeSize);
        appendU32(out, 0);
        appendU32(out, 44);
        appendU32(out, namesOff);
        appendU32(out, namesSize);
        appendU32(out, namesSize);
        appendU32(out, dataOff);
        appendU32(out, 0);
        appendU32(out, 0);
        appendU32(out, 0);
        appendU32(out, 0);
        for (const Entry& e : entries_) {
            appendU32(out, e.next);
            appendU32(out, e.name);
            appendU32(out, e.flags);
            appendU32(out, e.sharing);
            appendU32(out, e.child);
            appendU32(out, e.alloc);
            appendU32(out, e.used);
            appendU32(out, e.unc);
            appendU32(out, e.createTime);
            appendU32(out, e.accessTime);
            appendU32(out, e.modifyTime);
        }
        out += names_;
        out += data_;
        return out;
    }

private:
    struct Entry {
        std::uint32_t next = 0;
        std::uint32_t name = 0;
        std::uint32_t flags = 0;
        std::uint32_t sharing = 0;
        std::uint32_t child = 0;
        std::uint32_t alloc = 0;
        std::uint32_t used = 0;
        std::uint32_t unc = 0;
        std::uint32_t createTime = 0;
        std::uint32_t accessTime = 0;
        std::uint32_t modifyTime = 0;
    };

    std::vector<Entry> entries_;
    std::string names_;
    std::string data_;

    std::uint32_t addName(std::string_view text) {
        const std::uint32_t offset = static_cast<std::uint32_t>(names_.size());
        names_.append(text);
        names_.push_back('\0');
        return offset;
    }

    std::uint32_t addData(std::string_view payload) {
        const std::uint32_t offset = static_cast<std::uint32_t>(data_.size());
        data_.append(payload);
        return offset;
    }

    void fillNode(std::size_t index, const UtfNodeSpec& node);
};

void UtfWriter::fillNode(std::size_t index, const UtfNodeSpec& node) {
    entries_[index].name = addName(node.name);
    if (!node.directory) {
        entries_[index].flags = 0x80;
        entries_[index].child = addData(node.data);
        entries_[index].alloc = static_cast<std::uint32_t>(node.data.size());
        entries_[index].used = entries_[index].alloc;
        entries_[index].unc = entries_[index].alloc;
        return;
    }
    entries_[index].flags = 0x10;
    if (node.children.empty()) {
        return;
    }
    std::vector<std::size_t> kids;
    kids.reserve(node.children.size());
    for (std::size_t i = 0; i < node.children.size(); ++i) {
        kids.push_back(entries_.size());
        entries_.emplace_back();
    }
    entries_[index].child = static_cast<std::uint32_t>(kids.front() * 44);
    for (std::size_t i = 0; i < kids.size(); ++i) {
        if (i + 1 < kids.size()) {
            entries_[kids[i]].next = static_cast<std::uint32_t>(kids[i + 1] * 44);
        }
    }
    for (std::size_t i = 0; i < kids.size(); ++i) {
        fillNode(kids[i], node.children[i]);
    }
}

std::string makeMeshData(std::uint32_t version, std::uint32_t primitive,
                         std::uint16_t format,
                         const std::vector<std::tuple<std::uint32_t, std::uint16_t,
                                                      std::uint16_t, std::uint16_t>>& groups,
                         const std::vector<std::uint16_t>& indices,
                         std::string_view vertices, std::uint16_t vertexCount) {
    std::string out;
    appendU32(out, version);
    appendU32(out, primitive);
    appendU16(out, static_cast<std::uint16_t>(groups.size()));
    appendU16(out, static_cast<std::uint16_t>(indices.size()));
    appendU16(out, format);
    appendU16(out, vertexCount);
    for (const auto& g : groups) {
        appendU32(out, std::get<0>(g));
        appendU16(out, std::get<1>(g));
        appendU16(out, std::get<2>(g));
        appendU16(out, std::get<3>(g));
        appendU16(out, static_cast<std::uint16_t>(0x00ccu));
    }
    for (std::uint16_t index : indices) {
        appendU16(out, index);
    }
    out.append(vertices.data(), vertices.size());
    return out;
}

std::string makeMeshRef(std::uint32_t meshId, std::uint16_t vertexStart,
                        std::uint16_t vertexCount, std::uint16_t indexStart,
                        std::uint16_t indexCount, std::uint16_t groupStart,
                        std::uint16_t groupCount) {
    std::string out;
    appendU32(out, 60);
    appendU32(out, meshId);
    appendU16(out, vertexStart);
    appendU16(out, vertexCount);
    appendU16(out, indexStart);
    appendU16(out, indexCount);
    appendU16(out, groupStart);
    appendU16(out, groupCount);
    // VMeshRef stores max/min pairs interleaved for the box.
    appendF32(out, 4.0f);
    appendF32(out, -1.0f);
    appendF32(out, 5.0f);
    appendF32(out, -2.0f);
    appendF32(out, 6.0f);
    appendF32(out, -3.0f);
    appendF32(out, 1.0f);
    appendF32(out, 2.0f);
    appendF32(out, 3.0f);
    appendF32(out, 7.5f);
    return out;
}

std::string makeWire(std::uint32_t meshId, std::uint16_t vertexStart,
                     std::uint16_t vertexCount, const std::vector<std::uint16_t>& indices,
                     std::uint16_t vertexRange) {
    std::string out;
    appendU32(out, 16);
    appendU32(out, meshId);
    appendU16(out, vertexStart);
    appendU16(out, vertexCount);
    appendU16(out, static_cast<std::uint16_t>(indices.size()));
    appendU16(out, vertexRange);
    for (std::uint16_t index : indices) {
        appendU16(out, index);
    }
    return out;
}

std::string vertex142(float x, float y, float z, std::uint32_t diffuse, float u, float v) {
    std::string out;
    appendF32(out, x);
    appendF32(out, y);
    appendF32(out, z);
    appendU32(out, diffuse);
    appendF32(out, u);
    appendF32(out, v);
    return out;
}

std::string vertex102(float x, float y, float z, float u, float v) {
    std::string out;
    appendF32(out, x);
    appendF32(out, y);
    appendF32(out, z);
    appendF32(out, u);
    appendF32(out, v);
    return out;
}

std::string vertex112(float x, float y, float z, float nx, float ny, float nz,
                      float u, float v) {
    std::string out;
    appendF32(out, x);
    appendF32(out, y);
    appendF32(out, z);
    appendF32(out, nx);
    appendF32(out, ny);
    appendF32(out, nz);
    appendF32(out, u);
    appendF32(out, v);
    return out;
}

std::string vertex212(float x, float y, float z, float nx, float ny, float nz,
                      float u, float v, float u2, float v2) {
    std::string out = vertex112(x, y, z, nx, ny, nz, u, v);
    appendF32(out, u2);
    appendF32(out, v2);
    return out;
}

std::string paddedName(const std::string& text) {
    std::string out(64, '\0');
    std::memcpy(out.data(), text.data(), std::min<std::size_t>(text.size(), 63));
    return out;
}

std::string fixPayload(float x, float y, float z) {
    std::string out;
    appendF32(out, x);
    appendF32(out, y);
    appendF32(out, z);
    const float identity[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
    for (float v : identity) {
        appendF32(out, v);
    }
    return out;
}

std::string jointRecord(const std::string& parent, const std::string& child,
                        const std::string& payload) {
    return paddedName(parent) + paddedName(child) + payload;
}

void testResourceIdAndFvf() {
    CHECK(fldata::resourceId("CART2") == 0xfdeec13eu);
    CHECK(fldata::resourceId("cart2") == 0xfdeec13eu);
    CHECK(fldata::resourceId("data.equipment.models.carts.br_cart.lod0-112.vms") ==
          0x0081d157u);
    CHECK(fldata::fvfStride(0x112) == 32u);
    CHECK(fldata::fvfStride(0x212) == 40u);
    CHECK(fldata::fvfStride(0x102) == 20u);
    CHECK(fldata::fvfStride(0x142) == 24u);
    CHECK(fldata::fvfStride(0x002) == 12u);
    CHECK(fldata::fvfStride(0x004) == 16u);
    CHECK(fldata::fvfStride(0x006) == 16u);
    CHECK(fldata::fvfStride(0x00e) == 32u);
    CHECK_THROWS(fldata::fvfStride(0x000));
    CHECK_THROWS(fldata::fvfStride(0x103));  // reserved bit 0x1
    CHECK_THROWS(fldata::fvfStride(0x902));  // > 8 texture coordinates
}

void testDirectVertexFormats() {
    std::string v112;
    v112 += vertex112(1, 2, 3, 0, 0, 1, 0.25f, 0.75f);
    v112 += vertex112(4, 5, 6, 0, 1, 0, 0.5f, 1.0f);
    const auto mesh112 = fldata::decodeMesh(
        "m112",
        makeMeshData(1, 4, 0x112, {{7, 0, 1, 3}}, {0, 1, 0}, v112, 2));
    CHECK(mesh112.vertices.size() == 2);
    CHECK(near(mesh112.vertices[0].normal.z, 1.0f));
    CHECK(mesh112.vertices[0].uvCount == 1);
    CHECK(near(mesh112.vertices[0].uv[0].y, 0.75f));
    CHECK(mesh112.groups[0].materialId == 7);

    std::string v212;
    v212 += vertex212(1, 2, 3, 0, 1, 0, 0.1f, 0.2f, 0.3f, 0.4f);
    v212 += vertex212(4, 5, 6, 1, 0, 0, 0.5f, 0.6f, 0.7f, 0.8f);
    v212 += vertex212(7, 8, 9, 0, 0, 1, 0.9f, 1.0f, 1.1f, 1.2f);
    const auto mesh212 = fldata::decodeMesh(
        "m212",
        makeMeshData(1, 4, 0x212, {{8, 0, 2, 3}}, {0, 1, 2}, v212, 3));
    CHECK(mesh212.vertices.size() == 3);
    CHECK(mesh212.vertices[2].uvCount == 2);
    CHECK(near(mesh212.vertices[2].normal.z, 1.0f));
    CHECK(near(mesh212.vertices[2].uv[1].x, 1.1f));
    CHECK(near(mesh212.vertices[2].uv[1].y, 1.2f));
}

void testModelStructures() {
    std::string vertices0;
    for (int i = 0; i < 4; ++i) {
        const float f = static_cast<float>(i);
        vertices0 += vertex142(f, 2.0f * f, 3.0f * f,
                               static_cast<std::uint32_t>(0xA000 + i), f, f + 0.5f);
    }
    const std::uint32_t cart2 = fldata::resourceId("CART2");
    const std::uint32_t metal = fldata::resourceId("METAL");
    const std::string mesh0Bytes = makeMeshData(
        1, 4, 0x142,
        {{metal, 0, 2, 3}, {cart2, 1, 3, 3}},
        {0, 1, 2, 0, 1, 2}, vertices0, 4);

    std::string vertices1;
    for (int i = 0; i < 3; ++i) {
        const float f = static_cast<float>(i + 10);
        vertices1 += vertex102(f, f + 1.0f, f + 2.0f, 0.25f, 0.5f);
    }
    const std::string mesh1Bytes = makeMeshData(
        1, 4, 0x102, {{0xdeadbeefu, 0, 2, 3}}, {0, 1, 2}, vertices1, 3);

    const std::string refBytes = makeMeshRef(
        fldata::resourceId("data.test.lod0.vms"), 0, 4, 0, 6, 0, 2);

    UtfNodeSpec root = dirNode("\\", {
        dirNode("Material library", {
            leafNode("Material count", std::string("\x02\x00\x00\x00", 4)),
            dirNode("METAL", {leafNode("Type", std::string("DcDt\0", 5))}),
            dirNode("CART2", {leafNode("Type", std::string("DcDt\0", 5))}),
        }),
        dirNode("VMeshLibrary", {
            dirNode("data.test.lod0.vms", {leafNode("VMeshData", mesh0Bytes)}),
            dirNode("data.test.lod1.vms", {leafNode("VMeshData", mesh1Bytes)}),
        }),
        dirNode("VMeshPart", {leafNode("VMeshRef", refBytes)}),
    });
    UtfWriter writer;
    const std::string utfBytes = writer.build(root);
    const fldata::UtfDocument doc = fldata::UtfDocument::parse(utfBytes);
    CHECK(!doc.hasDiagnostics());
    const fldata::Model model = fldata::parseModel(doc);
    CHECK(model.materials.size() == 2);
    CHECK(model.meshes.size() == 2);
    CHECK(model.fragments.size() == 1);
    CHECK(model.fragments[0].name.empty());
    CHECK(model.fragments[0].part.levels.size() == 1);
    CHECK(!model.compound.has_value());

    const fldata::Mesh& mesh = model.meshes[0];
    CHECK(mesh.groups.size() == 2);
    CHECK(mesh.groups[0].materialName == "METAL");
    CHECK(mesh.groups[1].materialName == "CART2");
    CHECK(mesh.vertices.size() == 4);
    CHECK(mesh.indices.size() == 6);
    CHECK(near(mesh.vertices[3].position.x, 3.0f));
    CHECK(near(mesh.vertices[3].position.z, 9.0f));
    CHECK(mesh.vertices[3].diffuse == 0xA003u);
    CHECK(near(mesh.vertices[3].uv[0].y, 3.5f));
    CHECK(model.meshes[1].groups[0].materialName.empty());
    CHECK(model.meshes[1].vertices.size() == 3);

    const fldata::MeshRef& ref = model.fragments[0].part.levels[0];
    CHECK(ref.meshId == fldata::resourceId("data.test.lod0.vms"));
    CHECK(near(ref.boundingBox.max.y, 5.0f));
    CHECK(near(ref.boundingBox.min.z, -3.0f));
    CHECK(near(ref.boundingSphere.center.y, 2.0f));
    CHECK(near(ref.boundingSphere.radius, 7.5f));

    const auto draws = fldata::meshDraws(mesh, ref);
    CHECK(draws.size() == 2);
    CHECK(draws[0].materialName == "METAL");
    CHECK(draws[0].indexStart == 0);
    CHECK(draws[0].elementCount == 3);
    CHECK(draws[0].baseVertex == 0);
    CHECK(draws[0].primitiveCount == 1);
    CHECK(draws[1].materialName == "CART2");
    CHECK(draws[1].indexStart == 3);
    CHECK(draws[1].baseVertex == 1);
    CHECK(draws[1].vertexEnd == 3);
    CHECK(draws[1].primitiveCount == 1);
}

void testMultiLevelAndWire() {
    const std::string level0 = makeMeshRef(100, 0, 4, 0, 3, 0, 1);
    const std::string level1 = makeMeshRef(200, 4, 2, 3, 3, 1, 1);
    std::string switch2;
    for (float f : {1000.0f, 200.0f, 3000.0f, 400.0f}) {
        appendF32(switch2, f);
    }
    const std::string wireBytes = makeWire(0x1234, 2, 5, {0, 1, 2}, 5);
    UtfNodeSpec root = dirNode("\\", {
        dirNode("MultiLevel", {
            leafNode("Switch2", switch2),
            dirNode("Level1", {dirNode("VMeshPart", {leafNode("VMeshRef", level1)})}),
            dirNode("Level0", {dirNode("VMeshPart", {leafNode("VMeshRef", level0)})}),
        }),
        dirNode("VMeshWire", {leafNode("VWireData", wireBytes)}),
    });
    UtfWriter writer;
    const fldata::UtfDocument doc = fldata::UtfDocument::parse(writer.build(root));
    const fldata::Model model = fldata::parseModel(doc);
    CHECK(model.fragments.size() == 1);
    const fldata::MeshPart& part = model.fragments[0].part;
    CHECK(part.ranges.size() == 4);
    CHECK(near(part.ranges[0], 1000.0f));
    CHECK(near(part.ranges[1], 200.0f));
    CHECK(part.levels.size() == 2);
    CHECK(part.levels[0].meshId == 100);
    CHECK(part.levels[1].meshId == 200);
    CHECK(part.levels[1].vertexStart == 4);
    CHECK(part.wire.has_value());
    CHECK(part.wire->headerSize == 16);
    CHECK(part.wire->meshId == 0x1234);
    CHECK(part.wire->indexCount == 3);
    CHECK(part.wire->vertexRange == 5);
    CHECK(part.wire->indices.size() == 3);
    CHECK(part.wire->indices[2] == 2);
}

void testCompound() {
    std::string fixes;
    fixes += jointRecord("Root", "a", fixPayload(1, 2, 3));

    std::string revPayload;
    for (float v : {4.0f, 5.0f, 6.0f, 0.5f, -0.5f, 1.5f, 1.0f, 0.0f, 0.0f,
                    0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f,
                    -0.5f, 0.75f}) {
        appendF32(revPayload, v);
    }
    std::string revs = jointRecord("a", "b", revPayload);

    std::string prisPayload;
    for (float v : {1.0f, 1.0f, 1.0f, 0.25f, 0.25f, 0.25f, 1.0f, 0.0f, 0.0f,
                    0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f,
                    0.25f, 3.5f}) {
        appendF32(prisPayload, v);
    }
    std::string priss = jointRecord("b", "ghost1", prisPayload);

    std::string cylPayload =
        fixPayload(2.0f, 3.0f, 4.0f).substr(0, 12);  // position
    for (float v : {0.1f, 0.2f, 0.3f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f,
                    0.0f, 1.0f, 0.0f, 1.0f, 0.0f, -1.0f, 2.0f, -0.25f, 0.5f}) {
        appendF32(cylPayload, v);
    }
    std::string cyls = jointRecord("b", "ghost2", cylPayload);

    std::string spherePayload = fixPayload(5.0f, 6.0f, 7.0f).substr(0, 12);
    for (float v : {0.5f, 0.5f, 0.5f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f,
                    0.0f, 1.0f, -1.0f, 1.0f, -2.0f, 2.0f, -3.0f, 3.0f}) {
        appendF32(spherePayload, v);
    }
    std::string spheres = jointRecord("b", "ghost3", spherePayload);

    std::string trans = jointRecord("b", "ghost4", fixPayload(7, 8, 9));
    std::string loose = jointRecord("b", "ghost5", fixPayload(10, 11, 12));

    auto partNode = [](const std::string& dirName, const std::string& object,
                       const std::string& file, std::uint32_t index) {
        std::string indexBytes;
        appendU32(indexBytes, index);
        return dirNode(dirName, {
            leafNode("Object name", object + std::string("\0", 1)),
            leafNode("File name", file + std::string("\0", 1)),
            leafNode("Index", indexBytes),
        });
    };
    UtfNodeSpec root = dirNode("\\", {
        dirNode("Cmpnd", {
            partNode("Root", "Root", "root.3db", 0),
            partNode("Part_a", "a", "a.3db", 1),
            partNode("Part_b", "b", "b.3db", 2),
            dirNode("Cons", {
                leafNode("Fix", fixes),
                leafNode("Rev", revs),
                leafNode("Pris", priss),
                leafNode("Cyl", cyls),
                leafNode("Sphere", spheres),
                leafNode("Trans", trans),
                leafNode("Loose", loose),
            }),
        }),
    });
    UtfWriter writer;
    const fldata::UtfDocument doc = fldata::UtfDocument::parse(writer.build(root));
    const fldata::Model model = fldata::parseModel(doc);
    CHECK(model.fragments.empty());
    CHECK(model.compound.has_value());
    const fldata::Compound& cmp = *model.compound;
    CHECK(cmp.parts.size() == 3);
    CHECK(cmp.joints.size() == 7);
    CHECK(cmp.parts[0].isRoot);
    CHECK(cmp.parts[1].parent == 0);
    CHECK(cmp.parts[2].parent == 1);
    CHECK(cmp.parts[0].children.size() == 1);
    CHECK(cmp.parts[1].children.size() == 1);
    CHECK(cmp.parts[2].children.empty());
    CHECK(cmp.parts[2].fileName == "b.3db");
    if (cmp.joints.size() == 7) {
        CHECK(cmp.joints[0].type == "fixed");
        CHECK(near(cmp.joints[0].position.x, 1.0f));
        CHECK(near(cmp.joints[0].orientation[0], 1.0f));
        CHECK(cmp.joints[1].type == "revolute");
        CHECK(near(cmp.joints[1].offset.z, 1.5f));
        CHECK(near(cmp.joints[1].axis.z, 1.0f));
        CHECK(near(cmp.joints[1].minValue, -0.5f));
        CHECK(near(cmp.joints[1].maxValue, 0.75f));
        CHECK(cmp.joints[2].type == "prismatic");
        CHECK(near(cmp.joints[2].minValue, 0.25f));
        CHECK(near(cmp.joints[2].maxValue, 3.5f));
        CHECK(cmp.joints[3].type == "cylinder");
        CHECK(near(cmp.joints[3].axis.y, 1.0f));
        CHECK(near(cmp.joints[3].minValue, -1.0f));
        CHECK(near(cmp.joints[3].maxValue, 2.0f));
        CHECK(near(cmp.joints[3].minRotation, -0.25f));
        CHECK(near(cmp.joints[3].maxRotation, 0.5f));
        CHECK(cmp.joints[4].type == "sphere");
        CHECK(near(cmp.joints[4].minLimit.x, -1.0f));
        CHECK(near(cmp.joints[4].maxLimit.y, 2.0f));
        CHECK(near(cmp.joints[4].minLimit.z, -3.0f));
        CHECK(cmp.joints[5].type == "translational");
        CHECK(near(cmp.joints[6].position.z, 12.0f));
    }
}

void testMalformed() {
    std::string vertices;
    for (int i = 0; i < 3; ++i) {
        vertices += vertex102(static_cast<float>(i), 0, 0, 0, 0);
    }
    const std::string good = makeMeshData(
        1, 4, 0x102, {{1, 0, 2, 3}}, {0, 1, 2}, vertices, 3);
    CHECK(fldata::decodeMesh("good", good).vertices.size() == 3);

    std::string truncated = good;
    truncated.pop_back();
    CHECK_THROWS(fldata::decodeMesh("truncated", truncated));

    std::string badVersion = good;
    patchU32(badVersion, 0, 2);
    CHECK_THROWS(fldata::decodeMesh("version", badVersion));

    std::string badFvf = good;
    patchU16(badFvf, 12, 0x0103);
    CHECK_THROWS(fldata::decodeMesh("fvf", badFvf));

    std::string badIndex = makeMeshData(
        1, 4, 0x102, {{1, 0, 2, 3}}, {0, 1, 3}, vertices, 3);
    CHECK_THROWS(fldata::decodeMesh("index", badIndex));

    CHECK_THROWS(fldata::decodeMeshRef(makeMeshRef(1, 0, 3, 0, 3, 0, 1).substr(0, 59)));

    std::string badWire = makeWire(5, 0, 3, {0, 1, 2}, 3);
    patchU32(badWire, 0, 20);
    CHECK_THROWS(fldata::decodeMeshWire(badWire));
    std::string shortWire = makeWire(5, 0, 3, {0, 1, 2}, 3);
    shortWire.pop_back();
    CHECK_THROWS(fldata::decodeMeshWire(shortWire));

    const fldata::UtfDocument badDoc = fldata::UtfDocument::parse("not a utf file");
    CHECK(badDoc.hasDiagnostics());
    CHECK_THROWS(fldata::parseModel(badDoc));

    const auto mesh = fldata::decodeMesh("good", good);
    std::string badRef = makeMeshRef(1, 0, 3, 0, 3, 0, 2);
    CHECK_THROWS(fldata::meshDraws(mesh, fldata::decodeMeshRef(badRef)));
}

}  // namespace

int main() {
    testResourceIdAndFvf();
    testDirectVertexFormats();
    testModelStructures();
    testMultiLevelAndWire();
    testCompound();
    testMalformed();
    if (failures != 0) {
        std::cerr << failures << " check(s) failed\n";
        return 1;
    }
    std::cout << "geometry_test: all checks passed\n";
    return 0;
}
