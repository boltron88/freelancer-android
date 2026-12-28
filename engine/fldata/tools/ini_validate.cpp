#include "fldata/ini.h"

#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

int main(int argc, char** argv) {
    if (argc < 2) {
        std::cerr << "usage: ini_validate FILE...\n";
        return 1;
    }
    std::size_t totalFiles = 0;
    std::size_t totalSections = 0;
    std::size_t totalKeys = 0;
    std::size_t totalDiagnostics = 0;
    std::size_t totalBini = 0;
    std::size_t totalText = 0;
    std::size_t cleanFiles = 0;
    std::size_t failedFiles = 0;
    bool ioError = false;

    for (int i = 1; i < argc; ++i) {
        const std::string path = argv[i];
        std::ifstream in(path, std::ios::binary);
        if (!in) {
            std::cerr << path << ": cannot open\n";
            ioError = true;
            continue;
        }
        std::ostringstream buffer;
        buffer << in.rdbuf();
        if (in.bad()) {
            std::cerr << path << ": read error\n";
            ioError = true;
            continue;
        }
        const std::string text = buffer.str();
        const bool isBini = text.size() >= 4 && text.compare(0, 4, "BINI") == 0;
        const fldata::IniDocument doc = fldata::IniDocument::parse(text);
        std::size_t keys = 0;
        for (const auto& section : doc.sections()) keys += section.entries.size();
        ++totalFiles;
        if (isBini) {
            ++totalBini;
        } else {
            ++totalText;
        }
        if (doc.hasDiagnostics()) {
            ++failedFiles;
        } else {
            ++cleanFiles;
        }
        totalSections += doc.sections().size();
        totalKeys += keys;
        totalDiagnostics += doc.diagnostics().size();
        std::cout << path << ": format=" << (isBini ? "bini" : "text")
                  << " sections=" << doc.sections().size()
                  << " keys=" << keys
                  << " diagnostics=" << doc.diagnostics().size() << "\n";
        for (const auto& diag : doc.diagnostics()) {
            std::cout << "  line " << diag.line << ": " << diag.message << "\n";
        }
    }
    std::cout << "TOTAL files=" << totalFiles << " bini=" << totalBini
              << " text=" << totalText << " sections=" << totalSections
              << " keys=" << totalKeys << " diagnostics=" << totalDiagnostics
              << " ok=" << cleanFiles << " failed=" << failedFiles << "\n";
    if (ioError) return 1;
    if (totalDiagnostics != 0) return 2;
    return 0;
}
