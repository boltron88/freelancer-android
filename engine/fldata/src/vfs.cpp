#include "fldata/vfs.h"

#include <dirent.h>
#include <sys/stat.h>

#include <cctype>
#include <cerrno>
#include <cstring>
#include <fstream>

namespace fldata {

namespace {

std::string lowerAscii(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (unsigned char c : s) out.push_back(static_cast<char>(std::tolower(c)));
    return out;
}

bool isDirectory(const std::string& path) {
    struct stat st {};
    return stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

bool isRegularFile(const std::string& path) {
    struct stat st {};
    return stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode);
}

std::string joinPath(const std::string& base, const std::string& name) {
    if (base.empty() || base.back() == '/') return base + name;
    return base + "/" + name;
}

}  // namespace

Vfs::Vfs(std::string root) {
    setRoot(std::move(root));
}

bool Vfs::setRoot(std::string root) {
    while (root.size() > 1 && root.back() == '/') root.pop_back();
    if (root.empty() || !isDirectory(root)) {
        root_.clear();
        dirCache_.clear();
        return false;
    }
    root_ = std::move(root);
    dirCache_.clear();
    return true;
}

void Vfs::clear() {
    root_.clear();
    dirCache_.clear();
}

std::optional<std::string> Vfs::normalize(std::string_view path) {
    if (path.find('\0') != std::string_view::npos) return std::nullopt;
    std::string out;
    size_t i = 0;
    while (i < path.size()) {
        while (i < path.size() && (path[i] == '/' || path[i] == '\\')) ++i;
        size_t start = i;
        while (i < path.size() && path[i] != '/' && path[i] != '\\') ++i;
        if (i == start) continue;
        std::string_view comp = path.substr(start, i - start);
        if (comp == ".") continue;
        if (comp == "..") return std::nullopt;
        if (!out.empty()) out.push_back('/');
        out.append(comp);
    }
    return out;
}

const std::vector<std::string>* Vfs::listDir(const std::string& realDir) {
    auto it = dirCache_.find(realDir);
    if (it != dirCache_.end()) return &it->second;
    DIR* dir = opendir(realDir.c_str());
    if (!dir) return nullptr;
    std::vector<std::string> names;
    while (struct dirent* ent = readdir(dir)) {
        std::string name = ent->d_name;
        if (name == "." || name == "..") continue;
        names.push_back(std::move(name));
    }
    closedir(dir);
    auto [inserted, _] = dirCache_.emplace(realDir, std::move(names));
    return &inserted->second;
}

std::optional<std::string> Vfs::resolve(std::string_view virtualPath) {
    if (root_.empty()) return std::nullopt;
    auto norm = normalize(virtualPath);
    if (!norm) return std::nullopt;
    if (root_ == "/") {
        // Android's app sandbox cannot list '/', so an exact absolute path
        // (used only by the legacy intent-extra override) is checked directly.
        std::string direct = "/" + *norm;
        struct stat st {};
        if (stat(direct.c_str(), &st) == 0) return direct;
    }
    std::string current = root_;
    if (norm->empty()) return current;
    size_t pos = 0;
    while (pos <= norm->size()) {
        size_t slash = norm->find('/', pos);
        if (slash == std::string::npos) slash = norm->size();
        std::string comp = norm->substr(pos, slash - pos);
        pos = slash + 1;
        if (comp.empty()) continue;
        const auto* names = listDir(current);
        if (!names) return std::nullopt;
        const std::string target = lowerAscii(comp);
        const std::string* found = nullptr;
        for (const auto& name : *names) {
            if (name == comp) {
                found = &name;
                break;
            }
            if (!found && lowerAscii(name) == target) found = &name;
        }
        if (!found) return std::nullopt;
        current = joinPath(current, *found);
    }
    return current;
}

bool Vfs::exists(std::string_view virtualPath) {
    auto real = resolve(virtualPath);
    if (!real) return false;
    struct stat st {};
    return stat(real->c_str(), &st) == 0;
}

bool Vfs::readFile(std::string_view virtualPath, std::string& out, std::string* error) {
    auto real = resolve(virtualPath);
    if (!real) {
        if (error) *error = "not found: " + std::string(virtualPath);
        return false;
    }
    if (!isRegularFile(*real)) {
        if (error) *error = "not a file: " + std::string(virtualPath);
        return false;
    }
    std::ifstream in(*real, std::ios::binary);
    if (!in) {
        if (error) *error = "cannot open: " + std::string(virtualPath) + ": " + std::strerror(errno);
        return false;
    }
    std::string data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (in.bad()) {
        if (error) *error = "read failed: " + std::string(virtualPath);
        return false;
    }
    out = std::move(data);
    return true;
}

}  // namespace fldata
