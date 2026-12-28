#include "fldata/material.h"
#include "fldata/utf.h"

#include <array>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <string>
#include <vector>

using namespace fldata;

bool operator==(const std::vector<std::uint8_t>& bytes, const std::string& text) {
    return bytes.size() == text.size() &&
           std::equal(bytes.begin(), bytes.end(),
                      reinterpret_cast<const std::uint8_t*>(text.data()));
}

namespace {

int failures = 0;

void check(bool condition, const std::string& message) {
    if (!condition) {
        ++failures;
        std::cout << "FAIL: " << message << "\n";
    }
}

bool near(float a, float b) { return std::fabs(a - b) < 1e-5f; }

void appendU16(std::string& out, std::uint16_t value) {
    out.push_back(static_cast<char>(value & 0xffu));
    out.push_back(static_cast<char>((value >> 8) & 0xffu));
}

void appendU32(std::string& out, std::uint32_t value) {
    for (int i = 0; i < 4; ++i) out.push_back(static_cast<char>((value >> (8 * i)) & 0xffu));
}

void appendF32(std::string& out, float value) {
    std::uint32_t bits = 0;
    std::memcpy(&bits, &value, sizeof(bits));
    appendU32(out, bits);
}

std::string u32Bytes(std::uint32_t value) {
    std::string out;
    appendU32(out, value);
    return out;
}

std::string f32Bytes(float value) {
    std::string out;
    appendF32(out, value);
    return out;
}

std::string colorBytes(float r, float g, float b) {
    std::string out;
    appendF32(out, r);
    appendF32(out, g);
    appendF32(out, b);
    return out;
}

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

UtfNodeSpec u32Leaf(std::string name, std::uint32_t value) {
    return leafNode(std::move(name), u32Bytes(value));
}

UtfNodeSpec f32Leaf(std::string name, float value) {
    return leafNode(std::move(name), f32Bytes(value));
}

UtfNodeSpec stringLeaf(std::string name, const std::string& value) {
    return leafNode(std::move(name), value + std::string(1, '\0'));
}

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
        const std::uint32_t treeSize = static_cast<std::uint32_t>(entries_.size() * 44);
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

    std::uint32_t addName(const std::string& text) {
        const std::uint32_t offset = static_cast<std::uint32_t>(names_.size());
        names_.append(text);
        names_.push_back('\0');
        return offset;
    }

    std::uint32_t addData(const std::string& payload) {
        const std::uint32_t offset = static_cast<std::uint32_t>(data_.size());
        data_.append(payload);
        return offset;
    }

    void fillNode(std::size_t index, const UtfNodeSpec& node) {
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
        if (node.children.empty()) return;
        std::vector<std::size_t> kids;
        kids.reserve(node.children.size());
        for (std::size_t i = 0; i < node.children.size(); ++i) {
            kids.push_back(entries_.size());
            entries_.emplace_back();
        }
        entries_[index].child = static_cast<std::uint32_t>(kids.front() * 44);
        for (std::size_t i = 0; i < kids.size(); ++i) {
            if (i + 1 < kids.size()) entries_[kids[i]].next = static_cast<std::uint32_t>(kids[i + 1] * 44);
            fillNode(kids[i], node.children[i]);
        }
    }
};

std::string buildUtf(const UtfNodeSpec& root) {
    UtfWriter writer;
    return writer.build(root);
}

UtfDocument parseUtf(const std::string& bytes) {
    UtfDocument doc = UtfDocument::parse(bytes);
    check(!doc.hasDiagnostics(), "UTF container has diagnostics");
    check(doc.hasRoot(), "UTF container missing root");
    return doc;
}

template <typename Fn>
void expectThrow(Fn&& fn, const std::string& label) {
    bool threw = false;
    try {
        fn();
    } catch (const std::exception& e) {
        threw = true;
        check(std::string(e.what()).size() > 0, label + ": empty diagnostic");
    } catch (...) {
        threw = true;
        check(false, label + ": threw non-std exception");
    }
    check(threw, label + ": expected exception");
}

UtfNodeSpec materialLibraryNode(std::vector<UtfNodeSpec> materials, bool overrideCount = false,
                                std::uint32_t forcedCount = 0) {
    std::vector<UtfNodeSpec> children;
    children.push_back(u32Leaf("material count", overrideCount
                                                     ? forcedCount
                                                     : static_cast<std::uint32_t>(materials.size())));
    for (auto& m : materials) children.push_back(std::move(m));
    return dirNode("Material library", std::move(children));
}

UtfNodeSpec textureLibraryNode(std::vector<UtfNodeSpec> entries) {
    return dirNode("Texture library", std::move(entries));
}

std::string ddsBytes(std::uint32_t w, std::uint32_t h, std::uint32_t mips,
                     const char* fourcc, std::uint32_t bitCount,
                     std::uint32_t rMask, std::uint32_t gMask,
                     std::uint32_t bMask, std::uint32_t aMask,
                     std::uint32_t caps2, const std::string& payload) {
    std::string out;
    out += "DDS ";
    appendU32(out, 124);
    appendU32(out, 0x00081007u);
    appendU32(out, h);
    appendU32(out, w);
    appendU32(out, 0);
    appendU32(out, 0);
    appendU32(out, mips);
    for (int i = 0; i < 11; ++i) appendU32(out, 0);
    appendU32(out, 32);
    appendU32(out, fourcc != nullptr ? 0x4u : 0x40u);
    if (fourcc != nullptr) {
        out += fourcc;
    } else {
        appendU32(out, 0);
    }
    appendU32(out, bitCount);
    appendU32(out, rMask);
    appendU32(out, gMask);
    appendU32(out, bMask);
    appendU32(out, aMask);
    appendU32(out, 0x1000u);
    appendU32(out, caps2);
    appendU32(out, 0);
    appendU32(out, 0);
    appendU32(out, 0);
    out += payload;
    return out;
}

std::string targaHeader(std::uint8_t cmapType, std::uint8_t imageType,
                        std::uint16_t cmapFirst, std::uint16_t cmapLen,
                        std::uint8_t cmapBits, std::uint16_t w, std::uint16_t h,
                        std::uint8_t depth, std::uint8_t descriptor,
                        const std::string& cmap, const std::string& pixels,
                        const std::string& trailer = "") {
    std::string out;
    out.push_back(0);  // id length
    out.push_back(static_cast<char>(cmapType));
    out.push_back(static_cast<char>(imageType));
    appendU16(out, cmapFirst);
    appendU16(out, cmapLen);
    out.push_back(static_cast<char>(cmapBits));
    appendU16(out, 0);
    appendU16(out, 0);
    appendU16(out, w);
    appendU16(out, h);
    out.push_back(static_cast<char>(depth));
    out.push_back(static_cast<char>(descriptor));
    out += cmap;
    out += pixels;
    out += trailer;
    return out;
}

std::string paletteBytes(std::vector<std::array<std::uint8_t, 3>> bgr) {
    std::string out;
    for (const auto& e : bgr) {
        out.push_back(static_cast<char>(e[0]));
        out.push_back(static_cast<char>(e[1]));
        out.push_back(static_cast<char>(e[2]));
    }
    return out;
}

const std::string kRetailMaterialTypes[] = {
    "DcDt",
    "DcDtEc",
    "DcDtOcOt",
    "DcDtEt",
    "DcDtBt",
    "Nebula",
    "DcDtBtEc",
    "DcDtEcOcOt",
    "DcDtTwo",
    "DcDtEcOcOtTwo",
    "DcDtEcEt",
    "AtmosphereMaterial",
    "DetailMapMaterial",
    "Masked2DetailMapMaterial",
    "DcDtOcOtTwo",
    "DetailMap2Dm1Msk2PassMaterial",
    "DcDtBtOcOtTwo",
    "DcDtEcTwo",
    "IllumDetailMapMaterial",
    "DcDtBtOcOt",
    "DcDtBtEcEt",
    "DcDtBtTwo",
    "DcDtEtTwo",
};

void testMaterialTypes() {
    UtfNodeSpec root = dirNode("\\", {});
    std::vector<UtfNodeSpec> mats;
    for (const std::string& type : kRetailMaterialTypes) {
        mats.push_back(dirNode("mat_" + type,
                               {stringLeaf("Type", type), stringLeaf("Dt_name", "tex.txm")}));
    }
    root.children.push_back(materialLibraryNode(std::move(mats)));
    const std::string bytes = buildUtf(root);
    const UtfDocument doc = parseUtf(bytes);
    const UtfNode* lib = findMaterialLibrary(doc);
    check(lib != nullptr, "material library located");
    if (lib == nullptr) return;
    const MaterialLibrary parsed = parseMaterialLibrary(doc, *lib);
    check(parsed.materials.size() == sizeof(kRetailMaterialTypes) / sizeof(std::string),
          "all retail material types parsed");
    for (std::size_t i = 0; i < parsed.materials.size() && i < 23; ++i) {
        check(parsed.materials[i].type == kRetailMaterialTypes[i],
              "material type preserved: " + kRetailMaterialTypes[i]);
        check(parsed.materials[i].hasType, "material hasType set");
        check(parsed.materials[i].name == "mat_" + kRetailMaterialTypes[i],
              "material name preserved");
    }
}

void testMaterialProperties() {
    UtfNodeSpec material = dirNode(
        "full",
        {
            stringLeaf("Type", "DcDtEcOcOt"),
            leafNode("Dc", colorBytes(0.1f, 0.2f, 0.3f)),
            leafNode("Ec", colorBytes(0.4f, 0.5f, 0.6f)),
            leafNode("Ac", colorBytes(0.7f, 0.8f, 0.9f)),
            leafNode("Sc", colorBytes(1.1f, 1.2f, 1.3f)),
            f32Leaf("Oc", 0.75f),
            f32Leaf("Sp", 12.5f),
            f32Leaf("Alpha", 0.5f),
            f32Leaf("Fade", 0.25f),
            f32Leaf("Scale", 2.0f),
            f32Leaf("TileRate", 3.0f),
            f32Leaf("TileRate0", 4.0f),
            f32Leaf("TileRate1", 5.0f),
            u32Leaf("flip u", 1),
            u32Leaf("flip v", 0),
            stringLeaf("Dt_name", "diffuse.txm"),
            u32Leaf("Dt_flags", 0x100),
            stringLeaf("Et_name", "emit.txm"),
            u32Leaf("Et_flags", 0x200),
            stringLeaf("Bt_name", "detail.txm"),
            u32Leaf("Bt_flags", 0x300),
            stringLeaf("Dm_name", "mask.txm"),
            u32Leaf("Dm_flags", 0x400),
            stringLeaf("Dm0_name", "mask0.txm"),
            u32Leaf("Dm0_flags", 0x500),
            stringLeaf("Dm1_name", "mask1.txm"),
            u32Leaf("Dm1_flags", 0x600),
            stringLeaf("Nt_name", "nomad.txm"),
            u32Leaf("Nt_flags", 0x700),
        });
    UtfNodeSpec root = dirNode("\\", {materialLibraryNode({material})});
    const UtfDocument doc = parseUtf(buildUtf(root));
    const UtfNode* lib = findMaterialLibrary(doc);
    check(lib != nullptr, "full material library located");
    if (lib == nullptr) return;
    const MaterialLibrary parsed = parseMaterialLibrary(doc, *lib);
    check(parsed.materials.size() == 1, "full material count");
    if (parsed.materials.size() != 1) return;
    const Material& m = parsed.materials[0];
    check(m.name == "full", "full material name");
    check(m.type == "DcDtEcOcOt", "full material type");
    check(m.hasDiffuse && near(m.diffuse.r, 0.1f) && near(m.diffuse.g, 0.2f) &&
              near(m.diffuse.b, 0.3f),
          "material Dc");
    check(m.hasEmission && near(m.emission.r, 0.4f) && near(m.emission.g, 0.5f) &&
              near(m.emission.b, 0.6f),
          "material Ec");
    check(m.hasAmbient && near(m.ambient.r, 0.7f) && near(m.ambient.g, 0.8f) &&
              near(m.ambient.b, 0.9f),
          "material Ac");
    check(m.hasSpecular && near(m.specular.r, 1.1f) && near(m.specular.g, 1.2f) &&
              near(m.specular.b, 1.3f),
          "material Sc");
    check(m.hasOpacity && near(m.opacity, 0.75f), "material Oc");
    check(m.hasSpecularPower && near(m.specularPower, 12.5f), "material Sp");
    check(m.hasAlpha && near(m.alpha, 0.5f), "material Alpha");
    check(m.hasFade && near(m.fade, 0.25f), "material Fade");
    check(m.hasScale && near(m.scale, 2.0f), "material Scale");
    check(m.hasTileRate && near(m.tileRate, 3.0f), "material TileRate");
    check(m.hasTileRate0 && near(m.tileRate0, 4.0f), "material TileRate0");
    check(m.hasTileRate1 && near(m.tileRate1, 5.0f), "material TileRate1");
    check(m.hasFlipU && m.flipU && m.hasFlipV && !m.flipV, "material flip u/v");
    check(m.diffuseTexture.present && m.diffuseTexture.name == "diffuse.txm" &&
              m.diffuseTexture.hasFlags && m.diffuseTexture.flags == 0x100,
          "material Dt");
    check(m.emissionTexture.present && m.emissionTexture.name == "emit.txm" &&
              m.emissionTexture.flags == 0x200,
          "material Et");
    check(m.bumpTexture.present && m.bumpTexture.name == "detail.txm" &&
              m.bumpTexture.flags == 0x300,
          "material Bt");
    check(m.maskTexture.present && m.maskTexture.name == "mask.txm" &&
              m.maskTexture.flags == 0x400,
          "material Dm");
    check(m.maskTexture0.present && m.maskTexture0.name == "mask0.txm" &&
              m.maskTexture0.flags == 0x500,
          "material Dm0");
    check(m.maskTexture1.present && m.maskTexture1.name == "mask1.txm" &&
              m.maskTexture1.flags == 0x600,
          "material Dm1");
    check(m.nomadTexture.present && m.nomadTexture.name == "nomad.txm" &&
              m.nomadTexture.flags == 0x700,
          "material Nt");
}

void testAbsentMaterialProperties() {
    UtfNodeSpec material = dirNode("minimal", {stringLeaf("Type", "DcDt")});
    UtfNodeSpec root = dirNode("\\", {materialLibraryNode({material})});
    const UtfDocument doc = parseUtf(buildUtf(root));
    const UtfNode* lib = findMaterialLibrary(doc);
    if (lib == nullptr) {
        check(false, "minimal material library located");
        return;
    }
    const MaterialLibrary parsed = parseMaterialLibrary(doc, *lib);
    check(parsed.materials.size() == 1, "minimal material parsed");
    if (parsed.materials.size() != 1) return;
    const Material& m = parsed.materials[0];
    check(m.hasType && !m.hasDiffuse && !m.hasOpacity && !m.diffuseTexture.present &&
              !m.diffuseTexture.hasFlags,
          "absent material properties stay absent");
}

void testTextureFormats() {
    const std::string dxt1Data(32, 'A');
    const std::string dxt1Payload = dxt1Data + std::string(8, 'B');
    const std::string dxt1 = ddsBytes(8, 8, 2, "DXT1", 0, 0, 0, 0, 0, 0, dxt1Payload);
    const std::string dxt3 = ddsBytes(8, 8, 1, "DXT3", 0, 0, 0, 0, 0, 0, std::string(64, 'C'));
    const std::string dxt5 = ddsBytes(8, 8, 1, "DXT5", 0, 0, 0, 0, 0, 0, std::string(64, 'D'));
    const std::string rgb565 =
        ddsBytes(2, 2, 1, nullptr, 16, 0xf800, 0x07e0, 0x001f, 0, 0, std::string(8, 'E'));
    const std::string rgba5551 =
        ddsBytes(2, 2, 1, nullptr, 16, 0x7c00, 0x03e0, 0x001f, 0x8000, 0, std::string(8, 'F'));
    const std::string rgb24 =
        ddsBytes(2, 1, 1, nullptr, 24, 0xff0000, 0x00ff00, 0x0000ff, 0, 0, std::string(6, 'G'));
    const std::string rgba32 =
        ddsBytes(1, 1, 1, nullptr, 32, 0x00ff0000, 0x0000ff00, 0x000000ff, 0xff000000, 0,
                 std::string(4, 'H'));
    const std::string cubePayload(6 * 2 * 2 * 4, 'I');
    const std::string cube =
        ddsBytes(2, 2, 1, nullptr, 32, 0x00ff0000, 0x0000ff00, 0x000000ff, 0xff000000, 0xfe00,
                 cubePayload);

    std::vector<UtfNodeSpec> entries;
    entries.push_back(dirNode("dxt1", {leafNode("MIPS", dxt1)}));
    entries.push_back(dirNode("dxt3", {leafNode("MIPS", dxt3)}));
    entries.push_back(dirNode("dxt5", {leafNode("MIPS", dxt5)}));
    entries.push_back(dirNode("rgb565", {leafNode("MIPS", rgb565)}));
    entries.push_back(dirNode("rgba5551", {leafNode("MIPS", rgba5551)}));
    entries.push_back(dirNode("rgb24", {leafNode("MIPS", rgb24)}));
    entries.push_back(dirNode("rgba32", {leafNode("MIPS", rgba32)}));
    entries.push_back(dirNode("cube", {leafNode("CUBE", cube)}));

    // Targa entries: mips, 16-bit alpha, truecolor BGR/BGRA swaps, 8-bit palette expansion.
    const std::string t16 =
        targaHeader(0, 2, 0, 0, 0, 2, 2, 16, 0x20, "", std::string(8, 'K'));
    const std::string t16mip =
        targaHeader(0, 2, 0, 0, 0, 1, 1, 16, 0x20, "", std::string(2, 'L'));
    const std::string t16a =
        targaHeader(0, 2, 0, 0, 0, 1, 1, 16, 0x21, "", std::string("\x12\x34", 2));
    const std::string t24 = targaHeader(
        0, 2, 0, 0, 0, 2, 1, 24, 0x20, "",
        std::string("\x10\x20\x30\x40\x50\x60", 6), "TGA2-footer");
    const std::string t32 = targaHeader(
        0, 2, 0, 0, 0, 1, 1, 32, 0x28, "", std::string("\x10\x20\x30\x40", 4));
    std::vector<std::array<std::uint8_t, 3>> colors(256, {0, 0, 0});
    colors[1] = {0x33, 0x22, 0x11};  // stored BGR -> RGB 11 22 33
    colors[2] = {0x06, 0x05, 0x04};  // stored BGR -> RGB 04 05 06
    const std::string pal =
        targaHeader(1, 1, 0, 256, 24, 2, 1, 8, 0x20, paletteBytes(colors),
                    std::string("\x01\x02", 2));

    entries.push_back(dirNode("t16", {leafNode("MIP0", t16), leafNode("MIP1", t16mip)}));
    entries.push_back(dirNode("t16a", {leafNode("MIP0", t16a)}));
    entries.push_back(dirNode("t24", {leafNode("MIP0", t24)}));
    entries.push_back(dirNode("t32", {leafNode("MIP0", t32)}));
    entries.push_back(dirNode("pal8", {leafNode("MIP0", pal)}));
    entries.push_back(dirNode("anim", {leafNode("Frame rects", std::string(20, '\0'))}));
    entries.push_back(dirNode("palette", {dirNode("Palette 8 bit", {})}));

    UtfNodeSpec root = dirNode("\\", {textureLibraryNode(std::move(entries))});
    const UtfDocument doc = parseUtf(buildUtf(root));
    const UtfNode* lib = findTextureLibrary(doc);
    check(lib != nullptr, "texture library located");
    if (lib == nullptr) return;
    const TextureLibrary parsed = parseTextureLibrary(doc, *lib);
    check(parsed.textures.size() == 13, "texture count");
    check(parsed.animatedSkipped == 1, "animated skipped count");
    check(parsed.paletteSkipped == 1, "palette skipped count");
    if (parsed.textures.size() != 13) return;

    auto findTex = [&](const std::string& name) -> const Texture* {
        for (const Texture& t : parsed.textures) {
            if (t.name == name) return &t;
        }
        return nullptr;
    };

    const Texture* t = findTex("dxt1");
    check(t != nullptr, "dxt1 present");
    if (t != nullptr) {
        check(t->storage == TextureStorage::Mips, "dxt1 storage");
        check(t->format == TextureFormat::Dxt1, "dxt1 format");
        check(t->flip && t->width == 8 && t->height == 8, "dxt1 header");
        check(t->surfaces.size() == 1 && t->surfaces[0].mips.size() == 2, "dxt1 mips");
        check(t->surfaces[0].mips[0].pixels.size() == 32 &&
                  t->surfaces[0].mips[0].pixels == dxt1Data &&
                  t->surfaces[0].mips[1].width == 4 && t->surfaces[0].mips[1].height == 4 &&
                  t->surfaces[0].mips[1].pixels == std::string(8, 'B'),
              "dxt1 raw blocks preserved");
    }
    t = findTex("dxt3");
    check(t != nullptr && t->format == TextureFormat::Dxt3 && t->surfaces[0].mips[0].pixels.size() == 64,
          "dxt3");
    t = findTex("dxt5");
    check(t != nullptr && t->format == TextureFormat::Dxt5 && t->surfaces[0].mips[0].pixels.size() == 64,
          "dxt5");
    t = findTex("rgb565");
    check(t != nullptr && t->format == TextureFormat::Rgb16_565 &&
              t->surfaces[0].mips[0].pixels.size() == 8,
          "rgb565");
    t = findTex("rgba5551");
    check(t != nullptr && t->format == TextureFormat::Rgba16_5551 &&
              t->surfaces[0].mips[0].pixels.size() == 8,
          "rgba5551");
    t = findTex("rgb24");
    check(t != nullptr && t->format == TextureFormat::Rgb24_888 &&
              t->surfaces[0].mips[0].pixels.size() == 6,
          "rgb24");
    t = findTex("rgba32");
    check(t != nullptr && t->format == TextureFormat::Rgba32_8888 &&
              t->surfaces[0].mips[0].pixels.size() == 4,
          "rgba32");
    t = findTex("cube");
    check(t != nullptr && t->storage == TextureStorage::Cube &&
              t->surfaces.size() == 6 && t->format == TextureFormat::Rgba32_8888 &&
              t->surfaces[0].mips[0].pixels.size() == 16 &&
              t->surfaces[5].mips[0].pixels.size() == 16,
          "cube six surfaces");
    if (t != nullptr && t->surfaces.size() == 6) {
        check(t->surfaces[0].mips[0].pixels == std::string(16, 'I'),
              "cube surface payload preserved");
    }

    t = findTex("t16");
    check(t != nullptr && t->storage == TextureStorage::Targa &&
              t->format == TextureFormat::Rgb16_555 && t->flip &&
              t->surfaces.size() == 1 && t->surfaces[0].mips.size() == 2 &&
              t->surfaces[0].mips[0].width == 2 && t->surfaces[0].mips[1].width == 1 &&
              t->surfaces[0].mips[0].pixels == std::string(8, 'K') &&
              t->surfaces[0].mips[1].pixels == std::string(2, 'L'),
          "targa 16-bit two-level chain");
    t = findTex("t16a");
    check(t != nullptr && t->format == TextureFormat::Rgba16_5551 &&
              t->surfaces[0].mips[0].pixels == std::string("\x12\x34", 2),
          "targa 16-bit alpha attribute");
    t = findTex("t24");
    check(t != nullptr && t->format == TextureFormat::Rgb24_888 &&
              t->surfaces[0].mips[0].pixels ==
                  std::string("\x30\x20\x10\x60\x50\x40", 6) &&
              t->flip,
          "targa 24-bit BGR to RGB");
    t = findTex("t32");
    check(t != nullptr && t->format == TextureFormat::Rgba32_8888 &&
              t->surfaces[0].mips[0].pixels == std::string("\x30\x20\x10\x40", 4),
          "targa 32-bit BGRA to RGBA");
    t = findTex("pal8");
    check(t != nullptr && t->format == TextureFormat::Rgb24_888 &&
              t->surfaces[0].mips[0].pixels ==
                  std::string("\x11\x22\x33\x04\x05\x06", 6),
          "targa 8-bit palette expanded to RGB24");
}

UtfNodeSpec textureRootWithEntry(UtfNodeSpec entry) {
    return dirNode("\\", {textureLibraryNode({std::move(entry)})});
}

void testMalformed() {
    // Material count mismatch.
    {
        UtfNodeSpec mat = dirNode("m", {stringLeaf("Type", "DcDt")});
        UtfNodeSpec root = dirNode("\\", {materialLibraryNode({mat}, true, 2)});
        const UtfDocument doc = parseUtf(buildUtf(root));
        const UtfNode* lib = findMaterialLibrary(doc);
        expectThrow([&] { parseMaterialLibrary(doc, *lib); }, "material count mismatch");
    }
    // Duplicate property.
    {
        UtfNodeSpec mat = dirNode("m", {stringLeaf("Type", "DcDt"), stringLeaf("Type", "DcDt")});
        UtfNodeSpec root = dirNode("\\", {materialLibraryNode({mat})});
        const UtfDocument doc = parseUtf(buildUtf(root));
        const UtfNode* lib = findMaterialLibrary(doc);
        expectThrow([&] { parseMaterialLibrary(doc, *lib); }, "duplicate material property");
    }
    // Unknown property.
    {
        UtfNodeSpec mat = dirNode("m", {stringLeaf("Type", "DcDt"), f32Leaf("Bogus", 1.0f)});
        UtfNodeSpec root = dirNode("\\", {materialLibraryNode({mat})});
        const UtfDocument doc = parseUtf(buildUtf(root));
        const UtfNode* lib = findMaterialLibrary(doc);
        expectThrow([&] { parseMaterialLibrary(doc, *lib); }, "unknown material property");
    }
    // Truncated property leaves.
    {
        UtfNodeSpec mat = dirNode("m", {stringLeaf("Type", "DcDt"),
                                        leafNode("Dt_flags", "\x01\x02")});
        UtfNodeSpec root = dirNode("\\", {materialLibraryNode({mat})});
        const UtfDocument doc = parseUtf(buildUtf(root));
        const UtfNode* lib = findMaterialLibrary(doc);
        expectThrow([&] { parseMaterialLibrary(doc, *lib); }, "truncated material flags");
    }
    {
        UtfNodeSpec mat = dirNode("m", {stringLeaf("Type", "DcDt"), leafNode("Dc", "12345678")});
        UtfNodeSpec root = dirNode("\\", {materialLibraryNode({mat})});
        const UtfDocument doc = parseUtf(buildUtf(root));
        const UtfNode* lib = findMaterialLibrary(doc);
        expectThrow([&] { parseMaterialLibrary(doc, *lib); }, "truncated material color");
    }
    // Missing material count file.
    {
        UtfNodeSpec root = dirNode("\\", {dirNode("Material library", {})});
        const UtfDocument doc = parseUtf(buildUtf(root));
        const UtfNode* lib = findMaterialLibrary(doc);
        expectThrow([&] { parseMaterialLibrary(doc, *lib); }, "missing material count");
    }
    // Empty texture entry.
    {
        const std::string bytes = buildUtf(textureRootWithEntry(dirNode("empty", {})));
        const UtfDocument doc = parseUtf(bytes);
        const UtfNode* lib = findTextureLibrary(doc);
        expectThrow([&] { parseTextureLibrary(doc, *lib); }, "texture entry missing pixels");
    }
    // DDS malformed cases.
    const std::string validDds = ddsBytes(1, 1, 1, nullptr, 32, 0x00ff0000, 0x0000ff00,
                                          0x000000ff, 0xff000000, 0, std::string(4, 'X'));
    const std::vector<std::pair<std::string, std::string>> badDds = {
        {"truncated header", std::string("DDS ")},
        {"bad magic", "BAD " + validDds.substr(4)},
        {"truncated payload", validDds.substr(0, validDds.size() - 1)},
        {"extra payload", validDds + "Z"},
        {"unsupported fourcc",
         ddsBytes(4, 4, 1, "DXT2", 0, 0, 0, 0, 0, 0, std::string(16, 'X'))},
        {"unsupported masks",
         ddsBytes(1, 1, 1, nullptr, 16, 1, 2, 4, 8, 0, std::string(2, 'X'))},
        {"partial cubemap",
         ddsBytes(1, 1, 1, nullptr, 32, 0x00ff0000, 0x0000ff00, 0x000000ff, 0xff000000,
                  0x200, std::string(24, 'X'))},
        {"zero dimensions",
         ddsBytes(0, 1, 1, nullptr, 32, 0x00ff0000, 0x0000ff00, 0x000000ff, 0xff000000, 0,
                  std::string(4, 'X'))},
        {"bad mip count",
         ddsBytes(4, 4, 40, "DXT1", 0, 0, 0, 0, 0, 0, std::string(8, 'X'))},
    };
    for (const auto& [label, dds] : badDds) {
        const std::string bytes =
            buildUtf(textureRootWithEntry(dirNode("bad", {leafNode("MIPS", dds)})));
        const UtfDocument doc = parseUtf(bytes);
        const UtfNode* lib = findTextureLibrary(doc);
        expectThrow([&] { parseTextureLibrary(doc, *lib); }, "bad DDS " + label);
    }
    {
        const std::string bytes =
            buildUtf(textureRootWithEntry(dirNode("bad", {leafNode("CUBE", validDds)})));
        const UtfDocument doc = parseUtf(bytes);
        const UtfNode* lib = findTextureLibrary(doc);
        expectThrow([&] { parseTextureLibrary(doc, *lib); }, "CUBE without cubemap caps");
    }
    {
        const std::string cube = ddsBytes(1, 1, 1, nullptr, 32, 0x00ff0000, 0x0000ff00,
                                          0x000000ff, 0xff000000, 0xfe00,
                                          std::string(24, 'X'));
        const std::string bytes =
            buildUtf(textureRootWithEntry(dirNode("bad", {leafNode("MIPS", cube)})));
        const UtfDocument doc = parseUtf(bytes);
        const UtfNode* lib = findTextureLibrary(doc);
        expectThrow([&] { parseTextureLibrary(doc, *lib); }, "cubemap under MIPS");
    }
    // Targa malformed cases.
    const std::vector<std::pair<std::string, std::string>> badTarga = {
        {"truncated header", std::string(10, '\0')},
        {"rle image type", targaHeader(0, 10, 0, 0, 0, 1, 1, 24, 0x20, "", std::string(3, 'X'))},
        {"truncated pixels", targaHeader(0, 2, 0, 0, 0, 2, 2, 24, 0x20, "", std::string(5, 'X'))},
        {"zero dims", targaHeader(0, 2, 0, 0, 0, 0, 1, 24, 0x20, "", "")},
        {"right to left", targaHeader(0, 2, 0, 0, 0, 1, 1, 24, 0x10, "", std::string(3, 'X'))},
        {"bad depth", targaHeader(0, 2, 0, 0, 0, 1, 1, 8, 0x20, "", std::string(1, 'X'))},
        {"cmap without map",
         targaHeader(0, 1, 0, 256, 24, 1, 1, 8, 0x20, "", std::string(1, 'X'))},
        {"truncated palette",
         targaHeader(1, 1, 1, 256, 24, 1, 1, 8, 0x20, paletteBytes({{1, 2, 3}}),
                     std::string(1, 'X'))},
        {"bad palette index",
         [&] {
             std::vector<std::array<std::uint8_t, 3>> pal(256, {0, 0, 0});
             return targaHeader(1, 1, 1, 256, 24, 1, 1, 8, 0x20, paletteBytes(pal),
                                std::string("\x00", 1));
         }()},
        {"too many attr bits", targaHeader(0, 2, 0, 0, 0, 1, 1, 16, 0x22, "", std::string(2, 'X'))},
    };
    for (const auto& [label, tga] : badTarga) {
        const std::string bytes =
            buildUtf(textureRootWithEntry(dirNode("bad", {leafNode("MIP0", tga)})));
        const UtfDocument doc = parseUtf(bytes);
        const UtfNode* lib = findTextureLibrary(doc);
        expectThrow([&] { parseTextureLibrary(doc, *lib); }, "bad Targa " + label);
    }
    // Mip chain gaps and level disagreements.
    {
        const std::string tga =
            targaHeader(0, 2, 0, 0, 0, 1, 1, 24, 0x20, "", std::string(3, 'X'));
        const std::string bytes =
            buildUtf(textureRootWithEntry(dirNode("bad", {leafNode("MIP1", tga)})));
        const UtfDocument doc = parseUtf(bytes);
        const UtfNode* lib = findTextureLibrary(doc);
        expectThrow([&] { parseTextureLibrary(doc, *lib); }, "mip chain missing MIP0");
    }
    {
        const std::string tga0 =
            targaHeader(0, 2, 0, 0, 0, 2, 2, 24, 0x20, "", std::string(12, 'X'));
        const std::string tga1 =
            targaHeader(0, 2, 0, 0, 0, 1, 1, 24, 0x00, "", std::string(3, 'X'));
        const std::string bytes = buildUtf(
            textureRootWithEntry(dirNode("bad", {leafNode("MIP0", tga0), leafNode("MIP1", tga1)})));
        const UtfDocument doc = parseUtf(bytes);
        const UtfNode* lib = findTextureLibrary(doc);
        expectThrow([&] { parseTextureLibrary(doc, *lib); }, "mip levels disagree origin");
    }
    {
        const std::string tga0 =
            targaHeader(0, 2, 0, 0, 0, 2, 2, 32, 0x28, "", std::string(16, 'X'));
        const std::string tga1 =
            targaHeader(0, 2, 0, 0, 0, 1, 1, 24, 0x28, "", std::string(3, 'X'));
        const std::string bytes = buildUtf(
            textureRootWithEntry(dirNode("bad", {leafNode("MIP0", tga0), leafNode("MIP1", tga1)})));
        const UtfDocument doc = parseUtf(bytes);
        const UtfNode* lib = findTextureLibrary(doc);
        expectThrow([&] { parseTextureLibrary(doc, *lib); }, "mip levels disagree format");
    }
    {
        const std::string tga0 =
            targaHeader(0, 2, 0, 0, 0, 2, 2, 24, 0x20, "", std::string(12, 'X'));
        const std::string tga1 =
            targaHeader(0, 2, 0, 0, 0, 2, 2, 24, 0x20, "", std::string(12, 'Y'));
        const std::string bytes = buildUtf(
            textureRootWithEntry(dirNode("bad", {leafNode("MIP0", tga0), leafNode("MIP1", tga1)})));
        const UtfDocument doc = parseUtf(bytes);
        const UtfNode* lib = findTextureLibrary(doc);
        expectThrow([&] { parseTextureLibrary(doc, *lib); }, "mip levels wrong dimensions");
    }
    // Wrong library node types.
    {
        UtfNodeSpec root = dirNode("\\", {leafNode("Material library", "x")});
        const UtfDocument doc = parseUtf(buildUtf(root));
        const UtfNode* lib = findMaterialLibrary(doc);
        expectThrow([&] { parseMaterialLibrary(doc, *lib); }, "material library is file");
    }
    {
        UtfNodeSpec root = dirNode("\\", {leafNode("Texture library", "x")});
        const UtfDocument doc = parseUtf(buildUtf(root));
        const UtfNode* lib = findTextureLibrary(doc);
        expectThrow([&] { parseTextureLibrary(doc, *lib); }, "texture library is file");
    }
}

}  // namespace

int main() {
    testMaterialTypes();
    testMaterialProperties();
    testAbsentMaterialProperties();
    testTextureFormats();
    testMalformed();
    if (failures != 0) {
        std::cout << failures << " failure(s)\n";
        return 1;
    }
    std::cout << "material_test passed\n";
    return 0;
}
