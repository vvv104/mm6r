#include "mm6r/rules/ruleset.h"

#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <ostream>
#include <string>

using mm6r::rules::loadRuleset;
using mm6r::rules::mergeRules;

namespace {

// A directory of its own under the temporary one, removed at the end.
class TempDir {
public:
    explicit TempDir(const std::string& name) : m_path(std::filesystem::temp_directory_path() / name) {
        std::filesystem::remove_all(m_path);
        std::filesystem::create_directories(m_path / "user");
    }
    ~TempDir() {
        std::error_code ignored;
        std::filesystem::remove_all(m_path, ignored);
    }
    TempDir(const TempDir&) = delete;
    TempDir& operator=(const TempDir&) = delete;
    TempDir(TempDir&&) = delete;
    TempDir& operator=(TempDir&&) = delete;

    void write(const std::string& file, const std::string& text) const {
        std::ofstream(m_path / file, std::ios::binary) << text;
    }
    [[nodiscard]] const std::filesystem::path& path() const noexcept { return m_path; }

private:
    std::filesystem::path m_path;
};

} // namespace

TEST_CASE("mergeRules lays a profile over the one it extends, then the user's files by name") {
    const TempDir dir("mm6r_test_merge_rules");
    dir.write("base.json", R"({"profile": "base", "a": {"x": 1, "y": 2}, "list": [1, 2], "gone": 5})");
    dir.write("child.json", R"({"profile": "child", "extends": "base", "a": {"y": 3}, "gone": null})");
    dir.write("user/2.json", R"({"a": {"x": 20}})");
    dir.write("user/1.json", R"({"a": {"x": 10, "z": 1}, "list": [7]})");
    dir.write("user/notes.txt", "not rules");
    const auto merged = mergeRules(dir.path(), "child");
    REQUIRE(merged.ok());
    CHECK(merged.value() == R"({"a":{"x":20,"y":3,"z":1},"list":[7],"profile":"child"})");
    const auto base = mergeRules(dir.path(), "base");
    REQUIRE(base.ok());
    CHECK(base.value() == R"({"a":{"x":20,"y":2,"z":1},"gone":5,"list":[7],"profile":"base"})");
}

TEST_CASE("mergeRules names what is wrong") {
    const TempDir dir("mm6r_test_merge_rules_errors");
    dir.write("a.json", R"({"profile": "a", "extends": "b"})");
    dir.write("b.json", R"({"profile": "b", "extends": "a"})");
    dir.write("c.json", R"({"profile": "c", "extends": "missing"})");
    dir.write("d.json", R"([1])");
    CHECK(mergeRules(dir.path(), "a").error().message == "the profiles extend in a circle");
    CHECK_FALSE(mergeRules(dir.path(), "c").ok());
    CHECK(mergeRules(dir.path(), "d").error().message == "not a JSON object");
    CHECK_FALSE(mergeRules(dir.path(), "none").ok());
}

TEST_CASE("loadRuleset reads every part of rules/mm6.json") {
    const auto rules = loadRuleset(MM6R_RULES_DIR, "mm6");
    REQUIRE(rules.ok());
    CHECK(rules.value().profile == "mm6");
    CHECK(rules.value().hash != 0);
    CHECK(rules.value().journeys.list.size() == 36);
    CHECK(rules.value().characters.classes.size() == 6);
    CHECK(rules.value().newGame.map == "oute3.odm");
    // A volume set is heard (read from the exe, 0x42b686 and 0x42e90c).
    CHECK(mm6r::rules::namedSound(rules.value().sounds, "soundVolume") == 218);
    CHECK(mm6r::rules::namedSound(rules.value().sounds, "voiceVolume") == 5044);
    // The menu's New Game and Quit asking again, and Quit done (read from the
    // exe, 0x42b3ba, 0x42dcfa and 0x42dd42).
    CHECK(mm6r::rules::namedSound(rules.value().sounds, "menuAsk") == 20001);
    CHECK(mm6r::rules::namedSound(rules.value().sounds, "menuQuit") == 7);
    // The hash follows the rules.
    CHECK(rules.value().hash == loadRuleset(MM6R_RULES_DIR, "mm6").value().hash);
}

TEST_CASE("loadRuleset refuses rules of another profile and a part that does not read") {
    const TempDir dir("mm6r_test_load_ruleset");
    const auto mm6 = mergeRules(MM6R_RULES_DIR, "mm6");
    REQUIRE(mm6.ok());
    dir.write("mm6.json", mm6.value());
    dir.write("mine.json", R"({"profile": "other", "extends": "mm6"})");
    CHECK(loadRuleset(dir.path(), "mine").error().context.ends_with(": profile"));
    dir.write("mine.json", R"({"profile": "mine", "extends": "mm6", "clock": {"daysPerMonth": -1}})");
    CHECK_FALSE(loadRuleset(dir.path(), "mine").ok());
    dir.write("mine.json", R"({"profile": "mine", "extends": "mm6", "movement": {"speed": 1000}})");
    const auto mine = loadRuleset(dir.path(), "mine");
    REQUIRE(mine.ok());
    CHECK(mine.value().movement.speed == doctest::Approx(1000.0f));
    CHECK(mine.value().hash != loadRuleset(MM6R_RULES_DIR, "mm6").value().hash);
}
