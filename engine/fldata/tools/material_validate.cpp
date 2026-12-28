#include "fldata/geometry.h"
#include "fldata/material.h"
#include "fldata/utf.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

bool wantedExtension(const fs::path& path) {
    const std::string ext = lower(path.extension().string());
    return ext == ".mat" || ext == ".txm" || ext == ".utf";
}

std::string readFile(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        throw std::runtime_error("cannot open file");
    }
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

struct ShipCheck {
    fs::path model;
    fs::path materials;
};

int runShipCheck(const ShipCheck& check) {
    try {
        const std::string modelBytes = readFile(check.model);
        const fldata::UtfDocument modelDoc = fldata::UtfDocument::parse(modelBytes);
        if (!modelDoc.hasRoot() || modelDoc.hasDiagnostics()) {
            throw std::runtime_error("model UTF has diagnostics or no root");
        }
        const fldata::Model model = fldata::parseModel(modelDoc);

        const std::string matBytes = readFile(check.materials);
        const fldata::UtfDocument matDoc = fldata::UtfDocument::parse(matBytes);
        if (!matDoc.hasRoot() || matDoc.hasDiagnostics()) {
            throw std::runtime_error("material UTF has diagnostics or no root");
        }
        const fldata::UtfNode* libraryNode = fldata::findMaterialLibrary(matDoc);
        if (libraryNode == nullptr) {
            throw std::runtime_error("ship .mat has no Material library");
        }
        const fldata::MaterialLibrary library = fldata::parseMaterialLibrary(matDoc, *libraryNode);
        std::map<std::uint32_t, std::vector<std::string>> byId;
        for (const fldata::Material& material : library.materials) {
            byId[fldata::resourceId(material.name)].push_back(material.name);
        }

        std::uint64_t groups = 0;
        std::uint64_t resolved = 0;
        std::uint64_t unresolved = 0;
        std::uint64_t collisions = 0;
        for (const fldata::Mesh& mesh : model.meshes) {
            for (const fldata::MeshGroup& group : mesh.groups) {
                ++groups;
                const auto it = byId.find(group.materialId);
                if (it == byId.end()) {
                    ++unresolved;
                    std::cout << "UNRESOLVED " << check.model.string()
                              << " materialId=0x" << std::hex << group.materialId << std::dec
                              << " groupName='" << group.materialName << "'\n";
                } else {
                    ++resolved;
                    if (it->second.size() > 1) ++collisions;
                }
            }
        }
        std::cout << "SHIP model=" << check.model.string()
                  << " mat=" << check.materials.string()
                  << " materials=" << library.materials.size() << " groups=" << groups
                  << " resolved=" << resolved << " unresolved=" << unresolved
                  << " collisions=" << collisions << "\n";
        return unresolved == 0 ? 0 : 1;
    } catch (const std::exception& e) {
        std::cout << "FAIL SHIP " << check.model.string() << " : " << e.what() << "\n";
        return 1;
    }
}

}  // namespace

int main(int argc, char** argv) {
    bool verbose = false;
    std::vector<ShipCheck> ships;
    std::vector<fs::path> inputs;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--verbose") {
            verbose = true;
        } else if (arg == "--ship") {
            if (i + 2 >= argc) {
                std::cerr << "--ship requires <model.cmp> <materials.mat>\n";
                return 2;
            }
            ships.push_back({argv[i + 1], argv[i + 2]});
            i += 2;
        } else {
            inputs.emplace_back(arg);
        }
    }
    if (inputs.empty() && ships.empty()) {
        std::cerr << "usage: material_validate [--verbose] [--ship <model> <mat>]... <file|dir>...\n";
        return 2;
    }

    int exitCode = 0;
    for (const ShipCheck& ship : ships) {
        if (runShipCheck(ship) != 0) exitCode = 1;
    }

    std::vector<fs::path> files;
    std::error_code ec;
    for (const fs::path& input : inputs) {
        if (fs::is_regular_file(input, ec)) {
            if (wantedExtension(input)) files.push_back(input);
        } else if (fs::is_directory(input, ec)) {
            for (fs::recursive_directory_iterator it(input, ec), end; it != end; it.increment(ec)) {
                if (ec) break;
                if (it->is_regular_file(ec) && wantedExtension(it->path())) {
                    files.push_back(it->path());
                }
            }
        } else {
            std::cerr << "not found: " << input << "\n";
            return 2;
        }
    }
    std::sort(files.begin(), files.end());

    std::uint64_t matFiles = 0;
    std::uint64_t txmFiles = 0;
    std::uint64_t utfFiles = 0;
    std::uint64_t utfNoLibrary = 0;
    std::uint64_t okFiles = 0;
    std::uint64_t failedFiles = 0;
    std::uint64_t materialLibraries = 0;
    std::uint64_t textureLibraries = 0;
    std::uint64_t materials = 0;
    std::uint64_t textures = 0;
    std::uint64_t mipLevels = 0;
    std::uint64_t animatedSkipped = 0;
    std::uint64_t paletteSkipped = 0;
    std::uint64_t totalTextureBytes = 0;
    std::map<std::string, std::uint64_t> materialTypes;
    std::map<std::string, std::uint64_t> formatHistogram;
    std::map<std::string, std::uint64_t> formatBytes;
    std::map<std::string, std::uint64_t> storageHistogram;

    for (const fs::path& path : files) {
        const std::string ext = lower(path.extension().string());
        if (ext == ".mat") ++matFiles;
        else if (ext == ".txm") ++txmFiles;
        else ++utfFiles;
        try {
            const std::string bytes = readFile(path);
            const fldata::UtfDocument doc = fldata::UtfDocument::parse(bytes);
            if (!doc.hasRoot() || doc.hasDiagnostics()) {
                throw std::runtime_error("UTF container has diagnostics or no root");
            }
            const fldata::UtfNode* matNode = fldata::findMaterialLibrary(doc);
            const fldata::UtfNode* texNode = fldata::findTextureLibrary(doc);
            if (matNode == nullptr && texNode == nullptr) {
                if (ext == ".utf") {
                    ++utfNoLibrary;
                    ++okFiles;
                    continue;
                }
                throw std::runtime_error("no Material library or Texture library");
            }

            std::uint64_t fileMaterials = 0;
            std::uint64_t fileTextures = 0;
            std::uint64_t fileBytes = 0;
            if (matNode != nullptr) {
                const fldata::MaterialLibrary library = fldata::parseMaterialLibrary(doc, *matNode);
                ++materialLibraries;
                fileMaterials = library.materials.size();
                materials += fileMaterials;
                for (const fldata::Material& material : library.materials) {
                    ++materialTypes[material.type];
                }
            }
            if (texNode != nullptr) {
                const fldata::TextureLibrary library = fldata::parseTextureLibrary(doc, *texNode);
                ++textureLibraries;
                fileTextures = library.textures.size();
                textures += fileTextures;
                animatedSkipped += library.animatedSkipped;
                paletteSkipped += library.paletteSkipped;
                for (const fldata::Texture& texture : library.textures) {
                    const char* fmt = fldata::textureFormatName(texture.format);
                    ++formatHistogram[fmt];
                    const char* storage = "other";
                    if (texture.storage == fldata::TextureStorage::Mips) storage = "mips";
                    else if (texture.storage == fldata::TextureStorage::Cube) storage = "cube";
                    else if (texture.storage == fldata::TextureStorage::Targa) storage = "targa";
                    ++storageHistogram[storage];
                    for (const fldata::TextureSurface& surface : texture.surfaces) {
                        mipLevels += surface.mips.size();
                        for (const fldata::TextureMip& mip : surface.mips) {
                            fileBytes += mip.pixels.size();
                            formatBytes[fmt] += mip.pixels.size();
                        }
                    }
                }
                totalTextureBytes += fileBytes;
            }
            ++okFiles;
            if (verbose) {
                std::cout << path.string() << ": materials=" << fileMaterials
                          << " textures=" << fileTextures << " bytes=" << fileBytes << "\n";
            }
        } catch (const std::exception& e) {
            ++failedFiles;
            exitCode = 1;
            std::cout << "FAIL " << path.string() << ": " << e.what() << "\n";
        }
    }

    if (!files.empty()) {
    std::cout << "TOTAL files=" << files.size() << " mat=" << matFiles << " txm=" << txmFiles
              << " utf=" << utfFiles << " utfNoLibrary=" << utfNoLibrary << " ok=" << okFiles
              << " failed=" << failedFiles << "\n";
    std::cout << "MATERIAL_LIBRARIES=" << materialLibraries << " MATERIALS=" << materials
              << " TEXTURE_LIBRARIES=" << textureLibraries << " TEXTURES=" << textures
              << " MIP_LEVELS=" << mipLevels << " ANIMATED_SKIPPED=" << animatedSkipped
              << " PALETTE_SKIPPED=" << paletteSkipped
              << " TOTAL_TEXTURE_BYTES=" << totalTextureBytes << "\n";
    std::cout << "MATERIAL_TYPES:";
    for (const auto& [type, count] : materialTypes) {
        std::cout << " " << (type.empty() ? "<empty>" : type) << "=" << count;
    }
    std::cout << "\n";
    std::cout << "STORAGE:";
    for (const auto& [storage, count] : storageHistogram) {
        std::cout << " " << storage << "=" << count;
    }
    std::cout << "\n";
    std::cout << "FORMATS:";
    for (const auto& [format, count] : formatHistogram) {
        std::cout << " " << format << "=" << count << "(" << formatBytes[format] << "B)";
    }
    std::cout << "\n";
    }
    return exitCode;
}
