#include "fldata/utf.h"

#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

int main(int argc, char** argv) {
    if (argc < 2) {
        std::cerr << "usage: utf_validate FILE...\n";
        return 1;
    }
    std::size_t totalFiles = 0;
    std::size_t totalNodes = 0;
    std::size_t totalLeaves = 0;
    std::size_t totalLeafBytes = 0;
    std::size_t totalDiagnostics = 0;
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
        const std::string bytes = buffer.str();
        const fldata::UtfDocument doc = fldata::UtfDocument::parse(bytes);
        std::size_t leaves = 0;
        std::size_t leafBytes = 0;
        std::vector<const fldata::UtfNode*> stack;
        if (doc.hasRoot()) stack.push_back(&doc.root());
        while (!stack.empty()) {
            const fldata::UtfNode* node = stack.back();
            stack.pop_back();
            if (node->isDirectory) {
                for (const fldata::UtfNode& child : node->children) {
                    if (child.isDirectory) {
                        stack.push_back(&child);
                    } else {
                        ++leaves;
                        leafBytes += doc.leafSpan(child).size;
                    }
                }
            } else {
                ++leaves;
                leafBytes += doc.leafSpan(*node).size;
            }
        }
        ++totalFiles;
        if (doc.hasDiagnostics()) {
            ++failedFiles;
        } else {
            ++cleanFiles;
        }
        totalNodes += doc.nodeCount();
        totalLeaves += leaves;
        totalLeafBytes += leafBytes;
        totalDiagnostics += doc.diagnostics().size();
        std::cout << path << ": nodes=" << doc.nodeCount()
                  << " leaves=" << leaves
                  << " leafBytes=" << leafBytes
                  << " diagnostics=" << doc.diagnostics().size() << "\n";
        for (const auto& diag : doc.diagnostics()) {
            std::cout << "  offset " << diag.offset << ": " << diag.message << "\n";
        }
    }
    std::cout << "TOTAL files=" << totalFiles << " nodes=" << totalNodes
              << " leaves=" << totalLeaves << " leafBytes=" << totalLeafBytes
              << " diagnostics=" << totalDiagnostics
              << " ok=" << cleanFiles << " failed=" << failedFiles << "\n";
    if (ioError) return 1;
    if (totalDiagnostics != 0) return 2;
    return 0;
}
