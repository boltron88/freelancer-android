#pragma once

// Freelancer CMP/VMesh geometry extraction on top of UTF containers.
//
// Formats implemented from treewyrm/freelancer docs/modules/VMESH.md,
// COMPOUND.md and RIGID.md (MIT, recorded in THIRD_PARTY.md): VMeshData,
// VMeshGroup, VMeshRef, VMeshWire, MultiLevel/VMeshPart, material libraries,
// Cmpnd parts and Fix/Rev/Pris/Cyl/Sphere/Trans/Loose constraints. All
// parsing is bounds-checked; malformed structures throw std::runtime_error.

#include "fldata/utf.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace fldata {

// ASCII-lowercased Freelancer CRC32 used for mesh and material resource ids.
std::uint32_t resourceId(std::string_view text);

// D3D8 FVF vertex size; throws on reserved/unsupported bits or bad position mode.
std::uint32_t fvfStride(std::uint32_t format);

struct Vec2 {
    float x = 0.0f;
    float y = 0.0f;
};

struct Vec3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

struct BoundingBox {
    Vec3 min;
    Vec3 max;
};

struct BoundingSphere {
    Vec3 center;
    float radius = 0.0f;
};

struct Vertex {
    Vec3 position;
    Vec3 normal;
    std::array<Vec2, 8> uv{};
    std::uint32_t diffuse = 0;
    std::uint32_t specular = 0;
    float pointSize = 0.0f;
    std::uint8_t uvCount = 0;
};

struct MeshGroup {
    std::uint32_t materialId = 0;
    std::uint16_t vertexStart = 0;
    std::uint16_t vertexEnd = 0;
    std::uint16_t elementCount = 0;
    std::uint16_t padding = 0;
    std::string materialName;
};

struct Mesh {
    std::string name;
    std::uint32_t version = 0;
    std::uint32_t primitive = 0;
    std::uint32_t format = 0;
    std::uint16_t vertexCount = 0;
    std::vector<MeshGroup> groups;
    std::vector<std::uint16_t> indices;
    std::vector<Vertex> vertices;
};

struct MeshRef {
    std::uint32_t size = 0;
    std::uint32_t meshId = 0;
    std::uint16_t vertexStart = 0;
    std::uint16_t vertexCount = 0;
    std::uint16_t indexStart = 0;
    std::uint16_t indexCount = 0;
    std::uint16_t groupStart = 0;
    std::uint16_t groupCount = 0;
    BoundingBox boundingBox;
    BoundingSphere boundingSphere;
};

struct MeshDraw {
    std::uint32_t materialId = 0;
    std::string materialName;
    std::size_t indexStart = 0;
    std::uint16_t elementCount = 0;
    std::uint16_t baseVertex = 0;
    std::uint16_t vertexEnd = 0;
    std::uint32_t primitiveCount = 0;
};

struct MeshWire {
    std::uint32_t headerSize = 0;
    std::uint32_t meshId = 0;
    std::uint16_t vertexStart = 0;
    std::uint16_t vertexCount = 0;
    std::uint16_t indexCount = 0;
    std::uint16_t vertexRange = 0;
    std::vector<std::uint16_t> indices;
};

struct MeshPart {
    std::vector<float> ranges;  // MultiLevel Switch2 floats; empty when absent
    std::vector<MeshRef> levels;
    std::optional<MeshWire> wire;
};

struct MaterialName {
    std::uint32_t id = 0;
    std::string name;
};

struct Part {
    std::string name;        // directory name
    std::string objectName;  // "Object name" leaf text
    std::string fileName;    // "File name" leaf text
    std::int32_t index = 0;
    bool isRoot = false;
    int parent = -1;
    std::vector<int> children;
};

struct Joint {
    std::string type;  // fixed, revolute, prismatic, cylinder, sphere, translational, loose
    std::string parentName;
    std::string childName;
    Vec3 position;
    Vec3 offset;
    std::array<float, 9> orientation{};
    Vec3 axis;
    float minValue = 0.0f;  // revolute angle / prismatic distance / cylinder slide min
    float maxValue = 0.0f;
    float minRotation = 0.0f;  // cylinder rotation limits
    float maxRotation = 0.0f;
    Vec3 minLimit;  // sphere limits, per axis
    Vec3 maxLimit;
};

struct Compound {
    std::vector<Part> parts;
    std::vector<Joint> joints;
};

struct Fragment {
    std::string name;  // empty for the document root
    MeshPart part;
};

struct Model {
    std::vector<MaterialName> materials;
    std::vector<Mesh> meshes;
    std::vector<Fragment> fragments;
    std::optional<Compound> compound;
};

// Decoders for leaf payloads. They validate sizes, ranges and FVF bits.
Mesh decodeMesh(std::string_view name, std::string_view bytes);
MeshRef decodeMeshRef(std::string_view bytes);
MeshWire decodeMeshWire(std::string_view bytes);

// Parse a geometry fragment node (root or embedded 3db directory).
MeshPart readMeshPart(const UtfDocument& doc, const UtfNode& fragmentRoot);
Compound readCompound(const UtfDocument& doc, const UtfNode& cmpndNode);

// Parse all geometry in a document: material names, VMeshLibrary, geometry
// fragments (root and direct child .3db-style directories) and Cmpnd.
Model parseModel(const UtfDocument& doc);

// Expand a VMeshRef into draw calls, applying reference and group offsets.
std::vector<MeshDraw> meshDraws(const Mesh& mesh, const MeshRef& ref);

}  // namespace fldata
