#include "fldata/utf.h"

#include <cstdint>
#include <iostream>
#include <string>
#include <string_view>
#include <vector>

namespace {

int failures = 0;

#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            std::cerr << __FILE__ << ":" << __LINE__ << ": CHECK failed: " \
                      << #cond << "\n";                                      \
            ++failures;                                                      \
        }                                                                    \
    } while (false)

void appendU32(std::string& out, std::uint32_t value) {
    out.push_back(static_cast<char>(value & 0xffu));
    out.push_back(static_cast<char>((value >> 8) & 0xffu));
    out.push_back(static_cast<char>((value >> 16) & 0xffu));
    out.push_back(static_cast<char>((value >> 24) & 0xffu));
}

void appendU64(std::string& out, std::uint64_t value) {
    appendU32(out, static_cast<std::uint32_t>(value & 0xffffffffu));
    appendU32(out, static_cast<std::uint32_t>(value >> 32));
}

void patchU32(std::string& out, std::size_t offset, std::uint32_t value) {
    out[offset] = static_cast<char>(value & 0xffu);
    out[offset + 1] = static_cast<char>((value >> 8) & 0xffu);
    out[offset + 2] = static_cast<char>((value >> 16) & 0xffu);
    out[offset + 3] = static_cast<char>((value >> 24) & 0xffu);
}

struct FullEntry {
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

struct FullBuilder {
    std::vector<FullEntry> entries;
    std::string names;
    std::string data;
    std::uint64_t filetime = 0;

    std::uint32_t addName(std::string_view text) {
        const std::uint32_t offset = static_cast<std::uint32_t>(names.size());
        names.append(text);
        names.push_back('\0');
        return offset;
    }

    std::uint32_t addData(std::string_view payload) {
        const std::uint32_t offset = static_cast<std::uint32_t>(data.size());
        data.append(payload);
        return offset;
    }

    std::size_t addEntry(const FullEntry& entry) {
        entries.push_back(entry);
        return entries.size() - 1;
    }

    std::uint32_t treeOffset() const { return 56; }
    std::uint32_t namesOffset() const {
        return treeOffset() + static_cast<std::uint32_t>(entries.size() * 44);
    }

    std::string build() const {
        const std::uint32_t treeOff = treeOffset();
        const std::uint32_t treeSize = static_cast<std::uint32_t>(entries.size() * 44);
        const std::uint32_t namesOff = treeOff + treeSize;
        const std::uint32_t namesSize = static_cast<std::uint32_t>(names.size());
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
        appendU64(out, filetime);
        for (const FullEntry& e : entries) {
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
        out += names;
        out += data;
        return out;
    }
};

struct CompactEntry {
    std::uint32_t nameField = 0;  // directory bit | (name offset - 4)
    std::uint32_t child = 0;
    std::uint32_t size = 0;
};

struct CompactBuilder {
    std::vector<CompactEntry> entries;
    std::string names = std::string(4, '\0');
    std::string data;

    std::uint32_t addName(std::string_view text) {
        const std::uint32_t offset = static_cast<std::uint32_t>(names.size());
        names.append(text);
        names.push_back('\0');
        return offset;
    }

    std::uint32_t addData(std::string_view payload) {
        const std::uint32_t offset = static_cast<std::uint32_t>(data.size());
        data.append(payload);
        return offset;
    }

    static std::uint32_t field(std::uint32_t nameOffset, bool directory) {
        return (directory ? 0x80000000u : 0u) | (nameOffset - 4u);
    }

    std::size_t addEntry(const CompactEntry& entry) {
        entries.push_back(entry);
        return entries.size() - 1;
    }

    std::string build() const {
        const std::uint32_t treeOff = 56;
        const std::uint32_t treeSize = static_cast<std::uint32_t>(entries.size() * 12);
        const std::uint32_t namesOff = treeOff + treeSize;
        const std::uint32_t namesSize = static_cast<std::uint32_t>(names.size());
        const std::uint32_t dataOff = namesOff + namesSize;
        std::string out;
        appendU32(out, 0x20465455u);
        appendU32(out, 0x101u);
        appendU32(out, treeOff);
        appendU32(out, treeSize);
        appendU32(out, 0);
        appendU32(out, 12);
        appendU32(out, namesOff);
        appendU32(out, namesSize);
        appendU32(out, namesSize);
        appendU32(out, dataOff);
        appendU32(out, 0);
        appendU32(out, 0);
        appendU64(out, 0x0123456789abcdefull);
        for (const CompactEntry& e : entries) {
            appendU32(out, e.nameField);
            appendU32(out, e.child);
            appendU32(out, e.size);
        }
        out += names;
        out += data;
        return out;
    }
};

FullBuilder makeSampleFull() {
    FullBuilder b;
    b.filetime = 0x0123456789abcdefull;
    const std::uint32_t rootName = b.addName("Root");
    const std::uint32_t subName = b.addName("SubDir");
    const std::uint32_t betaName = b.addName("beta.dat");
    const std::uint32_t childName = b.addName("child.txt");
    const std::uint32_t alphaName = b.addName("Alpha.TXT");
    const std::uint32_t dupName = b.addName("beta.dat");
    const std::uint32_t childData = b.addData("0123456789");
    const std::uint32_t betaData = b.addData("BETADATA!!");
    const std::uint32_t alphaData = b.addData("dup");

    // Entry 0: root directory at tree start.
    FullEntry root;
    root.name = rootName;
    root.flags = 0x10;
    root.child = 44;
    root.alloc = 999;  // ignored on directories
    root.createTime = 10;
    root.accessTime = 20;
    root.modifyTime = 30;
    b.addEntry(root);
    // Entry 1: SubDir, sibling beta.dat.
    FullEntry sub;
    sub.next = 2 * 44;
    sub.name = subName;
    sub.flags = 0x10;
    sub.child = 3 * 44;
    b.addEntry(sub);
    // Entry 2: beta.dat.
    FullEntry beta;
    beta.next = 5 * 44;
    beta.name = betaName;
    beta.flags = 0x80;
    beta.sharing = 7;
    beta.child = betaData;
    beta.alloc = 16;
    beta.used = 10;
    beta.unc = 10;
    beta.createTime = 101;
    beta.accessTime = 102;
    beta.modifyTime = 103;
    b.addEntry(beta);
    // Entry 3: child.txt under SubDir.
    FullEntry child;
    child.next = 4 * 44;
    child.name = childName;
    child.flags = 0x80;
    child.child = childData;
    child.alloc = 16;
    child.used = 10;
    child.unc = 10;
    b.addEntry(child);
    // Entry 4: Alpha.TXT under SubDir.
    FullEntry alpha;
    alpha.name = alphaName;
    alpha.flags = 0x80;
    alpha.child = alphaData;
    alpha.alloc = 4;
    alpha.used = 3;
    alpha.unc = 3;
    b.addEntry(alpha);
    // Entry 5: duplicate beta.dat under root.
    FullEntry dup;
    dup.name = dupName;
    dup.flags = 0x80;
    dup.child = betaData;
    dup.alloc = 16;
    dup.used = 1;
    dup.unc = 1;
    b.addEntry(dup);
    b.data.append(3, '\0');  // room for the synthetic allocated sizes above
    return b;
}

void testFullTree() {
    FullBuilder b = makeSampleFull();
    const std::string bytes = b.build();
    const fldata::UtfDocument doc = fldata::UtfDocument::parse(bytes);
    CHECK(!doc.hasDiagnostics());
    CHECK(doc.hasRoot());
    CHECK(doc.nodeCount() == 6);
    CHECK(doc.filetime() == 0x0123456789abcdefull);
    CHECK(doc.root().name == "Root");
    CHECK(doc.root().isDirectory);
    CHECK(doc.root().fileAttributes == 0x10);
    CHECK(doc.root().createTime == 10);
    CHECK(doc.root().accessTime == 20);
    CHECK(doc.root().modifyTime == 30);
    CHECK(doc.leafSpan(doc.root()).size == 0);
    CHECK(doc.leafData(doc.root()).empty());

    const fldata::UtfNode* sub = doc.find("subdir");
    CHECK(sub != nullptr);
    if (sub == nullptr) return;
    CHECK(sub->name == "SubDir");
    CHECK(sub->children.size() == 2);
    const fldata::UtfNode* child = doc.find("\\SUBDIR\\Child.TXT");
    CHECK(child != nullptr);
    if (child != nullptr) {
        CHECK(child->name == "child.txt");
        CHECK(child->sharingAttributes == 0);
    }
    CHECK(child != nullptr && doc.leafData(*child) == "0123456789");
    const fldata::UtfLeafSpan span = child ? doc.leafSpan(*child) : fldata::UtfLeafSpan{};
    CHECK(span.offset + span.size <= doc.bytes().size());
    CHECK(doc.bytes().substr(span.offset, span.size) == "0123456789");
    CHECK(doc.leafData(*sub).empty());
    CHECK(doc.leafSpan(*sub).size == 0);

    const fldata::UtfNode* alpha = doc.find("subdir/./alpha.txt");
    CHECK(alpha != nullptr && doc.leafData(*alpha) == "dup");
    CHECK(doc.find("")->name == "Root");
    CHECK(doc.find("..") == nullptr);
    CHECK(doc.find("subdir/..") == nullptr);
    CHECK(doc.find("nope") == nullptr);

    const fldata::UtfNode* beta = doc.find("BETA.DAT");
    CHECK(beta != nullptr);
    if (beta != nullptr) {
        CHECK(beta->sharingAttributes == 7);
        CHECK(beta->fileAttributes == 0x80);
        CHECK(beta->dataSizeAllocated == 16);
        CHECK(beta->dataSizeUsed == 10);
        CHECK(beta->dataSizeUncompressed == 10);
        CHECK(beta->createTime == 101);
        CHECK(beta->accessTime == 102);
        CHECK(beta->modifyTime == 103);
        CHECK(doc.leafData(*beta) == "BETADATA!!");
    }
    CHECK(doc.root().children.size() == 3);
    CHECK(doc.root().findChild("beta.dat") == &doc.root().children[1]);
    CHECK(doc.root().findChild("missing") == nullptr);

    // The +0x10 header field is ignored even when nonzero (retail behavior).
    std::string patched = bytes;
    patchU32(patched, 16, 232);
    const fldata::UtfDocument doc2 = fldata::UtfDocument::parse(patched);
    CHECK(!doc2.hasDiagnostics());
    CHECK(doc2.nodeCount() == 6);
}

void testEmptyTree() {
    FullBuilder b;
    FullEntry root;
    root.name = b.addName("Root");
    root.flags = 0x10;
    b.addEntry(root);
    const std::string bytes = b.build();
    const fldata::UtfDocument doc = fldata::UtfDocument::parse(bytes);
    CHECK(!doc.hasDiagnostics());
    CHECK(doc.hasRoot());
    CHECK(doc.nodeCount() == 1);
    CHECK(doc.root().isDirectory);
    CHECK(doc.root().children.empty());
    CHECK(doc.find("anything") == nullptr);
    CHECK(doc.leafData(doc.root()).empty());
}

void testCompactTree() {
    CompactBuilder b;
    const std::uint32_t rootName = b.addName("R");
    const std::uint32_t aName = b.addName("a.txt");
    const std::uint32_t dirName = b.addName("Dir");
    const std::uint32_t bName = b.addName("b.dat");
    const std::uint32_t cName = b.addName("c.txt");
    const std::uint32_t dName = b.addName("d.txt");
    const std::uint32_t aOff = b.addData("AAAAA");
    const std::uint32_t bOff = b.addData("BB");
    const std::uint32_t cOff = b.addData("CCC");
    const std::uint32_t dOff = b.addData("DDDD");
    // Entries: 0 root, 1 a.txt, 2 Dir, 3 b.dat, 4 c.txt, 5 d.txt.
    b.addEntry({CompactBuilder::field(rootName, true), 12, 3});
    b.addEntry({CompactBuilder::field(aName, false), aOff, 5});
    b.addEntry({CompactBuilder::field(dirName, true), 4 * 12, 2});
    b.addEntry({CompactBuilder::field(bName, false), bOff, 2});
    b.addEntry({CompactBuilder::field(cName, false), cOff, 3});
    b.addEntry({CompactBuilder::field(dName, false), dOff, 4});
    const std::string bytes = b.build();
    const fldata::UtfDocument doc = fldata::UtfDocument::parse(bytes);
    CHECK(!doc.hasDiagnostics());
    CHECK(doc.hasRoot());
    CHECK(doc.nodeCount() == 6);
    CHECK(doc.root().name == "R");
    CHECK(doc.root().isDirectory);
    CHECK(doc.root().children.size() == 3);
    const fldata::UtfNode* dir = doc.find("dir");
    CHECK(dir != nullptr && dir->isDirectory && dir->children.size() == 2);
    CHECK(dir != nullptr && dir->fileAttributes == 0x10);
    const fldata::UtfNode* a = doc.find("A.TXT");
    CHECK(a != nullptr && doc.leafData(*a) == "AAAAA");
    const fldata::UtfNode* c = dir ? dir->findChild("C.TXT") : nullptr;
    CHECK(c != nullptr && doc.leafData(*c) == "CCC");
    CHECK(c != nullptr && c->createTime == 0 && c->modifyTime == 0);
    const fldata::UtfNode* d = dir ? dir->findChild("d.txt") : nullptr;
    CHECK(d != nullptr && doc.leafData(*d) == "DDDD");
    const fldata::UtfNode* bb = doc.find("b.dat");
    CHECK(bb != nullptr && doc.leafData(*bb) == "BB");
    CHECK(bb != nullptr && bb->dataSizeUsed == 2);
}

void testMalformedInput() {
    auto checkBad = [](const std::string& bytes, const char* label) {
        const fldata::UtfDocument doc = fldata::UtfDocument::parse(bytes);
        if (!doc.hasDiagnostics()) {
            std::cerr << "expected diagnostics for " << label << "\n";
            ++failures;
        }
    };

    checkBad("", "empty");
    checkBad(std::string(55, '\0'), "short header");

    const FullBuilder sampleBuilder = makeSampleFull();
    const std::string good = sampleBuilder.build();
    const std::size_t treeOff = sampleBuilder.treeOffset();

    std::string s = good;
    patchU32(s, 0, 0x12345678u);
    checkBad(s, "bad magic");

    s = good;
    patchU32(s, 4, 0x100u);
    checkBad(s, "bad version");

    s = good;
    patchU32(s, 20, 16u);
    checkBad(s, "bad entry size");

    s = good;
    patchU32(s, 8, 0x7fffffffu);
    checkBad(s, "tree out of bounds");

    s = good;
    patchU32(s, 24, 0x7fffffffu);
    checkBad(s, "names out of bounds");

    s = good;
    patchU32(s, 32, 0x7fffffffu);
    checkBad(s, "names used > allocated");

    s = good;
    patchU32(s, 36, 0x7fffffffu);
    checkBad(s, "data out of bounds");

    s = good;
    patchU32(s, 12, 0u);
    checkBad(s, "root out of bounds");

    s = good;
    patchU32(s, treeOff + 4, 0xffffff00u);
    checkBad(s, "name offset out of bounds");

    s = good;
    patchU32(s, treeOff + 44, 44u);  // entry 1's next sibling points to itself
    checkBad(s, "sibling cycle");

    s = good;
    patchU32(s, treeOff + 44, 2 * 44u);
    patchU32(s, treeOff + 88, 44u);  // entry 1 -> 2 -> 1
    checkBad(s, "sibling repeated reference");

    s = good;
    patchU32(s, treeOff + 44, 0xfffff000u);
    checkBad(s, "sibling out of bounds");

    s = good;
    patchU32(s, treeOff + 2 * 44 + 16, 0x7fffffffu);
    checkBad(s, "file data offset out of bounds");

    s = good;
    patchU32(s, treeOff + 2 * 44 + 24, 0x7fffffffu);
    checkBad(s, "file data size out of bounds");

    s = good;
    patchU32(s, treeOff + 2 * 44 + 20, 0x7fffffffu);
    checkBad(s, "file allocated size out of bounds");

    s = good;
    patchU32(s, 12, 44u + 22u);  // entry 1 starts at 44 but needs 44 bytes
    checkBad(s, "truncated node table");

    // Directory child pointer out of bounds.
    s = good;
    patchU32(s, treeOff + 44 + 16, 0xfffff000u);
    checkBad(s, "directory child out of bounds");

    // Name without a terminating NUL inside namesSizeUsed.
    FullBuilder tiny;
    const std::uint32_t tinyName = tiny.addName("X");
    FullEntry tinyRoot;
    tinyRoot.name = tinyName;
    tinyRoot.flags = 0x10;
    tiny.addEntry(tinyRoot);
    std::string noNul = tiny.build();
    noNul[tiny.namesOffset() + 1] = 'Y';  // rewrite the only NUL as a normal byte
    checkBad(noNul, "name not NUL-terminated");

    // Compact malformed cases.
    CompactBuilder cb;
    const std::uint32_t rName = cb.addName("R");
    const std::uint32_t fName = cb.addName("F");
    cb.addEntry({CompactBuilder::field(rName, true), 12, 2});
    cb.addEntry({CompactBuilder::field(fName, false), 0, 1});
    cb.addEntry({CompactBuilder::field(fName, false), 0, 1});
    const std::string compactGood = cb.build();
    std::string cs = compactGood;
    patchU32(cs, 56 + 4, 0xfffff000u);  // root child offset out of tree
    checkBad(cs, "compact child list out of bounds");
    cs = compactGood;
    patchU32(cs, 56 + 8, 0xffffffffu);  // root child count too large
    checkBad(cs, "compact child count out of bounds");
}

void testDeepAndWideTrees() {
    // Deep chain of directories exercises iterative traversal (no call stack).
    FullBuilder deep;
    const std::uint32_t name = deep.addName("D");
    // Entry 0 root, entries 1..2000 directories; last has no child.
    FullEntry root;
    root.name = name;
    root.flags = 0x10;
    root.child = 44;
    deep.addEntry(root);
    for (int i = 1; i <= 2000; ++i) {
        FullEntry e;
        e.name = name;
        e.flags = 0x10;
        if (i < 2000) e.child = static_cast<std::uint32_t>((i + 1) * 44);
        deep.addEntry(e);
    }
    const fldata::UtfDocument deepDoc = fldata::UtfDocument::parse(deep.build());
    CHECK(!deepDoc.hasDiagnostics());
    CHECK(deepDoc.nodeCount() == 2001);
    const fldata::UtfNode* cur = &deepDoc.root();
    for (int i = 0; i < 2000; ++i) {
        CHECK(cur != nullptr && cur->children.size() == 1);
        if (cur == nullptr || cur->children.empty()) break;
        cur = &cur->children[0];
    }
    CHECK(cur != nullptr && cur->children.empty());

    // Wide sibling list checks linear traversal and lookup.
    FullBuilder wide;
    const std::uint32_t fileName = wide.addName("f");
    FullEntry wideRoot;
    wideRoot.name = fileName;
    wideRoot.flags = 0x10;
    wideRoot.child = 44;
    wide.addEntry(wideRoot);
    for (int i = 1; i <= 3000; ++i) {
        FullEntry e;
        e.name = fileName;
        e.flags = 0x80;
        if (i < 3000) e.next = static_cast<std::uint32_t>((i + 1) * 44);
        wide.addEntry(e);
    }
    const fldata::UtfDocument wideDoc = fldata::UtfDocument::parse(wide.build());
    CHECK(!wideDoc.hasDiagnostics());
    CHECK(wideDoc.nodeCount() == 3001);
    CHECK(wideDoc.root().children.size() == 3000);
}

}  // namespace

int main() {
    testFullTree();
    testEmptyTree();
    testCompactTree();
    testMalformedInput();
    testDeepAndWideTrees();
    if (failures != 0) {
        std::cerr << failures << " check(s) failed\n";
        return 1;
    }
    std::cout << "all UTF parser tests passed\n";
    return 0;
}
