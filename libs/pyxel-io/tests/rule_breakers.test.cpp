// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gtest/gtest.h>
#include <rapidjson/document.h>
#include <algorithm>
#include <filesystem>
#include <format>
#include <fstream>
#include <map>
#include <pyxel/base/nofmt.hpp>
#include <pyxel/io/import.hpp>
#include <pyxel/io/interactions.hpp>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// examples/models/rule_breakers.gltf: active objects breaking the rules of
// docs/model-interactions.md, each with a cube of its own, whose `object`
// and `expect` extras tell what the import reports about it. The file is
// written by hand, so the expectations live next to the objects.
namespace pyxel::io::testing {
	using namespace std::literals;
	using io::interactions::note;

	namespace {
		std::filesystem::path const model_path =
		    std::filesystem::path{PYXEL_EXAMPLES_DIR} / "models"sv / "rule_breakers.gltf"sv;

		rapidjson::Document read_json(std::filesystem::path const& path) {
			std::ifstream file{path, std::ios::binary};
			std::ostringstream buffer{};
			buffer << file.rdbuf();
			auto const text = std::move(buffer).str();
			rapidjson::Document doc{};
			doc.Parse(text.data(), text.size());
			return doc;
		}

		// as `verify` reports it: "<action>: <reason>"
		std::string reported(note const& item) {
			auto const action = item.what == note::dropped   ? "Left out"sv
			                    : item.what == note::ignored ? "Read in part"sv
			                                                 : "Upgraded"sv;
			return std::string{action} + ": "s + item.reason;
		}

		// as `verify` reports it: "<severity>: <text>"
		std::string reported(log_line const& line) {
			auto const level = line.level == log_line::error     ? "error"sv
			                   : line.level == log_line::warning ? "warning"sv
			                                                     : "info"sv;
			return std::string{level} + ": "s + line.text;
		}
	}  // namespace

	TEST(rule_breakers, imports_as_its_cubes_expect) {
		auto const doc = read_json(model_path);
		ASSERT_FALSE(doc.HasParseError());
		auto const imported = import_model(model_path);

		std::set<std::string> logged{};
		for (auto const& line : imported.log)
			logged.insert(reported(line));
		std::map<std::string, std::set<std::string>> notes{};
		for (auto const& item : imported.notes)
			notes[item.object].insert(reported(item));
		// every named light is an active object, whether an entry
		// describing it is kept or not, so only its notes tell
		std::set<std::string> kept{};
		std::set<std::string> lights{};
		for (auto const& object : imported.model.objects) {
			auto const& name = object.object.name;
			if (object.object.kind == gfx::interactions::object_kind::light)
				lights.insert(name);
			else
				kept.insert(name);
		}

		size_t checked = 0;
		for (auto const& node : doc["nodes"].GetArray()) {
			if (!node.HasMember("extras") || !node["extras"].HasMember("expect")) continue;
			std::string const object = node["extras"]["object"].GetString();
			std::string const expect = node["extras"]["expect"].GetString();
			SCOPED_TRACE(std::format("cube `{}` of `{}`", node["name"].GetString(), object));

			if (expect == "kept"sv) {
				EXPECT_TRUE(kept.contains(object) || lights.contains(object));
				EXPECT_FALSE(notes.contains(object));
			} else if (expect.starts_with("Left out: "sv)) {
				EXPECT_FALSE(kept.contains(object));
				EXPECT_TRUE(notes[object].contains(expect))
				    << "  Expect: " << expect << "\n"
				    << "   Notes:\n - " << std::format("{}", nofmt::join(notes[object], "\n - "sv));
			} else if (expect.starts_with("Read in part: "sv)) {
				EXPECT_TRUE(kept.contains(object) || lights.contains(object));
				EXPECT_TRUE(notes[object].contains(expect))
				    << "  Expect: " << expect << "\n"
				    << "   Notes:\n - " << std::format("{}", nofmt::join(notes[object], "\n - "sv));
			} else {
				// a problem of the model, which leaves no object to drop: the
				// importer logs it
				EXPECT_TRUE(logged.contains(expect));
			}
			++checked;
		}
		EXPECT_GT(checked, 0u);
	}
}  // namespace pyxel::io::testing
