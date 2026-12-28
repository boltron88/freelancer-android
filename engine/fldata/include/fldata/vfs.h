#pragma once

// Case-insensitive virtual filesystem over a read-only imported game tree.
//
// Virtual paths use either '/' or '\' separators, are relative to the root,
// and must not contain ".." components. Lookup walks the real filesystem
// matching each path component case-insensitively, preferring an exact match.

#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace fldata {

class Vfs {
public:
    explicit Vfs(std::string root = {});

    bool setRoot(std::string root);
    void clear();
    const std::string& root() const { return root_; }
    bool empty() const { return root_.empty(); }

    // Returns canonical relative path using '/', or nullopt for traversal/NUL.
    static std::optional<std::string> normalize(std::string_view path);

    // Absolute real path for virtual path, or nullopt if not found/escapes root.
    std::optional<std::string> resolve(std::string_view virtualPath);

    bool exists(std::string_view virtualPath);
    bool readFile(std::string_view virtualPath, std::string& out,
                  std::string* error = nullptr);

private:
    const std::vector<std::string>* listDir(const std::string& realDir);

    std::string root_;
    std::unordered_map<std::string, std::vector<std::string>> dirCache_;
};

}  // namespace fldata
