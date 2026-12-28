#include "fldata/vfs.h"

#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <string>

namespace {

int failures = 0;

void check(bool cond, const char* what) {
    if (!cond) {
        std::cerr << "FAIL: " << what << "\n";
        ++failures;
    }
}

void makeDirs(const std::string& path) {
    for (size_t pos = 1; pos <= path.size(); ++pos) {
        if (pos == path.size() || path[pos] == '/') {
            std::string part = path.substr(0, pos);
            if (!part.empty()) mkdir(part.c_str(), 0755);
        }
    }
}

void writeFile(const std::string& path, const std::string& data) {
    std::ofstream out(path, std::ios::binary);
    out.write(data.data(), static_cast<std::streamsize>(data.size()));
}

void removeTree(const std::string& path) {
    struct stat st {};
    if (lstat(path.c_str(), &st) != 0) return;
    if (S_ISDIR(st.st_mode)) {
        if (DIR* d = opendir(path.c_str())) {
            while (struct dirent* e = readdir(d)) {
                std::string name = e->d_name;
                if (name == "." || name == "..") continue;
                removeTree(path + "/" + name);
            }
            closedir(d);
        }
        rmdir(path.c_str());
    } else {
        unlink(path.c_str());
    }
}

}  // namespace

int main() {
    const char* tmpdir = std::getenv("TMPDIR");
    std::string root = std::string(tmpdir && *tmpdir ? tmpdir : "/tmp") + "/flvfs_test_XXXXXX";
    char* tmp = mkdtemp(root.data());
    if (!tmp) {
        std::cerr << "mkdtemp failed\n";
        return 1;
    }
    root = tmp;
    std::string shipDir = root + "/Data/SHIPS/Border_World/BW_Fighter";
    makeDirs(shipDir);
    writeFile(shipDir + "/BW_Fighter.CMP", "model-bytes");
    writeFile(root + "/Data/initialworld.ini", "[World]\nkey = value\n");

    {
        fldata::Vfs vfs;
        check(!vfs.setRoot(root + "/does-not-exist"), "missing root rejected");
        check(vfs.setRoot(root), "root accepted");
        check(vfs.resolve("..") == std::nullopt, "bare traversal rejected");
        check(vfs.resolve("DATA/../../etc/passwd") == std::nullopt, "embedded traversal rejected");
        check(vfs.resolve(std::string("DATA\0X", 6)) == std::nullopt, "NUL rejected");

        auto normalized = fldata::Vfs::normalize("DATA\\\\SHIPS//./Border_World\\BW_Fighter/");
        check(normalized && *normalized == "DATA/SHIPS/Border_World/BW_Fighter", "normalize separators/dots");

        auto resolved = vfs.resolve("data\\ships\\border_world\\bw_fighter\\bw_fighter.cmp");
        check(resolved.has_value(), "case-insensitive backslash resolve");
        if (resolved) check(*resolved == shipDir + "/BW_Fighter.CMP", "resolved actual spelling");

        std::string data;
        std::string err;
        check(vfs.readFile("DATA/ShIpS/BORDER_WORLD/BW_FIGHTER/bw_fighter.cmp", data, &err),
              "case-insensitive read");
        check(data == "model-bytes", "read content exact");
        check(vfs.exists("data/initialworld.ini"), "exists case-insensitive");
        check(!vfs.exists("DATA/missing.ini"), "missing file absent");
        check(!vfs.readFile("DATA/missing.ini", data, &err), "missing read fails");
        check(!err.empty(), "missing read sets error");
        check(!vfs.readFile("DATA", data, &err), "directory read fails");
    }

    {
        fldata::Vfs rootFs;
        check(rootFs.setRoot("/"), "filesystem root accepted");
        auto normalized = fldata::Vfs::normalize(root + "/Data/initialworld.ini");
        check(normalized.has_value(), "absolute path normalizes root-relative");
        std::string data;
        std::string rootErr;
        bool ok = rootFs.readFile(root + "/Data/initialworld.ini", data, &rootErr);
        if (!ok) std::cerr << "root read error: " << rootErr << "\n";
        check(ok, "absolute override readable via Vfs");
        check(data == "[World]\nkey = value\n", "absolute override content");
    }

    removeTree(root);
    if (failures) {
        std::cerr << failures << " failure(s)\n";
        return 1;
    }
    std::cout << "vfs_test passed\n";
    return 0;
}
