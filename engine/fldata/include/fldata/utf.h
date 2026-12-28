#pragma once

// Freelancer UTF container reader.
//
// Format (implemented from the public treewyrm/freelancer UTF.md and
// Freelancer-Decomp ReadFile.dll notes recorded in THIRD_PARTY.md):
//   * Little-endian 56-byte header: "UTF " magic, version 0x101, tree/names/
//     data block offsets and sizes, entry size 44 (full) or 12 (compact), and
//     a 64-bit Windows FILETIME.
//   * Full entries hold next-sibling offset, name offset, attributes, child
//     offset or data offset, data sizes and three DOS timestamps. Tree offsets
//     are relative to the tree block, names to the dictionary block, and file
//     data offsets to the data block. A zero next-sibling offset terminates
//     a sibling chain. The root entry is at the start of the tree block; the
//     header field at +0x10 is ignored (it is nonzero in some retail files
//     and does not point to a valid root).
//   * Compact entries hold packed name+directory bit, contiguous sibling
//     records, child count or byte size, and no attributes/timestamps.
//   * Every offset and count is bounds-checked; cycles and repeated node
//     references are diagnosed. Parsing never throws or reads out of bounds.
//   * Names are stored verbatim; lookup is ASCII case-insensitive (stricmp).
//     Duplicate names are preserved and lookup returns the first match.
//   * The document owns a copy of the input bytes so leaf spans stay valid.

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace fldata {

struct UtfDiagnostic {
    std::size_t offset = 0;
    std::string message;
};

struct UtfLeafSpan {
    std::size_t offset = 0;  // absolute byte offset in UtfDocument::bytes()
    std::size_t size = 0;
};

struct UtfNode {
    std::string name;
    std::uint32_t fileAttributes = 0;
    std::uint32_t sharingAttributes = 0;
    std::uint32_t createTime = 0;
    std::uint32_t accessTime = 0;
    std::uint32_t modifyTime = 0;
    std::uint32_t dataOffset = 0;  // relative to the data block (files)
    std::uint32_t dataSizeAllocated = 0;
    std::uint32_t dataSizeUsed = 0;
    std::uint32_t dataSizeUncompressed = 0;
    bool isDirectory = false;
    std::vector<UtfNode> children;

    // First direct child with this name (ASCII case-insensitive), or nullptr.
    const UtfNode* findChild(std::string_view name) const noexcept;
};

class UtfDocument {
public:
    // Parses a UTF container; malformed/truncated input produces diagnostics,
    // never an exception or out-of-bounds read.
    static UtfDocument parse(std::string_view bytes);

    bool hasDiagnostics() const noexcept { return !diagnostics_.empty(); }
    const std::vector<UtfDiagnostic>& diagnostics() const noexcept { return diagnostics_; }
    bool hasRoot() const noexcept { return hasRoot_; }
    const UtfNode& root() const noexcept { return root_; }
    std::size_t nodeCount() const noexcept { return nodeCount_; }
    std::uint64_t filetime() const noexcept { return filetime_; }
    std::uint32_t dataBlockOffset() const noexcept { return dataOffset_; }
    const std::string& bytes() const noexcept { return bytes_; }

    // Leaf payload location and bytes; directories yield an empty span/view.
    UtfLeafSpan leafSpan(const UtfNode& node) const noexcept;
    std::string_view leafData(const UtfNode& node) const noexcept;

    // Path lookup from root; segments accept '/' and '\\'. Names are ASCII
    // case-insensitive; "." is skipped and ".." is not resolved (returns null).
    const UtfNode* find(std::string_view path) const noexcept;
    const UtfNode* findFrom(const UtfNode& start, std::string_view path) const noexcept;

private:
    std::string bytes_;
    UtfNode root_;
    bool hasRoot_ = false;
    std::size_t nodeCount_ = 0;
    std::uint64_t filetime_ = 0;
    std::uint32_t dataOffset_ = 0;
    std::vector<UtfDiagnostic> diagnostics_;
};

}  // namespace fldata
