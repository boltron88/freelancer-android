#pragma once

// Freelancer text and BINI binary INI reader.
//
// Dialect decisions (derived from read-only inspection of retail DATA/EXE
// text INIs; BINI binary INIs are explicitly rejected):
//   * Lines are LF or CRLF terminated. Leading/trailing spaces and tabs are
//     trimmed from section names, keys and values.
//   * A ';' starts a comment when it is the first character of a line or is
//     preceded by a space/tab. Text after it is ignored. An unspaced ';'
//     inside a value is data (e.g. "a;b").
//   * '[' ... ']' is a section header; trailing text after ']' is an error.
//   * "key = value" splits at the FIRST '='; later '=' characters are data.
//     Keys before any section, empty keys, and lines with no '=' are errors.
//   * Section and key lookup is ASCII case-insensitive; original spelling and
//     order are preserved. Repeated sections and repeated keys are preserved;
//     lookups address the first section with that name and all values of a key
//     in it (use sections() to iterate repeated sections).
//   * Malformed lines are skipped and recorded as diagnostics with their line
//     number. Parse errors never throw or abort.
//   * A file starting with the "BINI" magic is decoded as binary INI: version 1
//     header, sections of properties, 5-byte typed values (bool/int/float/
//     string), NUL-terminated dictionary. Malformed binary input yields
//     diagnostics; diagnostic.line is the 1-based byte offset.
//   * BINI entries keep their typed values in IniEntry::values and also expose
//     a comma-joined text form in IniEntry::value for the text accessors.

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace fldata {

enum class IniValueType { Boolean, Integer, Float, String };

struct IniValue {
    IniValueType type = IniValueType::String;
    bool boolean = false;
    std::int32_t integer = 0;
    float number = 0.0f;
    std::string text;
};

struct IniEntry {
    std::string key;
    std::string value;
    std::size_t line = 0;
    // Typed BINI values; empty for text INI entries.
    std::vector<IniValue> values;
};

struct IniSection {
    std::string name;
    std::size_t line = 0;
    std::vector<IniEntry> entries;
};

struct IniDiagnostic {
    std::size_t line = 0;
    std::string message;
};

class IniDocument {
public:
    // Parses text or BINI; malformed input produces diagnostics, never an exception.
    static IniDocument parse(std::string_view text);

    bool hasDiagnostics() const noexcept { return !diagnostics_.empty(); }
    const std::vector<IniSection>& sections() const noexcept { return sections_; }
    const std::vector<IniDiagnostic>& diagnostics() const noexcept { return diagnostics_; }

    // First section matching name (ASCII case-insensitive), or nullptr.
    const IniSection* findSection(std::string_view name) const noexcept;

    bool has(std::string_view section, std::string_view key) const noexcept;
    std::optional<std::string_view> getString(std::string_view section,
                                              std::string_view key) const noexcept;
    // All values for duplicate keys in the first matching section, in order.
    std::vector<std::string_view> getAll(std::string_view section,
                                         std::string_view key) const;

    std::optional<int> getInt(std::string_view section, std::string_view key) const noexcept;
    std::optional<float> getFloat(std::string_view section, std::string_view key) const noexcept;
    // Accepts true/false/1/0, ASCII case-insensitive.
    std::optional<bool> getBool(std::string_view section, std::string_view key) const noexcept;

    // Comma-separated value lists. A present but empty value yields an empty
    // list; an absent key yields nullopt. Items are trimmed; inner empty items
    // are preserved (for typed lists they make the whole result invalid).
    std::optional<std::vector<std::string_view>> getStringList(
        std::string_view section, std::string_view key) const;
    std::optional<std::vector<int>> getIntList(std::string_view section,
                                               std::string_view key) const;
    std::optional<std::vector<float>> getFloatList(std::string_view section,
                                                   std::string_view key) const;
    std::optional<std::vector<bool>> getBoolList(std::string_view section,
                                                 std::string_view key) const;

private:
    static IniDocument parseBini(std::string_view data);

    std::vector<IniSection> sections_;
    std::vector<IniDiagnostic> diagnostics_;
};

}  // namespace fldata
