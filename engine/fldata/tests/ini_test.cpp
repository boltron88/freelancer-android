#include "fldata/ini.h"

#include <iostream>
#include <optional>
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

void testBasicsAndLookup() {
    const auto doc = fldata::IniDocument::parse(
        "; leading comment\n"
        "\n"
        "[SectionOne] ; header comment\n"
        "  Key   =   Value  \n"
        "number = 42\n"
        "other = second\n"
        "\n"
        "[Second]\n"
        "KEY = other-value\n");
    CHECK(!doc.hasDiagnostics());
    CHECK(doc.sections().size() == 2);
    CHECK(doc.sections()[0].name == "SectionOne");
    CHECK(doc.findSection("sectionone") == &doc.sections()[0]);
    CHECK(doc.findSection("SECOND") == &doc.sections()[1]);
    CHECK(doc.findSection("missing") == nullptr);
    CHECK(doc.has("SECTIONONE", "key"));
    CHECK(!doc.has("SectionOne", "missing"));
    CHECK(doc.getString("sectionone", "KEY") == std::optional<std::string_view>("Value"));
    CHECK(doc.getString("SecTiOnOnE", "NuMbEr") == std::optional<std::string_view>("42"));
    CHECK(!doc.getString("Second", "Number").has_value());
    CHECK(doc.getString("SECOND", "key") == std::optional<std::string_view>("other-value"));
}

void testDuplicateKeysAndSections() {
    const auto doc = fldata::IniDocument::parse(
        "[Ship]\n"
        "nickname = alpha\n"
        "addon = gun1\n"
        "ADDON = gun2\n"
        "nickname = beta\n"
        "[Ship]\n"
        "addon = gun3\n");
    CHECK(!doc.hasDiagnostics());
    CHECK(doc.sections().size() == 2);
    CHECK(doc.sections()[0].entries.size() == 4);
    CHECK(doc.sections()[1].name == "Ship");
    const auto addons = doc.getAll("ship", "addon");
    CHECK(addons.size() == 2);
    CHECK(addons[0] == "gun1");
    CHECK(addons[1] == "gun2");
    CHECK(doc.getString("ship", "addon") == std::optional<std::string_view>("gun1"));
    const auto nicks = doc.getAll("SHIP", "nickname");
    CHECK(nicks.size() == 2);
    CHECK(nicks[0] == "alpha");
    CHECK(nicks[1] == "beta");
    // Lookups address the first section with that name.
    CHECK(doc.getString("Ship", "addon") == std::optional<std::string_view>("gun1"));
    CHECK(doc.getAll("Ship", "missing").empty());
}

void testCommentsAndSemicolonValues() {
    const auto doc = fldata::IniDocument::parse(
        "; full line comment\n"
        "   ; indented full line comment\n"
        "[Sec] ; trailing section comment\n"
        "plain = value\n"
        "inline = value ; trailing comment\n"
        "multi = value ; first ; second\n"
        "unspaced = alpha;beta;gamma\n"
        "mixed = alpha;beta ; trailing\n"
        "empty_comment = ; nothing here\n"
        "tabbed = value\t; tab comment\n"
        "key_without_spaces=abc;def\n");
    CHECK(!doc.hasDiagnostics());
    CHECK(doc.getString("Sec", "plain") == std::optional<std::string_view>("value"));
    CHECK(doc.getString("Sec", "inline") == std::optional<std::string_view>("value"));
    CHECK(doc.getString("Sec", "multi") == std::optional<std::string_view>("value"));
    CHECK(doc.getString("Sec", "unspaced") ==
          std::optional<std::string_view>("alpha;beta;gamma"));
    CHECK(doc.getString("Sec", "mixed") == std::optional<std::string_view>("alpha;beta"));
    CHECK(doc.has("Sec", "empty_comment"));
    CHECK(doc.getString("Sec", "empty_comment") == std::optional<std::string_view>(""));
    CHECK(doc.getString("Sec", "tabbed") == std::optional<std::string_view>("value"));
    CHECK(doc.getString("Sec", "key_without_spaces") ==
          std::optional<std::string_view>("abc;def"));
}

void testEqualsAndEmptyValues() {
    const auto doc = fldata::IniDocument::parse(
        "[Data]\n"
        "empty =\n"
        "empty_spaces =    \n"
        "regex = ^synthetic.* = MaterialA ; comment\n"
        "equation = a=b=c\n"
        "not_hash = synthetic-value ; comment\n");
    CHECK(!doc.hasDiagnostics());
    CHECK(doc.has("Data", "empty"));
    CHECK(doc.getString("Data", "empty") == std::optional<std::string_view>(""));
    CHECK(doc.getString("Data", "empty_spaces") == std::optional<std::string_view>(""));
    CHECK(doc.getString("Data", "regex") ==
          std::optional<std::string_view>("^synthetic.* = MaterialA"));
    CHECK(doc.getString("Data", "equation") == std::optional<std::string_view>("a=b=c"));
    CHECK(doc.getString("Data", "not_hash") ==
          std::optional<std::string_view>("synthetic-value"));
}

void testCrlfAndLf() {
    const auto doc = fldata::IniDocument::parse(
        "[Sec]\r\n"
        "key = value\r\n"
        "\r\n"
        "; comment\r\n"
        "other = second ; note\r\n"
        "[Two]\n"
        "mixed = yes\r\n");
    CHECK(!doc.hasDiagnostics());
    CHECK(doc.sections().size() == 2);
    CHECK(doc.getString("Sec", "key") == std::optional<std::string_view>("value"));
    CHECK(doc.getString("Sec", "other") == std::optional<std::string_view>("second"));
    CHECK(doc.getString("Two", "mixed") == std::optional<std::string_view>("yes"));
}

void testCommaLists() {
    const auto doc = fldata::IniDocument::parse(
        "[Lists]\n"
        "words = alpha, beta gamma ,delta\n"
        "one = solo\n"
        "empty =\n"
        "trailing = a, b,\n"
        "blank_item = a,,b\n");
    CHECK(!doc.hasDiagnostics());
    const auto words = doc.getStringList("lists", "words");
    CHECK(words.has_value());
    CHECK(words->size() == 3);
    CHECK((*words)[0] == "alpha");
    CHECK((*words)[1] == "beta gamma");
    CHECK((*words)[2] == "delta");
    const auto one = doc.getStringList("Lists", "one");
    CHECK(one.has_value() && one->size() == 1 && (*one)[0] == "solo");
    const auto empty = doc.getStringList("Lists", "empty");
    CHECK(empty.has_value() && empty->empty());
    CHECK(!doc.getStringList("Lists", "missing").has_value());
    const auto trailing = doc.getStringList("Lists", "trailing");
    CHECK(trailing.has_value() && trailing->size() == 3);
    CHECK((*trailing)[2] == "");
    const auto blank = doc.getStringList("Lists", "blank_item");
    CHECK(blank.has_value() && blank->size() == 3 && (*blank)[1] == "");
}

void testTypedAccessors() {
    const auto doc = fldata::IniDocument::parse(
        "[Types]\n"
        "i = 42\n"
        "ineg = -17\n"
        "iplus = +5\n"
        "ibad = 12x\n"
        "ifloat = 1.5\n"
        "iempty =\n"
        "iover = 999999999999999999999999\n"
        "f = 3.25\n"
        "fexp = -1.5e2\n"
        "fint = 7\n"
        "fbad = 3.2.1\n"
        "fnan = nan\n"
        "btrue = TRUE\n"
        "bfalse = false\n"
        "bone = 1\n"
        "bzero = 0\n"
        "byes = yes\n"
        "bempty =\n");
    CHECK(!doc.hasDiagnostics());
    CHECK(doc.getInt("Types", "i") == std::optional<int>(42));
    CHECK(doc.getInt("Types", "ineg") == std::optional<int>(-17));
    CHECK(doc.getInt("Types", "iplus") == std::optional<int>(5));
    CHECK(!doc.getInt("Types", "ibad").has_value());
    CHECK(!doc.getInt("Types", "ifloat").has_value());
    CHECK(!doc.getInt("Types", "iempty").has_value());
    CHECK(!doc.getInt("Types", "iover").has_value());
    CHECK(!doc.getInt("Types", "missing").has_value());
    CHECK(doc.getFloat("Types", "f") == std::optional<float>(3.25f));
    CHECK(doc.getFloat("Types", "fexp") == std::optional<float>(-150.0f));
    CHECK(doc.getFloat("Types", "fint") == std::optional<float>(7.0f));
    CHECK(!doc.getFloat("Types", "fbad").has_value());
    CHECK(!doc.getFloat("Types", "fnan").has_value());
    CHECK(!doc.getFloat("Types", "missing").has_value());
    CHECK(doc.getBool("Types", "btrue") == std::optional<bool>(true));
    CHECK(doc.getBool("Types", "bfalse") == std::optional<bool>(false));
    CHECK(doc.getBool("Types", "bone") == std::optional<bool>(true));
    CHECK(doc.getBool("Types", "bzero") == std::optional<bool>(false));
    CHECK(!doc.getBool("Types", "byes").has_value());
    CHECK(!doc.getBool("Types", "bempty").has_value());
    CHECK(!doc.getBool("Types", "missing").has_value());
}

void testTypedLists() {
    const auto doc = fldata::IniDocument::parse(
        "[Lists]\n"
        "ints = 1, -2, +3\n"
        "bad_ints = 1, x, 3\n"
        "empty_item = 1,,3\n"
        "floats = 1.5, -2, 3e1\n"
        "bad_floats = 1.5, nope\n"
        "bools = true, 0, FALSE\n"
        "bad_bools = true, yes\n"
        "empty =\n");
    CHECK(!doc.hasDiagnostics());
    const auto ints = doc.getIntList("Lists", "ints");
    CHECK(ints.has_value());
    CHECK(ints && *ints == std::vector<int>({1, -2, 3}));
    CHECK(!doc.getIntList("Lists", "bad_ints").has_value());
    CHECK(!doc.getIntList("Lists", "empty_item").has_value());
    const auto floats = doc.getFloatList("Lists", "floats");
    CHECK(floats.has_value());
    CHECK(floats && *floats == std::vector<float>({1.5f, -2.0f, 30.0f}));
    CHECK(!doc.getFloatList("Lists", "bad_floats").has_value());
    const auto bools = doc.getBoolList("Lists", "bools");
    CHECK(bools.has_value());
    CHECK(bools && *bools == std::vector<bool>({true, false, false}));
    CHECK(!doc.getBoolList("Lists", "bad_bools").has_value());
    const auto empty = doc.getIntList("Lists", "empty");
    CHECK(empty.has_value() && empty->empty());
    CHECK(!doc.getIntList("Lists", "missing").has_value());
    CHECK(!doc.getFloatList("Lists", "missing").has_value());
    CHECK(!doc.getBoolList("Lists", "missing").has_value());
}

void testMalformedInput() {
    const auto doc = fldata::IniDocument::parse(
        "key_before = ignored\n"
        "[unterminated\n"
        "[]\n"
        "this line has no equals\n"
        "= value_without_key\n"
        "[Good]\n"
        "ok = yes\n"
        "[bad] trailing junk\n"
        "after = still in Good\n"
        "  [ ] \n"
        "still_good = yes\n");
    CHECK(doc.hasDiagnostics());
    CHECK(doc.sections().size() == 1);
    CHECK(doc.sections()[0].name == "Good");
    CHECK(doc.sections()[0].entries.size() == 3);
    CHECK(doc.getString("Good", "ok") == std::optional<std::string_view>("yes"));
    CHECK(doc.getString("Good", "after") == std::optional<std::string_view>("still in Good"));
    CHECK(doc.getString("Good", "still_good") == std::optional<std::string_view>("yes"));
    CHECK(doc.diagnostics().size() == 7);
    // 1 key_before, 2 unclosed, 3 empty name, 4 no equals, 5 empty key,
    // 8 header trailing junk, 10 empty bracketed name.
    CHECK(doc.diagnostics()[0].line == 1);
    CHECK(doc.diagnostics()[1].line == 2);
    CHECK(doc.diagnostics()[2].line == 3);
    CHECK(doc.diagnostics()[3].line == 4);
    CHECK(doc.diagnostics()[4].line == 5);
    CHECK(doc.diagnostics()[5].line == 8);
    CHECK(doc.diagnostics()[6].line == 10);
}

void testEmptyAndBinaryInput() {
    const auto empty = fldata::IniDocument::parse("");
    CHECK(!empty.hasDiagnostics());
    CHECK(empty.sections().empty());

    const auto binary = fldata::IniDocument::parse("BINI\x01\x00\x00\x00\xff\xfe[Sec]\nkey=v\n");
    CHECK(binary.hasDiagnostics());
    CHECK(binary.diagnostics().size() == 1);
    CHECK(binary.diagnostics()[0].line == 1);
    CHECK(binary.sections().empty());

    std::string withNul = "[Sec]\nkey = a";
    withNul.push_back('\0');
    withNul += "b\nother = ok\n";
    const auto nulDoc = fldata::IniDocument::parse(withNul);
    CHECK(!nulDoc.hasDiagnostics());
    const auto nulValue = nulDoc.getString("Sec", "key");
    CHECK(nulValue.has_value());
    CHECK(nulValue && nulValue->size() == 3);
    CHECK(nulValue && (*nulValue)[0] == 'a' && (*nulValue)[2] == 'b');
    CHECK(nulDoc.getString("Sec", "other") == std::optional<std::string_view>("ok"));
}

}  // namespace

int main() {
    testBasicsAndLookup();
    testDuplicateKeysAndSections();
    testCommentsAndSemicolonValues();
    testEqualsAndEmptyValues();
    testCrlfAndLf();
    testCommaLists();
    testTypedAccessors();
    testTypedLists();
    testMalformedInput();
    testEmptyAndBinaryInput();

    if (failures != 0) {
        std::cerr << failures << " check(s) failed\n";
        return 1;
    }
    std::cout << "all INI parser tests passed\n";
    return 0;
}
