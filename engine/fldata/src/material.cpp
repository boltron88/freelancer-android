#include "fldata/material.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <limits>
#include <stdexcept>
#include <string_view>

namespace fldata {

namespace {

bool malformedOffset(std::size_t offset, std::uint64_t bytes, std::size_t size) noexcept {
    return bytes > size || offset > size - static_cast<std::size_t>(bytes);
}

std::string lowerAscii(std::string_view text) {
    std::string out(text);
    for (char& c : out) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return out;
}

const UtfNode* findChild(const UtfNode& node, std::string_view name) noexcept {
    const std::string wanted = lowerAscii(name);
    for (const UtfNode& child : node.children) {
        if (lowerAscii(child.name) == wanted) {
            return &child;
        }
    }
    return nullptr;
}

std::uint32_t readU32(const std::string_view bytes, std::size_t offset) {
    const auto* p = reinterpret_cast<const unsigned char*>(bytes.data() + offset);
    return static_cast<std::uint32_t>(p[0]) |
           (static_cast<std::uint32_t>(p[1]) << 8) |
           (static_cast<std::uint32_t>(p[2]) << 16) |
           (static_cast<std::uint32_t>(p[3]) << 24);
}

std::uint16_t readU16(const std::string_view bytes, std::size_t offset) {
    const auto* p = reinterpret_cast<const unsigned char*>(bytes.data() + offset);
    return static_cast<std::uint16_t>(static_cast<std::uint16_t>(p[0]) |
                                      (static_cast<std::uint16_t>(p[1]) << 8));
}

float readF32(const std::string_view bytes, std::size_t offset) {
    const std::uint32_t bits = readU32(bytes, offset);
    float value = 0.0f;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

std::string readLeafString(const UtfDocument& doc, const UtfNode& node, const std::string& where) {
    const std::string_view raw = doc.leafData(node);
    const std::size_t nul = raw.find('\0');
    std::string value(raw.substr(0, nul == std::string_view::npos ? raw.size() : nul));
    if (nul != std::string_view::npos && nul + 1 != raw.size()) {
        throw std::runtime_error(where + ": string property has bytes after NUL");
    }
    return value;
}

void expectSize(const UtfDocument& doc, const UtfNode& node, std::size_t expected,
                const std::string& where) {
    if (doc.leafData(node).size() != expected) {
        throw std::runtime_error(where + ": expected " + std::to_string(expected) +
                                 " bytes, got " +
                                 std::to_string(doc.leafData(node).size()));
    }
}

float readFloatProperty(const UtfDocument& doc, const UtfNode& node, const std::string& where) {
    expectSize(doc, node, 4, where);
    return readF32(doc.leafData(node), 0);
}

std::uint32_t readU32Property(const UtfDocument& doc, const UtfNode& node,
                              const std::string& where) {
    expectSize(doc, node, 4, where);
    return readU32(doc.leafData(node), 0);
}

MaterialColor readColorProperty(const UtfDocument& doc, const UtfNode& node,
                                const std::string& where) {
    expectSize(doc, node, 12, where);
    const std::string_view raw = doc.leafData(node);
    return MaterialColor{readF32(raw, 0), readF32(raw, 4), readF32(raw, 8)};
}

Material parseMaterial(const UtfDocument& doc, const UtfNode& node) {
    Material material;
    material.name = node.name;
    bool seenType = false;
    bool seenDtName = false, seenDtFlags = false;
    bool seenEtName = false, seenEtFlags = false;
    bool seenBtName = false, seenBtFlags = false;
    bool seenDmName = false, seenDmFlags = false;
    bool seenDm0Name = false, seenDm0Flags = false;
    bool seenDm1Name = false, seenDm1Flags = false;
    bool seenNtName = false, seenNtFlags = false;

    auto duplicate = [&](const UtfNode& child, bool& seen) {
        if (seen) {
            throw std::runtime_error("material '" + material.name + "': duplicate property '" +
                                     child.name + "'");
        }
        seen = true;
    };
    auto where = [&](const UtfNode& child) {
        return "material '" + material.name + "' property '" + child.name + "'";
    };

    for (const UtfNode& child : node.children) {
        if (child.isDirectory) {
            throw std::runtime_error("material '" + material.name +
                                     "': unexpected directory '" + child.name + "'");
        }
        const std::string key = lowerAscii(child.name);
        const std::string w = where(child);
        if (key == "type") {
            duplicate(child, seenType);
            material.hasType = true;
            material.type = readLeafString(doc, child, w);
        } else if (key == "dt_name") {
            duplicate(child, seenDtName);
            material.diffuseTexture.present = true;
            material.diffuseTexture.name = readLeafString(doc, child, w);
        } else if (key == "dt_flags") {
            duplicate(child, seenDtFlags);
            material.diffuseTexture.hasFlags = true;
            material.diffuseTexture.flags = readU32Property(doc, child, w);
        } else if (key == "et_name") {
            duplicate(child, seenEtName);
            material.emissionTexture.present = true;
            material.emissionTexture.name = readLeafString(doc, child, w);
        } else if (key == "et_flags") {
            duplicate(child, seenEtFlags);
            material.emissionTexture.hasFlags = true;
            material.emissionTexture.flags = readU32Property(doc, child, w);
        } else if (key == "bt_name") {
            duplicate(child, seenBtName);
            material.bumpTexture.present = true;
            material.bumpTexture.name = readLeafString(doc, child, w);
        } else if (key == "bt_flags") {
            duplicate(child, seenBtFlags);
            material.bumpTexture.hasFlags = true;
            material.bumpTexture.flags = readU32Property(doc, child, w);
        } else if (key == "dm_name") {
            duplicate(child, seenDmName);
            material.maskTexture.present = true;
            material.maskTexture.name = readLeafString(doc, child, w);
        } else if (key == "dm_flags") {
            duplicate(child, seenDmFlags);
            material.maskTexture.hasFlags = true;
            material.maskTexture.flags = readU32Property(doc, child, w);
        } else if (key == "dm0_name") {
            duplicate(child, seenDm0Name);
            material.maskTexture0.present = true;
            material.maskTexture0.name = readLeafString(doc, child, w);
        } else if (key == "dm0_flags") {
            duplicate(child, seenDm0Flags);
            material.maskTexture0.hasFlags = true;
            material.maskTexture0.flags = readU32Property(doc, child, w);
        } else if (key == "dm1_name") {
            duplicate(child, seenDm1Name);
            material.maskTexture1.present = true;
            material.maskTexture1.name = readLeafString(doc, child, w);
        } else if (key == "dm1_flags") {
            duplicate(child, seenDm1Flags);
            material.maskTexture1.hasFlags = true;
            material.maskTexture1.flags = readU32Property(doc, child, w);
        } else if (key == "nt_name") {
            duplicate(child, seenNtName);
            material.nomadTexture.present = true;
            material.nomadTexture.name = readLeafString(doc, child, w);
        } else if (key == "nt_flags") {
            duplicate(child, seenNtFlags);
            material.nomadTexture.hasFlags = true;
            material.nomadTexture.flags = readU32Property(doc, child, w);
        } else if (key == "dc") {
            if (material.hasDiffuse) throw std::runtime_error(w + ": duplicate property");
            material.hasDiffuse = true;
            material.diffuse = readColorProperty(doc, child, w);
        } else if (key == "ec") {
            if (material.hasEmission) throw std::runtime_error(w + ": duplicate property");
            material.hasEmission = true;
            material.emission = readColorProperty(doc, child, w);
        } else if (key == "ac") {
            if (material.hasAmbient) throw std::runtime_error(w + ": duplicate property");
            material.hasAmbient = true;
            material.ambient = readColorProperty(doc, child, w);
        } else if (key == "sc") {
            if (material.hasSpecular) throw std::runtime_error(w + ": duplicate property");
            material.hasSpecular = true;
            material.specular = readColorProperty(doc, child, w);
        } else if (key == "oc") {
            if (material.hasOpacity) throw std::runtime_error(w + ": duplicate property");
            material.hasOpacity = true;
            material.opacity = readFloatProperty(doc, child, w);
        } else if (key == "sp") {
            if (material.hasSpecularPower) throw std::runtime_error(w + ": duplicate property");
            material.hasSpecularPower = true;
            material.specularPower = readFloatProperty(doc, child, w);
        } else if (key == "flip u") {
            if (material.hasFlipU) throw std::runtime_error(w + ": duplicate property");
            material.hasFlipU = true;
            material.flipU = readU32Property(doc, child, w) != 0;
        } else if (key == "flip v") {
            if (material.hasFlipV) throw std::runtime_error(w + ": duplicate property");
            material.hasFlipV = true;
            material.flipV = readU32Property(doc, child, w) != 0;
        } else if (key == "tilerate") {
            if (material.hasTileRate) throw std::runtime_error(w + ": duplicate property");
            material.hasTileRate = true;
            material.tileRate = readFloatProperty(doc, child, w);
        } else if (key == "tilerate0") {
            if (material.hasTileRate0) throw std::runtime_error(w + ": duplicate property");
            material.hasTileRate0 = true;
            material.tileRate0 = readFloatProperty(doc, child, w);
        } else if (key == "tilerate1") {
            if (material.hasTileRate1) throw std::runtime_error(w + ": duplicate property");
            material.hasTileRate1 = true;
            material.tileRate1 = readFloatProperty(doc, child, w);
        } else if (key == "alpha") {
            if (material.hasAlpha) throw std::runtime_error(w + ": duplicate property");
            material.hasAlpha = true;
            material.alpha = readFloatProperty(doc, child, w);
        } else if (key == "fade") {
            if (material.hasFade) throw std::runtime_error(w + ": duplicate property");
            material.hasFade = true;
            material.fade = readFloatProperty(doc, child, w);
        } else if (key == "scale") {
            if (material.hasScale) throw std::runtime_error(w + ": duplicate property");
            material.hasScale = true;
            material.scale = readFloatProperty(doc, child, w);
        } else {
            throw std::runtime_error("material '" + material.name + "': unknown property '" +
                                     child.name + "'");
        }
    }
    return material;
}

struct DdsHeader {
    std::uint32_t flags = 0;
    std::uint32_t height = 0;
    std::uint32_t width = 0;
    std::uint32_t mipCount = 0;
    std::uint32_t fourcc = 0;
    std::uint32_t bitCount = 0;
    std::uint32_t rMask = 0;
    std::uint32_t gMask = 0;
    std::uint32_t bMask = 0;
    std::uint32_t aMask = 0;
    std::uint32_t caps2 = 0;
};

DdsHeader parseDdsHeader(const std::string_view data) {
    if (data.size() < 128) {
        throw std::runtime_error("DDS truncated header");
    }
    if (std::memcmp(data.data(), "DDS ", 4) != 0) {
        throw std::runtime_error("DDS bad magic");
    }
    const std::uint32_t size = readU32(data, 4);
    if (size != 124) {
        throw std::runtime_error("DDS bad header size");
    }
    const std::uint32_t pfSize = readU32(data, 76);
    if (pfSize != 32) {
        throw std::runtime_error("DDS bad pixel format size");
    }
    DdsHeader h;
    h.flags = readU32(data, 8);
    h.height = readU32(data, 12);
    h.width = readU32(data, 16);
    h.mipCount = readU32(data, 28);
    h.fourcc = readU32(data, 84);
    h.bitCount = readU32(data, 88);
    h.rMask = readU32(data, 92);
    h.gMask = readU32(data, 96);
    h.bMask = readU32(data, 100);
    h.aMask = readU32(data, 104);
    h.caps2 = readU32(data, 112);
    if (h.width == 0 || h.height == 0) {
        throw std::runtime_error("DDS zero dimensions");
    }
    if (h.width > 16384 || h.height > 16384) {
        throw std::runtime_error("DDS dimensions out of range");
    }
    return h;
}

TextureFormat ddsFormat(const DdsHeader& h) {
    if (h.fourcc != 0) {
        if (h.fourcc == 0x31545844u) return TextureFormat::Dxt1;  // "DXT1"
        if (h.fourcc == 0x33545844u) return TextureFormat::Dxt3;  // "DXT3"
        if (h.fourcc == 0x35545844u) return TextureFormat::Dxt5;  // "DXT5"
        throw std::runtime_error("DDS unsupported FourCC");
    }
    if (h.bitCount == 16) {
        if (h.rMask == 0x7c00u && h.gMask == 0x03e0u && h.bMask == 0x001fu &&
            h.aMask == 0x8000u) {
            return TextureFormat::Rgba16_5551;
        }
        if (h.rMask == 0xf800u && h.gMask == 0x07e0u && h.bMask == 0x001fu &&
            h.aMask == 0x0000u) {
            return TextureFormat::Rgb16_565;
        }
        if (h.rMask == 0x7c00u && h.gMask == 0x03e0u && h.bMask == 0x001fu &&
            h.aMask == 0x0000u) {
            return TextureFormat::Rgb16_555;
        }
        if (h.rMask == 0x0f00u && h.gMask == 0x00f0u && h.bMask == 0x000fu &&
            h.aMask == 0xf000u) {
            return TextureFormat::Rgba16_4444;
        }
        throw std::runtime_error("DDS unsupported 16-bit masks");
    }
    if (h.bitCount == 24) {
        if (h.rMask == 0xff0000u && h.gMask == 0x00ff00u && h.bMask == 0x0000ffu &&
            h.aMask == 0u) {
            return TextureFormat::Rgb24_888;
        }
        throw std::runtime_error("DDS unsupported 24-bit masks");
    }
    if (h.bitCount == 32) {
        if (h.rMask == 0x00ff0000u && h.gMask == 0x0000ff00u && h.bMask == 0x000000ffu &&
            h.aMask == 0xff000000u) {
            return TextureFormat::Rgba32_8888;
        }
        throw std::runtime_error("DDS unsupported 32-bit masks");
    }
    throw std::runtime_error("DDS unsupported pixel format");
}

std::uint32_t mipDimension(std::uint32_t base, std::uint32_t level) {
    if (level >= 32) return 1;
    return std::max<std::uint32_t>(1, base >> level);
}

Texture decodeDds(std::string name, const std::string_view data, bool expectCube) {
    const DdsHeader h = parseDdsHeader(data);
    const TextureFormat format = ddsFormat(h);
    const std::uint32_t levels = h.mipCount == 0 ? 1 : h.mipCount;
    if (levels > 32) {
        throw std::runtime_error("DDS mip count out of range");
    }

    bool cube = false;
    if ((h.caps2 & 0x200u) != 0 || (h.caps2 & 0xfc00u) != 0) {
        if ((h.caps2 & 0xfe00u) != 0xfe00u) {
            throw std::runtime_error("DDS partial cubemap");
        }
        cube = true;
    }
    if (cube != expectCube) {
        throw std::runtime_error(cube ? "DDS cubemap stored under MIPS" : "DDS CUBE is not a cubemap");
    }
    const std::uint32_t surfaceCount = cube ? 6u : 1u;

    const bool compressed = format == TextureFormat::Dxt1 || format == TextureFormat::Dxt3 ||
                            format == TextureFormat::Dxt5;
    const std::uint32_t bytesPerPixel = h.bitCount / 8;
    std::vector<std::pair<std::uint32_t, std::uint32_t>> dims;
    std::vector<std::size_t> levelSizes;
    dims.reserve(levels);
    levelSizes.reserve(levels);
    std::uint64_t surfaceBytes = 0;
    for (std::uint32_t i = 0; i < levels; ++i) {
        const std::uint32_t w = mipDimension(h.width, i);
        const std::uint32_t v = mipDimension(h.height, i);
        dims.emplace_back(w, v);
        std::uint64_t bytes = 0;
        if (compressed) {
            const std::uint64_t bw = (static_cast<std::uint64_t>(w) + 3) / 4;
            const std::uint64_t bh = (static_cast<std::uint64_t>(v) + 3) / 4;
            bytes = bw * bh * (format == TextureFormat::Dxt1 ? 8u : 16u);
        } else {
            bytes = static_cast<std::uint64_t>(w) * v * bytesPerPixel;
        }
        if (bytes > std::numeric_limits<std::size_t>::max()) {
            throw std::runtime_error("DDS mip size overflow");
        }
        levelSizes.push_back(static_cast<std::size_t>(bytes));
        surfaceBytes += bytes;
    }
    const std::uint64_t expectedPayload = surfaceBytes * surfaceCount;
    if (data.size() - 128 != expectedPayload) {
        throw std::runtime_error("DDS payload size mismatch: expected " +
                                 std::to_string(expectedPayload) + ", got " +
                                 std::to_string(data.size() - 128));
    }

    Texture texture;
    texture.name = std::move(name);
    texture.storage = cube ? TextureStorage::Cube : TextureStorage::Mips;
    texture.format = format;
    texture.flip = true;
    texture.width = h.width;
    texture.height = h.height;
    std::size_t offset = 128;
    for (std::uint32_t s = 0; s < surfaceCount; ++s) {
        TextureSurface surface;
        for (std::uint32_t i = 0; i < levels; ++i) {
            TextureMip mip;
            mip.width = dims[i].first;
            mip.height = dims[i].second;
            mip.pixels.assign(data.data() + offset, data.data() + offset + levelSizes[i]);
            offset += levelSizes[i];
            surface.mips.push_back(std::move(mip));
        }
        texture.surfaces.push_back(std::move(surface));
    }
    return texture;
}

struct TargaResult {
    TextureMip mip;
    TextureFormat format = TextureFormat::Rgb24_888;
    bool flip = false;
    std::uint32_t bitDepth = 0;
};

TargaResult decodeTarga(std::string_view data) {
    if (data.size() < 18) {
        throw std::runtime_error("Targa truncated header");
    }
    const auto* b = reinterpret_cast<const unsigned char*>(data.data());
    const std::uint8_t idLength = b[0];
    const std::uint8_t colorMapType = b[1];
    const std::uint8_t imageType = b[2];
    const std::uint16_t colorMapFirst = readU16(data, 3);
    const std::uint16_t colorMapLength = readU16(data, 5);
    const std::uint8_t colorMapEntryBits = b[7];
    const std::uint16_t width = readU16(data, 12);
    const std::uint16_t height = readU16(data, 14);
    const std::uint8_t pixelDepth = b[16];
    const std::uint8_t descriptor = b[17];
    if (width == 0 || height == 0) {
        throw std::runtime_error("Targa zero dimensions");
    }
    if ((descriptor & 0x10u) != 0) {
        throw std::runtime_error("Targa right-to-left origin unsupported");
    }
    if ((descriptor & 0xc0u) != 0) {
        throw std::runtime_error("Targa reserved descriptor bits set");
    }
    std::size_t offset = 18;
    if (offset + idLength > data.size()) {
        throw std::runtime_error("Targa truncated image id");
    }
    offset += idLength;

    if (imageType != 1 && imageType != 2) {
        throw std::runtime_error("Targa unsupported image type (RLE/compressed not supported)");
    }

    TargaResult result;
    result.mip.width = width;
    result.mip.height = height;
    result.flip = (descriptor & 0x20u) != 0;
    result.bitDepth = pixelDepth;
    const std::uint64_t pixelCount = static_cast<std::uint64_t>(width) * height;

    if (imageType == 1) {
        if (colorMapType != 1) throw std::runtime_error("Targa colour map type mismatch");
        if (pixelDepth != 8) throw std::runtime_error("Targa colour mapped depth != 8");
        if (colorMapLength == 0) throw std::runtime_error("Targa empty colour map");
        if (colorMapEntryBits != 24) {
            throw std::runtime_error("Targa unsupported colour map entry size");
        }
        const std::uint64_t mapBytes = static_cast<std::uint64_t>(colorMapLength) * 3;
        if (malformedOffset(offset, mapBytes, data.size())) {
            throw std::runtime_error("Targa truncated colour map");
        }
        std::vector<unsigned char> palette(static_cast<std::size_t>(mapBytes));
        for (std::uint16_t i = 0; i < colorMapLength; ++i) {
            const unsigned char* entry = b + offset + static_cast<std::size_t>(i) * 3;
            palette[static_cast<std::size_t>(i) * 3 + 0] = entry[2];
            palette[static_cast<std::size_t>(i) * 3 + 1] = entry[1];
            palette[static_cast<std::size_t>(i) * 3 + 2] = entry[0];
        }
        offset += static_cast<std::size_t>(mapBytes);
        if (malformedOffset(offset, pixelCount, data.size())) {
            throw std::runtime_error("Targa truncated pixels");
        }
        if (pixelCount > std::numeric_limits<std::size_t>::max() / 3) {
            throw std::runtime_error("Targa pixel size overflow");
        }
        result.mip.pixels.resize(static_cast<std::size_t>(pixelCount) * 3);
        for (std::uint64_t i = 0; i < pixelCount; ++i) {
            const std::uint32_t index = b[offset + i];
            if (index < colorMapFirst || index >= colorMapFirst + colorMapLength) {
                throw std::runtime_error("Targa palette index out of range");
            }
            const std::uint32_t pi = index - colorMapFirst;
            result.mip.pixels[i * 3 + 0] = palette[pi * 3 + 0];
            result.mip.pixels[i * 3 + 1] = palette[pi * 3 + 1];
            result.mip.pixels[i * 3 + 2] = palette[pi * 3 + 2];
        }
        result.format = TextureFormat::Rgb24_888;
        return result;
    }

    if (colorMapType != 0) {
        throw std::runtime_error("Targa colour map on truecolour image");
    }
    if (pixelDepth == 16) {
        const std::uint8_t alphaBits = descriptor & 0x0fu;
        if (alphaBits > 1) throw std::runtime_error("Targa 16-bit attribute bits > 1");
        const std::uint64_t bytes = pixelCount * 2;
        if (malformedOffset(offset, bytes, data.size())) {
            throw std::runtime_error("Targa truncated pixels");
        }
        result.mip.pixels.assign(b + offset, b + offset + bytes);
        result.format = alphaBits == 1 ? TextureFormat::Rgba16_5551 : TextureFormat::Rgb16_555;
        return result;
    }
    if (pixelDepth == 24) {
        const std::uint64_t bytes = pixelCount * 3;
        if (malformedOffset(offset, bytes, data.size())) {
            throw std::runtime_error("Targa truncated pixels");
        }
        result.mip.pixels.resize(static_cast<std::size_t>(bytes));
        for (std::uint64_t i = 0; i < pixelCount; ++i) {
            const unsigned char* p = b + offset + i * 3;
            result.mip.pixels[i * 3 + 0] = p[2];
            result.mip.pixels[i * 3 + 1] = p[1];
            result.mip.pixels[i * 3 + 2] = p[0];
        }
        result.format = TextureFormat::Rgb24_888;
        return result;
    }
    if (pixelDepth == 32) {
        const std::uint64_t bytes = pixelCount * 4;
        if (malformedOffset(offset, bytes, data.size())) {
            throw std::runtime_error("Targa truncated pixels");
        }
        result.mip.pixels.resize(static_cast<std::size_t>(bytes));
        for (std::uint64_t i = 0; i < pixelCount; ++i) {
            const unsigned char* p = b + offset + i * 4;
            result.mip.pixels[i * 4 + 0] = p[2];
            result.mip.pixels[i * 4 + 1] = p[1];
            result.mip.pixels[i * 4 + 2] = p[0];
            result.mip.pixels[i * 4 + 3] = p[3];
        }
        result.format = TextureFormat::Rgba32_8888;
        return result;
    }
    throw std::runtime_error("Targa unsupported pixel depth");
}

}  // namespace

const UtfNode* findMaterialLibrary(const UtfDocument& doc) noexcept {
    if (!doc.hasRoot() || !doc.root().isDirectory) return nullptr;
    return findChild(doc.root(), "Material library");
}

const UtfNode* findTextureLibrary(const UtfDocument& doc) noexcept {
    if (!doc.hasRoot() || !doc.root().isDirectory) return nullptr;
    return findChild(doc.root(), "Texture library");
}

const char* textureFormatName(TextureFormat format) noexcept {
    switch (format) {
        case TextureFormat::Dxt1: return "dxt1";
        case TextureFormat::Dxt3: return "dxt3";
        case TextureFormat::Dxt5: return "dxt5";
        case TextureFormat::Rgb16_555: return "rgb16_555";
        case TextureFormat::Rgba16_5551: return "rgba16_5551";
        case TextureFormat::Rgb16_565: return "rgb16_565";
        case TextureFormat::Rgba16_4444: return "rgba16_4444";
        case TextureFormat::Rgb24_888: return "rgb24_888";
        case TextureFormat::Rgba32_8888: return "rgba32_8888";
    }
    return "unknown";
}

MaterialLibrary parseMaterialLibrary(const UtfDocument& doc, const UtfNode& library) {
    if (!library.isDirectory) {
        throw std::runtime_error("Material library is not a directory");
    }
    const UtfNode* countNode = nullptr;
    std::vector<const UtfNode*> materialDirs;
    for (const UtfNode& child : library.children) {
        if (child.isDirectory) {
            materialDirs.push_back(&child);
        } else if (lowerAscii(child.name) == "material count") {
            if (countNode != nullptr) {
                throw std::runtime_error("Material library duplicate 'material count'");
            }
            countNode = &child;
        } else {
            throw std::runtime_error("Material library unexpected file '" + child.name + "'");
        }
    }
    if (countNode == nullptr) {
        throw std::runtime_error("Material library missing 'material count'");
    }
    expectSize(doc, *countNode, 4, "Material library 'material count'");
    const std::int32_t declared = static_cast<std::int32_t>(readU32(doc.leafData(*countNode), 0));
    if (declared < 0 || static_cast<std::size_t>(declared) != materialDirs.size()) {
        throw std::runtime_error("Material library count mismatch: declared " +
                                 std::to_string(declared) + ", found " +
                                 std::to_string(materialDirs.size()));
    }
    MaterialLibrary result;
    result.materials.reserve(materialDirs.size());
    std::vector<std::string> names;
    for (const UtfNode* matNode : materialDirs) {
        Material material = parseMaterial(doc, *matNode);
        const std::string lowerName = lowerAscii(material.name);
        if (std::find(names.begin(), names.end(), lowerName) != names.end()) {
            throw std::runtime_error("Material library duplicate name '" + material.name + "'");
        }
        names.push_back(lowerName);
        result.materials.push_back(std::move(material));
    }
    return result;
}

TextureLibrary parseTextureLibrary(const UtfDocument& doc, const UtfNode& library) {
    if (!library.isDirectory) {
        throw std::runtime_error("Texture library is not a directory");
    }
    TextureLibrary result;
    for (const UtfNode& entry : library.children) {
        if (!entry.isDirectory) {
            throw std::runtime_error("Texture library unexpected file '" + entry.name + "'");
        }
        const std::string context = "texture '" + entry.name + "'";
        if (findChild(entry, "Frame rects") != nullptr) {
            ++result.animatedSkipped;
            continue;
        }
        if (findChild(entry, "Palette 8 bit") != nullptr) {
            ++result.paletteSkipped;
            continue;
        }
        const UtfNode* cubeNode = findChild(entry, "CUBE");
        const UtfNode* mipsNode = findChild(entry, "MIPS");
        if (cubeNode != nullptr || mipsNode != nullptr) {
            const UtfNode* dds = cubeNode != nullptr ? cubeNode : mipsNode;
            if (dds->isDirectory) {
                throw std::runtime_error(context + ": " + dds->name + " is a directory");
            }
            result.textures.push_back(
                decodeDds(entry.name, doc.leafData(*dds), cubeNode != nullptr));
            continue;
        }
        // Targa chain MIP0..n: collect direct MIP<number> leaves.
        std::vector<const UtfNode*> levels;
        std::vector<bool> seen;
        bool anyMip = false;
        for (const UtfNode& child : entry.children) {
            const std::string lower = lowerAscii(child.name);
            if (lower.size() > 3 && lower.compare(0, 3, "mip") == 0) {
                bool digits = true;
                for (std::size_t i = 3; i < lower.size(); ++i) {
                    if (!std::isdigit(static_cast<unsigned char>(lower[i]))) {
                        digits = false;
                        break;
                    }
                }
                if (!digits) continue;
                if (child.isDirectory) {
                    throw std::runtime_error(context + ": " + child.name + " is a directory");
                }
                const std::string num = lower.substr(3);
                if (num.size() > 6) {
                    throw std::runtime_error(context + ": mip index out of range");
                }
                const std::size_t index = static_cast<std::size_t>(std::stoul(num));
                if (index >= 4096) {
                    throw std::runtime_error(context + ": mip index out of range");
                }
                if (levels.size() <= index) {
                    levels.resize(index + 1, nullptr);
                    seen.resize(index + 1, false);
                }
                if (seen[index]) {
                    throw std::runtime_error(context + ": duplicate " + child.name);
                }
                seen[index] = true;
                levels[index] = &child;
                anyMip = true;
            }
        }
        if (!anyMip) {
            throw std::runtime_error(context + ": no CUBE, MIPS, MIP0..n, Frame rects or Palette 8 bit");
        }
        for (std::size_t i = 0; i < levels.size(); ++i) {
            if (levels[i] == nullptr) {
                throw std::runtime_error(context + ": mip chain has gap at MIP" +
                                         std::to_string(i));
            }
        }
        Texture texture;
        texture.name = entry.name;
        texture.storage = TextureStorage::Targa;
        TextureSurface surface;
        bool first = true;
        TextureFormat format = TextureFormat::Rgb24_888;
        bool flip = false;
        std::uint32_t baseWidth = 0, baseHeight = 0;
        for (std::size_t i = 0; i < levels.size(); ++i) {
            TargaResult r = decodeTarga(doc.leafData(*levels[i]));
            if (first) {
                first = false;
                format = r.format;
                flip = r.flip;
                baseWidth = r.mip.width;
                baseHeight = r.mip.height;
                texture.width = baseWidth;
                texture.height = baseHeight;
            } else {
                if (r.format != format) {
                    throw std::runtime_error(context + ": mip levels disagree on pixel format");
                }
                if (r.flip != flip) {
                    throw std::runtime_error(context + ": mip levels disagree on origin");
                }
                const std::uint32_t expectedW =
                    mipDimension(baseWidth, static_cast<std::uint32_t>(i));
                const std::uint32_t expectedH =
                    mipDimension(baseHeight, static_cast<std::uint32_t>(i));
                if (r.mip.width != expectedW || r.mip.height != expectedH) {
                    throw std::runtime_error(context + ": mip " + std::to_string(i) +
                                             " dimensions disagree with chain");
                }
            }
            surface.mips.push_back(std::move(r.mip));
        }
        texture.format = format;
        texture.flip = flip;
        texture.surfaces.push_back(std::move(surface));
        result.textures.push_back(std::move(texture));
    }
    return result;
}

}  // namespace fldata
