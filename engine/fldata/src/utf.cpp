#include "fldata/utf.h"

#include <cstring>
#include <unordered_set>
#include <utility>

namespace fldata {
namespace {

std::uint32_t readU32(const std::string& data, std::size_t offset) {
    const auto* p = reinterpret_cast<const unsigned char*>(data.data() + offset);
    return static_cast<std::uint32_t>(p[0]) | (static_cast<std::uint32_t>(p[1]) << 8) |
           (static_cast<std::uint32_t>(p[2]) << 16) |
           (static_cast<std::uint32_t>(p[3]) << 24);
}

std::uint64_t readU64(const std::string& data, std::size_t offset) {
    return static_cast<std::uint64_t>(readU32(data, offset)) |
           (static_cast<std::uint64_t>(readU32(data, offset + 4)) << 32);
}

char lowerAscii(char c) {
    return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
}

bool iequals(std::string_view a, std::string_view b) {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (lowerAscii(a[i]) != lowerAscii(b[i])) return false;
    }
    return true;
}

bool isSeparator(char c) {
    return c == '/' || c == '\\';
}

}  // namespace

const UtfNode* UtfNode::findChild(std::string_view name) const noexcept {
    for (const UtfNode& child : children) {
        if (iequals(child.name, name)) return &child;
    }
    return nullptr;
}

UtfDocument UtfDocument::parse(std::string_view input) {
    UtfDocument doc;
    doc.bytes_.assign(input.data(), input.size());
    const std::string& bytes = doc.bytes_;
    const std::size_t fileSize = bytes.size();

    auto addDiag = [&](std::size_t offset, const char* message) {
        doc.diagnostics_.push_back({offset, message});
    };

    if (fileSize < 56) {
        addDiag(0, "UTF: truncated header");
        return doc;
    }
    const std::uint32_t signature = readU32(bytes, 0);
    const std::uint32_t version = readU32(bytes, 4);
    const std::uint32_t treeOffset = readU32(bytes, 8);
    const std::uint32_t treeSize = readU32(bytes, 12);
    const std::uint32_t entrySize = readU32(bytes, 20);
    const std::uint32_t namesOffset = readU32(bytes, 24);
    const std::uint32_t namesAllocated = readU32(bytes, 28);
    const std::uint32_t namesUsed = readU32(bytes, 32);
    const std::uint32_t dataOffset = readU32(bytes, 36);

    auto inFile = [&](std::uint64_t offset, std::uint64_t length) {
        return offset <= fileSize && length <= static_cast<std::uint64_t>(fileSize) - offset;
    };

    if (signature != 0x20465455u) addDiag(0, "UTF: bad magic");
    if (version != 0x101u) addDiag(4, "UTF: unsupported version");
    if (entrySize != 44u && entrySize != 12u) addDiag(20, "UTF: unsupported entry size");
    if (!inFile(treeOffset, treeSize)) addDiag(8, "UTF: tree block out of bounds");
    if (!inFile(namesOffset, namesAllocated)) addDiag(24, "UTF: name block out of bounds");
    if (namesUsed > namesAllocated) addDiag(32, "UTF: name used size exceeds allocated size");
    if (treeSize < entrySize) addDiag(12, "UTF: root entry out of bounds");
    if (dataOffset > fileSize) addDiag(36, "UTF: data block out of bounds");
    if (!doc.diagnostics_.empty()) return doc;

    doc.filetime_ = readU64(bytes, 48);
    doc.dataOffset_ = dataOffset;

    struct EntryRead {
        bool parsed = false;
        bool ok = false;
        UtfNode node;
        std::uint32_t next = 0;
        std::uint32_t child = 0;
        std::uint64_t childCount = 0;
    };

    auto resolveName = [&](std::uint32_t nameOffset, std::size_t entryAbs,
                           std::string& out) -> bool {
        if (nameOffset >= namesUsed) {
            addDiag(entryAbs, "UTF: entry name offset out of bounds");
            return false;
        }
        const std::size_t start = static_cast<std::size_t>(namesOffset) + nameOffset;
        const std::size_t end = static_cast<std::size_t>(namesOffset) + namesUsed;
        const void* nul = std::memchr(bytes.data() + start, 0, end - start);
        if (nul == nullptr) {
            addDiag(entryAbs, "UTF: entry name is not NUL-terminated");
            return false;
        }
        const auto* endPtr = static_cast<const char*>(nul);
        out.assign(bytes.data() + start, static_cast<std::size_t>(endPtr - (bytes.data() + start)));
        return true;
    };

    auto readEntry = [&](std::uint32_t relOffset) -> EntryRead {
        EntryRead result;
        const std::size_t entryAbs = static_cast<std::size_t>(treeOffset) + relOffset;
        if (relOffset > treeSize || entrySize > treeSize - relOffset) {
            addDiag(entryAbs, "UTF: tree entry out of bounds");
            return result;
        }
        result.parsed = true;

        if (entrySize == 44u) {
            const std::size_t base = entryAbs;
            const std::uint32_t next = readU32(bytes, base);
            const std::uint32_t nameOff = readU32(bytes, base + 4);
            const std::uint32_t attributes = readU32(bytes, base + 8);
            const std::uint32_t sharing = readU32(bytes, base + 12);
            const std::uint32_t childOrData = readU32(bytes, base + 16);
            const std::uint32_t sizeAllocated = readU32(bytes, base + 20);
            const std::uint32_t sizeUsed = readU32(bytes, base + 24);
            const std::uint32_t sizeUncompressed = readU32(bytes, base + 28);
            const std::uint32_t createTime = readU32(bytes, base + 32);
            const std::uint32_t accessTime = readU32(bytes, base + 36);
            const std::uint32_t modifyTime = readU32(bytes, base + 40);

            result.next = next;
            result.child = childOrData;
            result.node.fileAttributes = attributes;
            result.node.sharingAttributes = sharing;
            result.node.createTime = createTime;
            result.node.accessTime = accessTime;
            result.node.modifyTime = modifyTime;
            result.node.dataSizeAllocated = sizeAllocated;
            result.node.dataSizeUsed = sizeUsed;
            result.node.dataSizeUncompressed = sizeUncompressed;
            result.node.isDirectory = (attributes & 0x10u) != 0;
            bool ok = resolveName(nameOff, entryAbs, result.node.name);
            if (!result.node.isDirectory) {
                result.node.dataOffset = childOrData;
                const std::uint64_t dataStart =
                    static_cast<std::uint64_t>(dataOffset) + childOrData;
                if (!inFile(dataStart, sizeUsed)) {
                    addDiag(entryAbs, "UTF: file data span out of bounds");
                    ok = false;
                } else if (!inFile(dataStart, sizeAllocated)) {
                    addDiag(entryAbs, "UTF: file allocated span out of bounds");
                    ok = false;
                }
            }
            result.ok = ok;
            return result;
        }

        // Compact 0x0C entry: nameField, child/data offset, count/size.
        const std::size_t base = entryAbs;
        const std::uint32_t nameField = readU32(bytes, base);
        const std::uint32_t childOrData = readU32(bytes, base + 4);
        const std::uint32_t size = readU32(bytes, base + 8);
        result.next = relOffset + entrySize;
        result.child = childOrData;
        result.node.isDirectory = (nameField & 0x80000000u) != 0;
        if (result.node.isDirectory) result.node.fileAttributes = 0x10u;
        const std::uint32_t nameBase = nameField & 0x7fffffffu;
        bool ok = false;
        if (nameBase > 0xffffffffu - 4u) {
            addDiag(entryAbs, "UTF: compact name offset overflow");
        } else {
            ok = resolveName(nameBase + 4u, entryAbs, result.node.name);
        }
        if (result.node.isDirectory) {
            result.childCount = size;
            if (childOrData != 0 && size != 0) {
                const std::uint64_t end = static_cast<std::uint64_t>(childOrData) +
                                          static_cast<std::uint64_t>(size) * entrySize;
                if (end > treeSize) {
                    addDiag(entryAbs, "UTF: compact child list out of bounds");
                    ok = false;
                }
            }
        } else {
            result.node.dataOffset = childOrData;
            result.node.dataSizeAllocated = size;
            result.node.dataSizeUsed = size;
            result.node.dataSizeUncompressed = size;
            const std::uint64_t dataStart = static_cast<std::uint64_t>(dataOffset) + childOrData;
            if (!inFile(dataStart, size)) {
                addDiag(entryAbs, "UTF: file data span out of bounds");
                ok = false;
            }
        }
        result.ok = ok;
        return result;
    };

    std::unordered_set<std::uint32_t> visited;
    visited.reserve(static_cast<std::size_t>(treeSize) / entrySize + 1);
    visited.insert(0);
    EntryRead rootRead = readEntry(0);
    if (!rootRead.ok) return doc;
    doc.root_ = std::move(rootRead.node);
    doc.hasRoot_ = true;
    doc.nodeCount_ = 1;

    struct Frame {
        UtfNode* parent;
        std::uint32_t offset;
        std::uint64_t remaining;  // compact child count; unused for linked lists
    };
    std::vector<Frame> stack;

    auto pushChildren = [&](UtfNode* parent, const EntryRead& parentRead) {
        if (!parent->isDirectory) return;
        if (parentRead.child == 0) return;
        if (entrySize == 44u) {
            stack.push_back({parent, parentRead.child, 0});
        } else if (parentRead.childCount != 0) {
            stack.push_back({parent, parentRead.child, parentRead.childCount});
        }
    };

    pushChildren(&doc.root_, rootRead);
    while (!stack.empty()) {
        Frame& frame = stack.back();
        if (entrySize == 44u) {
            if (frame.offset == 0) {
                stack.pop_back();
                continue;
            }
        } else if (frame.remaining == 0) {
            stack.pop_back();
            continue;
        }

        const std::uint32_t offset = frame.offset;
        if (!visited.insert(offset).second) {
            addDiag(static_cast<std::size_t>(treeOffset) + offset,
                    "UTF: tree cycle or repeated node reference");
            stack.pop_back();
            continue;
        }
        EntryRead read = readEntry(offset);
        if (!read.parsed) {
            stack.pop_back();
            continue;
        }
        if (entrySize == 44u) {
            frame.offset = read.next;
        } else {
            frame.offset = offset + entrySize;
            --frame.remaining;
        }

        UtfNode* added = nullptr;
        if (read.ok) {
            added = &frame.parent->children.emplace_back(std::move(read.node));
            ++doc.nodeCount_;
        }
        if (added != nullptr) pushChildren(added, read);
    }

    return doc;
}

UtfLeafSpan UtfDocument::leafSpan(const UtfNode& node) const noexcept {
    if (node.isDirectory) return {};
    return {static_cast<std::size_t>(dataOffset_) + node.dataOffset, node.dataSizeUsed};
}

std::string_view UtfDocument::leafData(const UtfNode& node) const noexcept {
    if (node.isDirectory) return {};
    const UtfLeafSpan span = leafSpan(node);
    if (span.offset > bytes_.size() || span.size > bytes_.size() - span.offset) return {};
    return std::string_view(bytes_.data() + span.offset, span.size);
}

const UtfNode* UtfDocument::find(std::string_view path) const noexcept {
    if (!hasRoot_) return nullptr;
    return findFrom(root_, path);
}

const UtfNode* UtfDocument::findFrom(const UtfNode& start, std::string_view path) const noexcept {
    const UtfNode* current = &start;
    std::size_t i = 0;
    while (i < path.size()) {
        while (i < path.size() && isSeparator(path[i])) ++i;
        if (i >= path.size()) break;
        const std::size_t begin = i;
        while (i < path.size() && !isSeparator(path[i])) ++i;
        const std::string_view segment = path.substr(begin, i - begin);
        if (segment == ".") continue;
        if (segment == "..") return nullptr;
        current = current->findChild(segment);
        if (current == nullptr) return nullptr;
    }
    return current;
}

}  // namespace fldata
