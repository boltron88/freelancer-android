#include "fldata/ini.h"

#include <cerrno>
#include <climits>
#include <cmath>
#include <cstdlib>

namespace fldata {
namespace {

bool isSpace(char c) {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\f' || c == '\v';
}

char lowerAscii(char c) {
    return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
}

std::string_view trim(std::string_view s) {
    while (!s.empty() && isSpace(s.front())) s.remove_prefix(1);
    while (!s.empty() && isSpace(s.back())) s.remove_suffix(1);
    return s;
}

bool iequals(std::string_view a, std::string_view b) {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (lowerAscii(a[i]) != lowerAscii(b[i])) return false;
    }
    return true;
}

// Comment starts at a leading ';' or a ';' preceded by space/tab. An unspaced
// ';' inside a value is data; retail inline comments always have whitespace.
std::string_view stripComment(std::string_view line) {
    for (std::size_t i = 0; i < line.size(); ++i) {
        if (line[i] == ';' && (i == 0 || line[i - 1] == ' ' || line[i - 1] == '\t')) {
            return line.substr(0, i);
        }
    }
    return line;
}

const IniEntry* findFirstEntry(const IniSection& section, std::string_view key) {
    for (const IniEntry& entry : section.entries) {
        if (iequals(entry.key, key)) return &entry;
    }
    return nullptr;
}

bool parseFloatValue(std::string_view text, float& out) {
    if (text.empty()) return false;
    const std::string copy(text);
    errno = 0;
    char* end = nullptr;
    const float value = std::strtof(copy.c_str(), &end);
    if (end != copy.c_str() + copy.size() || errno == ERANGE || !std::isfinite(value)) {
        return false;
    }
    out = value;
    return true;
}

bool parseBoolValue(std::string_view text, bool& out) {
    if (iequals(text, "true") || text == "1") {
        out = true;
        return true;
    }
    if (iequals(text, "false") || text == "0") {
        out = false;
        return true;
    }
    return false;
}

template <typename T, typename Parser>
std::optional<std::vector<T>> parseList(std::string_view section, std::string_view key,
                                        const IniDocument& doc, Parser parser) {
    const std::optional<std::vector<std::string_view>> items = doc.getStringList(section, key);
    if (!items) return std::nullopt;
    std::vector<T> values;
    values.reserve(items->size());
    for (std::string_view item : *items) {
        T value{};
        if (!parser(item, value)) return std::nullopt;
        values.push_back(value);
    }
    return values;
}

}  // namespace

IniDocument IniDocument::parse(std::string_view text) {
    IniDocument doc;
    const auto addDiag = [&doc](std::size_t line, const char* message) {
        doc.diagnostics_.push_back(IniDiagnostic{line, message});
    };

    if (text.size() >= 4 && text.substr(0, 4) == "BINI") {
        addDiag(1, "binary BINI file; only text INI is supported");
        return doc;
    }

    IniSection* current = nullptr;
    std::size_t lineNumber = 1;
    std::size_t start = 0;
    while (start < text.size()) {
        std::size_t end = text.find('\n', start);
        const bool lastLine = (end == std::string_view::npos);
        if (lastLine) end = text.size();
        std::string_view line = text.substr(start, end - start);
        if (!line.empty() && line.back() == '\r') line.remove_suffix(1);

        line = trim(stripComment(line));
        if (!line.empty()) {
            if (line.front() == '[') {
                const std::size_t close = line.find(']');
                if (close == std::string_view::npos) {
                    addDiag(lineNumber, "unterminated section header");
                } else {
                    const std::string_view name = trim(line.substr(1, close - 1));
                    const std::string_view trailing = trim(line.substr(close + 1));
                    if (name.empty()) {
                        addDiag(lineNumber, "empty section name");
                    } else if (!trailing.empty()) {
                        addDiag(lineNumber, "unexpected text after section header");
                    } else {
                        doc.sections_.push_back(
                            IniSection{std::string(name), lineNumber, {}});
                        current = &doc.sections_.back();
                    }
                }
            } else {
                const std::size_t eq = line.find('=');
                if (eq == std::string_view::npos) {
                    addDiag(lineNumber, "malformed line; expected [Section] or key = value");
                } else {
                    const std::string_view key = trim(line.substr(0, eq));
                    const std::string_view value = trim(line.substr(eq + 1));
                    if (key.empty()) {
                        addDiag(lineNumber, "empty key");
                    } else if (current == nullptr) {
                        addDiag(lineNumber, "key outside any section");
                    } else {
                        current->entries.push_back(
                            IniEntry{std::string(key), std::string(value), lineNumber});
                    }
                }
            }
        }

        if (lastLine) break;
        start = end + 1;
        ++lineNumber;
    }
    return doc;
}

const IniSection* IniDocument::findSection(std::string_view name) const noexcept {
    for (const IniSection& section : sections_) {
        if (iequals(section.name, name)) return &section;
    }
    return nullptr;
}

bool IniDocument::has(std::string_view section, std::string_view key) const noexcept {
    const IniSection* found = findSection(section);
    return found != nullptr && findFirstEntry(*found, key) != nullptr;
}

std::optional<std::string_view> IniDocument::getString(std::string_view section,
                                                       std::string_view key) const noexcept {
    const IniSection* found = findSection(section);
    if (found == nullptr) return std::nullopt;
    const IniEntry* entry = findFirstEntry(*found, key);
    if (entry == nullptr) return std::nullopt;
    return std::string_view(entry->value);
}

std::vector<std::string_view> IniDocument::getAll(std::string_view section,
                                                  std::string_view key) const {
    std::vector<std::string_view> values;
    const IniSection* found = findSection(section);
    if (found == nullptr) return values;
    for (const IniEntry& entry : found->entries) {
        if (iequals(entry.key, key)) values.emplace_back(entry.value);
    }
    return values;
}

std::optional<int> IniDocument::getInt(std::string_view section,
                                       std::string_view key) const noexcept {
    const std::optional<std::string_view> text = getString(section, key);
    if (!text || text->empty()) return std::nullopt;
    const std::string copy(*text);
    errno = 0;
    char* end = nullptr;
    const long value = std::strtol(copy.c_str(), &end, 10);
    if (end != copy.c_str() + copy.size() || errno == ERANGE ||
        value < INT_MIN || value > INT_MAX) {
        return std::nullopt;
    }
    return static_cast<int>(value);
}

std::optional<float> IniDocument::getFloat(std::string_view section,
                                           std::string_view key) const noexcept {
    const std::optional<std::string_view> text = getString(section, key);
    if (!text) return std::nullopt;
    float value = 0.0f;
    if (!parseFloatValue(*text, value)) return std::nullopt;
    return value;
}

std::optional<bool> IniDocument::getBool(std::string_view section,
                                         std::string_view key) const noexcept {
    const std::optional<std::string_view> text = getString(section, key);
    if (!text) return std::nullopt;
    bool value = false;
    if (!parseBoolValue(*text, value)) return std::nullopt;
    return value;
}

std::optional<std::vector<std::string_view>> IniDocument::getStringList(
    std::string_view section, std::string_view key) const {
    const std::optional<std::string_view> text = getString(section, key);
    if (!text) return std::nullopt;
    std::vector<std::string_view> items;
    if (text->empty()) return items;
    std::size_t start = 0;
    while (true) {
        const std::size_t comma = text->find(',', start);
        const std::string_view item =
            (comma == std::string_view::npos) ? text->substr(start)
                                              : text->substr(start, comma - start);
        items.push_back(trim(item));
        if (comma == std::string_view::npos) break;
        start = comma + 1;
    }
    return items;
}

std::optional<std::vector<int>> IniDocument::getIntList(std::string_view section,
                                                        std::string_view key) const {
    return parseList<int>(section, key, *this,
                          [](std::string_view item, int& out) {
                              if (item.empty()) return false;
                              const std::string copy(item);
                              errno = 0;
                              char* end = nullptr;
                              const long value = std::strtol(copy.c_str(), &end, 10);
                              if (end != copy.c_str() + copy.size() || errno == ERANGE ||
                                  value < INT_MIN || value > INT_MAX) {
                                  return false;
                              }
                              out = static_cast<int>(value);
                              return true;
                          });
}

std::optional<std::vector<float>> IniDocument::getFloatList(std::string_view section,
                                                            std::string_view key) const {
    return parseList<float>(section, key, *this, parseFloatValue);
}

std::optional<std::vector<bool>> IniDocument::getBoolList(std::string_view section,
                                                          std::string_view key) const {
    return parseList<bool>(section, key, *this, parseBoolValue);
}

}  // namespace fldata
