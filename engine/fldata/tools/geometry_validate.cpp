#include "fldata/geometry.h"
#include "fldata/utf.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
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
    return ext == ".cmp" || ext == ".3db" || ext == ".vms";
}

std::string readFile(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        throw std::runtime_error("cannot open file");
    }
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

}  // namespace

int main(int argc, char** argv) {
    bool verbose = false;
    std::vector<fs::path> inputs;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--verbose") {
            verbose = true;
        } else {
            inputs.emplace_back(arg);
        }
    }
    if (inputs.empty()) {
        std::cerr << "usage: geometry_validate [--verbose] <file|dir>...\n";
        return 2;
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

    std::uint64_t utfFiles = 0;
    std::uint64_t geometryFiles = 0;
    std::uint64_t failedFiles = 0;
    std::uint64_t cmpFiles = 0;
    std::uint64_t dbFiles = 0;
    std::uint64_t vmsFiles = 0;
    std::uint64_t meshes = 0;
    std::uint64_t groups = 0;
    std::uint64_t vertices = 0;
    std::uint64_t indices = 0;
    std::uint64_t triangles = 0;
    std::uint64_t fragments = 0;
    std::uint64_t levels = 0;
    std::uint64_t wires = 0;
    std::uint64_t parts = 0;
    std::uint64_t joints = 0;
    std::map<std::uint32_t, std::uint64_t> fvfCounts;
    std::map<std::uint32_t, std::uint64_t> primitiveCounts;
    std::map<std::string, std::uint64_t> jointCounts;

    for (const fs::path& path : files) {
        const std::string ext = lower(path.extension().string());
        if (ext == ".cmp") ++cmpFiles;
        else if (ext == ".3db") ++dbFiles;
        else ++vmsFiles;
        try {
            const std::string bytes = readFile(path);
            const fldata::UtfDocument doc = fldata::UtfDocument::parse(bytes);
            ++utfFiles;
            if (!doc.hasRoot() || doc.hasDiagnostics()) {
                throw std::runtime_error("UTF container has diagnostics or no root");
            }
            const fldata::Model model = fldata::parseModel(doc);
            ++geometryFiles;

            std::uint64_t fileMeshes = model.meshes.size();
            std::uint64_t fileGroups = 0;
            std::uint64_t fileVertices = 0;
            std::uint64_t fileIndices = 0;
            std::uint64_t fileTriangles = 0;
            for (const fldata::Mesh& mesh : model.meshes) {
                ++meshes;
                fileGroups += mesh.groups.size();
                fileVertices += mesh.vertices.size();
                fileIndices += mesh.indices.size();
                const std::uint64_t n = mesh.indices.size();
                if (mesh.primitive == 4) {
                    fileTriangles += n / 3;
                } else if ((mesh.primitive == 5 || mesh.primitive == 6) && n >= 3) {
                    fileTriangles += n - 2;
                }
                ++fvfCounts[mesh.format];
                ++primitiveCounts[mesh.primitive];
            }
            groups += fileGroups;
            vertices += fileVertices;
            indices += fileIndices;
            triangles += fileTriangles;

            std::uint64_t fileLevels = 0;
            std::uint64_t fileWires = 0;
            for (const fldata::Fragment& fragment : model.fragments) {
                ++fragments;
                fileLevels += fragment.part.levels.size();
                if (fragment.part.wire.has_value()) ++fileWires;
            }
            levels += fileLevels;
            wires += fileWires;

            std::uint64_t fileParts = 0;
            std::uint64_t fileJoints = 0;
            if (model.compound.has_value()) {
                fileParts = model.compound->parts.size();
                fileJoints = model.compound->joints.size();
                parts += fileParts;
                joints += fileJoints;
                for (const fldata::Joint& joint : model.compound->joints) {
                    ++jointCounts[joint.type];
                }
            }
            if (verbose) {
                std::cout << path.string() << ": meshes=" << fileMeshes
                          << " groups=" << fileGroups << " vertices=" << fileVertices
                          << " indices=" << fileIndices << " triangles=" << fileTriangles
                          << " fragments=" << model.fragments.size()
                          << " levels=" << fileLevels << " wires=" << fileWires
                          << " parts=" << fileParts << " joints=" << fileJoints << "\n";
            }
        } catch (const std::exception& e) {
            ++failedFiles;
            std::cout << "FAIL " << path.string() << ": " << e.what() << "\n";
        }
    }

    std::cout << "TOTAL files=" << files.size() << " cmp=" << cmpFiles << " 3db=" << dbFiles
              << " vms=" << vmsFiles << " utf=" << utfFiles << " geometryOk=" << geometryFiles
              << " failed=" << failedFiles << "\n";
    std::cout << "MESHES=" << meshes << " GROUPS=" << groups << " VERTICES=" << vertices
              << " INDICES=" << indices << " TRIANGLES=" << triangles
              << " FRAGMENTS=" << fragments << " LEVELS=" << levels
              << " WIRES=" << wires << " PARTS=" << parts << " JOINTS=" << joints << "\n";
    std::cout << "FVF:";
    for (const auto& [format, count] : fvfCounts) {
        std::cout << " 0x" << std::hex << std::setw(3) << std::setfill('0') << format
                  << std::dec << "=" << count;
    }
    std::cout << "\nPRIMITIVE:";
    for (const auto& [primitive, count] : primitiveCounts) {
        std::cout << " " << primitive << "=" << count;
    }
    std::cout << "\nJOINT_TYPES:";
    for (const auto& [type, count] : jointCounts) {
        std::cout << " " << type << "=" << count;
    }
    std::cout << "\n";
    return failedFiles == 0 ? 0 : 1;
}
