// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include <filesystem>
#include <pyxel/app/settings.hpp>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace pyxel::app::testing {
	using namespace std::literals;
	using ::testing::ElementsAre;

	TEST(settings, parse) {
		auto const file = settings::parse(
		    "# a comment\n"
		    "ignored = before any section\n"
		    "[options]\n"
		    "demo = true\n"
		    "  # an indented comment\n"
		    "empty =\n"
		    "no-value\n"
		    "\n"
		    "[ models ]\n"
		    "C:\\path = with an equals sign.glb\r\n"
		    "    camera = 1 2 3\r\n"
		    "\r\n"
		    "\tsun = 4 5\r\n"
		    "/last.glb\n"
		    "    exposure = 1.5\n"sv);

		ASSERT_EQ(2u, file.sections.size());
		auto const& options = file.sections[0];
		EXPECT_EQ("options"s, options.name);
		EXPECT_FALSE(options.raw);
		ASSERT_EQ(3u, options.entries.size());
		EXPECT_EQ((setting{.key = "demo", .value = "true"}), options.entries[0]);
		EXPECT_EQ((setting{.key = "empty"}), options.entries[1]);
		EXPECT_EQ((setting{.key = "no-value"}), options.entries[2]);
		EXPECT_EQ("true"sv, options.get("demo"));
		EXPECT_FALSE(options.get("missing"));

		auto const& models = file.sections[1];
		EXPECT_EQ("models"s, models.name);
		ASSERT_EQ(2u, models.entries.size());
		EXPECT_EQ("C:\\path = with an equals sign.glb"s, models.entries[0].key);
		EXPECT_THAT(models.entries[0].children,
		            ElementsAre(setting{.key = "camera", .value = "1 2 3"}, setting{.key = "sun", .value = "4 5"}));
		EXPECT_EQ("4 5"sv, models.entries[0].get("sun"));
		EXPECT_EQ("/last.glb"s, models.entries[1].key);
		EXPECT_EQ("1.5"sv, models.find("/last.glb")->get("exposure"));
	}

	TEST(settings, raw_section_runs_to_the_end) {
		auto const text =
		    "[window]\n"
		    "mode = normal\n"
		    "[imgui]\n"
		    "[Window][Debug##Default]\n"
		    "Pos=60,60\n"
		    "\n"
		    "[options]\n"sv;
		auto const file = settings::parse(text, {"imgui"sv});

		ASSERT_EQ(2u, file.sections.size());
		EXPECT_EQ("imgui"s, file.sections[1].name);
		ASSERT_TRUE(file.sections[1].raw);
		EXPECT_EQ("[Window][Debug##Default]\nPos=60,60\n\n[options]\n"s, *file.sections[1].raw);
		EXPECT_TRUE(file.sections[1].entries.empty());

		// not raw for another reader
		EXPECT_EQ(4u, settings::parse(text).sections.size());
	}

	TEST(settings, text) {
		settings file{};
		file.sections.push_back({.name = "imgui", .raw = "[Window][Debug]\nPos=1,2\n"});
		file.section("options").set("demo", "false");
		file.section("options").set("demo", "true");
		file.section("options").set("empty", "");
		auto& models = file.section("models");
		models.entries.push_back({.key = "/a.glb", .children = {{.key = "sun", .value = "1 2"}}});
		models.entries.back().set("exposure", "0.5");

		EXPECT_EQ(
		    "[options]\n"
		    "demo = true\n"
		    "empty =\n"
		    "\n"
		    "[models]\n"
		    "/a.glb\n"
		    "    sun = 1 2\n"
		    "    exposure = 0.5\n"
		    "\n"
		    "[imgui]\n"
		    "[Window][Debug]\n"
		    "Pos=1,2\n"s,
		    file.text());

		EXPECT_EQ(file, settings::parse(file.text(), {"imgui"sv}));
	}

	TEST(settings, erase) {
		auto file = settings::parse("[a]\nx = 1\n[b]\n[a]\n"sv);
		file.erase("a");
		ASSERT_EQ(1u, file.sections.size());
		EXPECT_EQ("b"s, file.sections[0].name);
		EXPECT_EQ(nullptr, file.find("a"));
		EXPECT_NE(nullptr, file.find("b"));
	}

	TEST(settings, set_replaces_children) {
		settings_section section{};
		section.entries.push_back({.key = "header", .children = {{.key = "a", .value = "1"}}});
		section.set("header", "value");
		EXPECT_EQ((setting{.key = "header", .value = "value"}), section.entries[0]);
	}

	TEST(settings, children) {
		setting header{.key = "header"};
		header.set("a", "1");
		EXPECT_EQ("1"sv, header.get("a"));
		EXPECT_FALSE(header.get("b"));
	}

	TEST(settings, entry_changed_in_place) {
		auto file = settings::parse("[a]\nx = 1\n"sv);
		auto& section = file.section("a");
		auto* entry = section.find("x");
		ASSERT_NE(nullptr, entry);
		entry->value = "2";
		EXPECT_EQ("2"sv, section.get("x"));
		EXPECT_EQ(nullptr, section.find("y"));
	}

	TEST(settings, words) {
		EXPECT_THAT(split_words("  one\ttwo  \"three four\" \"a \\\"quote\\\" and \\\\\" \"\" last"sv),
		            ElementsAre("one", "two", "three four", "a \"quote\" and \\", "", "last"));
		EXPECT_THAT(split_words("\"unclosed quote"sv), ElementsAre("unclosed quote"));
		EXPECT_TRUE(split_words(" \t "sv).empty());

		EXPECT_EQ("plain"s, quote("plain"sv));
		EXPECT_EQ("\"\""s, quote(""sv));
		EXPECT_EQ("\"two words\""s, quote("two words"sv));
		EXPECT_EQ("\"a \\\"quote\\\" and \\\\\""s, quote("a \"quote\" and \\"sv));

		for (auto const word : {"plain"sv, ""sv, "two words"sv, "tab\there"sv, "a \"quote\" and \\"sv}) {
			EXPECT_THAT(split_words(quote(word) + " " + quote(word)), ElementsAre(word, word));
		}
	}

	TEST(settings, files) {
		auto const dir = std::filesystem::temp_directory_path() / "pyxel-settings-test";
		std::error_code ignored{};
		std::filesystem::remove_all(dir, ignored);
		std::filesystem::create_directories(dir);
		auto const path = dir / ".settings";

		EXPECT_FALSE(read_text(path));
		EXPECT_TRUE(write_text(path, "first\n"sv));
		EXPECT_EQ("first\n"s, read_text(path));
		EXPECT_TRUE(write_text(path, "second\r\n"sv));
		EXPECT_EQ("second\r\n"s, read_text(path));
		// no temporary files left behind
		EXPECT_EQ(1, std::distance(std::filesystem::directory_iterator{dir}, std::filesystem::directory_iterator{}));

		EXPECT_FALSE(write_text(dir / "missing" / ".settings", "text"sv));

		// a directory, which is not empty, cannot be replaced by a file; the
		// temporary file goes away
		std::filesystem::create_directories(dir / "taken" / "inside");
		EXPECT_FALSE(write_text(dir / "taken", "text"sv));
		EXPECT_EQ(2, std::distance(std::filesystem::directory_iterator{dir}, std::filesystem::directory_iterator{}));

		std::filesystem::remove_all(dir, ignored);
	}

	TEST(settings, home_directory) { EXPECT_FALSE(home_directory().empty()); }
}  // namespace pyxel::app::testing
