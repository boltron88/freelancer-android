#pragma once

// Freelancer Material library and Texture library extraction from UTF containers.
//
// Formats implemented from treewyrm/freelancer docs/modules/MATERIAL.md and
// TEXTURE.md (MIT, recorded in THIRD_PARTY.md): Material records with the
// documented properties and texture slot references; textures stored as DDS
// (MIPS/CUBE) or Targa mip chains (MIP0..n). Animated and 8-bit paletted
// entries are recognised and counted but their pixels are out of scope.
// Malformed input throws std::runtime_error; callers report diagnostics.

#include "fldata/utf.h"

#include <cstdint>
#include <string>
#include <vector>

namespace fldata {

struct MaterialColor {
    float r = 0.0f;
    float g = 0.0f;
    float b = 0.0f;
};

struct MaterialTextureRef {
    bool present = false;
    std::string name;
    bool hasFlags = false;
    std::uint32_t flags = 0;
};

struct Material {
    std::string name;

    bool hasType = false;
    std::string type;

    bool hasDiffuse = false;   // Dc
    MaterialColor diffuse;
    bool hasEmission = false;  // Ec
    MaterialColor emission;
    bool hasAmbient = false;   // Ac
    MaterialColor ambient;
    bool hasSpecular = false;  // Sc
    MaterialColor specular;

    bool hasOpacity = false;  // Oc
    float opacity = 0.0f;
    bool hasSpecularPower = false;  // Sp
    float specularPower = 0.0f;

    bool hasFlipU = false;
    bool flipU = false;
    bool hasFlipV = false;
    bool flipV = false;

    bool hasTileRate = false;
    float tileRate = 0.0f;
    bool hasTileRate0 = false;
    float tileRate0 = 0.0f;
    bool hasTileRate1 = false;
    float tileRate1 = 0.0f;

    bool hasAlpha = false;
    float alpha = 0.0f;
    bool hasFade = false;
    float fade = 0.0f;
    bool hasScale = false;
    float scale = 0.0f;

    MaterialTextureRef diffuseTexture;   // Dt
    MaterialTextureRef emissionTexture;  // Et
    MaterialTextureRef bumpTexture;      // Bt
    MaterialTextureRef maskTexture;      // Dm
    MaterialTextureRef maskTexture0;     // Dm0
    MaterialTextureRef maskTexture1;     // Dm1
    MaterialTextureRef nomadTexture;     // Nt
};

struct MaterialLibrary {
    std::vector<Material> materials;
};

// Direct root children matching the given ASCII case-insensitive name, or null.
const UtfNode* findMaterialLibrary(const UtfDocument& doc) noexcept;
const UtfNode* findTextureLibrary(const UtfDocument& doc) noexcept;

MaterialLibrary parseMaterialLibrary(const UtfDocument& doc, const UtfNode& library);

enum class TextureFormat {
    Dxt1,
    Dxt3,
    Dxt5,
    Rgb16_555,
    Rgba16_5551,
    Rgb16_565,
    Rgba16_4444,
    Rgb24_888,
    Rgba32_8888,
};

const char* textureFormatName(TextureFormat format) noexcept;

enum class TextureStorage {
    Mips,   // DDS MIPS
    Cube,   // DDS CUBE with six surfaces
    Targa,  // MIP0..n Targa chain
};

struct TextureMip {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::vector<std::uint8_t> pixels;
};

struct TextureSurface {
    std::vector<TextureMip> mips;
};

struct Texture {
    std::string name;
    TextureStorage storage = TextureStorage::Mips;
    TextureFormat format = TextureFormat::Rgb24_888;
    bool flip = false;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    // One surface for MIPS/Targa, six (+X,-X,+Y,-Y,+Z,-Z) for CUBE.
    std::vector<TextureSurface> surfaces;
};

struct TextureLibrary {
    std::vector<Texture> textures;
    std::uint32_t animatedSkipped = 0;
    std::uint32_t paletteSkipped = 0;
};

TextureLibrary parseTextureLibrary(const UtfDocument& doc, const UtfNode& library);

}  // namespace fldata
