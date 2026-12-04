// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include <plans/paths.hpp>
#include <plans/project.hpp>
#include <string>
#include <vector>

namespace plans::testing {
	using ::testing::ElementsAre;
	using ::testing::IsEmpty;

	namespace {
		std::vector<std::string> messages(project const& read) {
			std::vector<std::string> result{};
			for (auto const& item : read.diagnostics)
				result.push_back(to_string(item));
			return result;
		}

		std::vector<std::string> files_of(project const& read) {
			std::vector<std::string> result{};
			for (auto const& file : read.files)
				result.push_back(generic_utf8(file->path()));
			return result;
		}

		std::string text_of(entry const& value) {
			if (value.node.invalid() || !value.node.has_val()) return "<not a scalar>";
			auto const text = value.node.val();
			return {text.str, text.len};
		}

		std::string value_of(named_entry const& item, char const* key) {
			if (!item.value.node.is_map()) return "<not a mapping>";
			return text_of({item.value.file, item.value.node.find_child(ryml::to_csubstr(key))});
		}

		// "<name>=<value of key>@<file>" for each entry
		std::vector<std::string> section(std::vector<named_entry> const& list, char const* key) {
			std::vector<std::string> result{};
			for (auto const& item : list)
				result.push_back(item.name + "=" + value_of(item, key) + "@" + generic_utf8(item.value.file->path()));
			return result;
		}

		std::string top(project const& read, std::string_view key) {
			auto const it = read.top.find(key);
			if (it == read.top.end()) return "<none>";
			return text_of(it->second) + "@" + generic_utf8(it->second.file->path());
		}
	}  // namespace

	TEST(project, single_file) {
		memory_file_system files{};
		files.add("flat/index.yaml", R"(
$schema: https://example.com/house.schema.json
version: 1
title: Flat
north: 0
defaults:
  wall-width: 8
  materials:
    walls: paint
sky-box:
  picture: sky.png
walls:
  - name: W1
    length: 100
  - length: 200
rooms:
  - name: kitchen
materials:
  - name: paint
cameras:
  - name: door
models:
  door: models/door.glb
nodes:
  - name: lamp
  - model: chair
)");
		auto const read = read_project(files, "flat/index.yaml");

		EXPECT_THAT(messages(read), IsEmpty());
		EXPECT_FALSE(read.has_errors());
		EXPECT_THAT(files_of(read), ElementsAre("flat/index.yaml"));
		EXPECT_EQ("1@flat/index.yaml", top(read, "version"));
		EXPECT_EQ("Flat@flat/index.yaml", top(read, "title"));
		EXPECT_EQ("0@flat/index.yaml", top(read, "north"));
		EXPECT_EQ("https://example.com/house.schema.json@flat/index.yaml", top(read, "$schema"));
		EXPECT_EQ("<none>", top(read, "walls"));

		ASSERT_EQ(2u, read.defaults.size());
		EXPECT_EQ("8", text_of(read.defaults.at("wall-width")));
		EXPECT_TRUE(read.defaults.at("materials").node.is_map());
		ASSERT_TRUE(read.sky_box);
		EXPECT_TRUE(read.sky_box->node.is_map());

		EXPECT_THAT(section(read.walls, "length"), ElementsAre("W1=100@flat/index.yaml", "=200@flat/index.yaml"));
		EXPECT_EQ(1u, read.rooms.size());
		EXPECT_EQ("kitchen", read.rooms.front().name);
		EXPECT_EQ("paint", read.materials.front().name);
		EXPECT_EQ("door", read.cameras.front().name);
		ASSERT_EQ(1u, read.models.size());
		EXPECT_EQ("door", read.models.front().name);
		EXPECT_EQ("models/door.glb", text_of(read.models.front().value));
		EXPECT_EQ(2u, read.nodes.size());
	}

	TEST(project, locations) {
		memory_file_system files{};
		files.add("index.yaml", "title: x\nwalls:\n  - name: W1\n    length: 1\n");
		auto const read = read_project(files, "index.yaml");

		ASSERT_EQ(1u, read.walls.size());
		EXPECT_EQ((location{.file = "index.yaml", .line = 3, .column = 5}), read.walls.front().value.where());
		EXPECT_EQ((location{.file = "index.yaml", .line = 1, .column = 1}), read.top.at("title").where());
		EXPECT_EQ(location{}, entry{}.where());
	}

	TEST(project, includes_before_the_rest) {
		// the example of Repeats in plans-schema.md
		memory_file_system files{};
		files.add("a.yaml", "include: [b.yaml, c.yaml]\ntitle: a\n")
		    .add("b.yaml", "include: [d.yaml]\ntitle: b\nnodes: [{model: b}]\n")
		    .add("c.yaml", "include: [d.yaml]\nnodes: [{model: c}]\n")
		    .add("d.yaml", "title: d\nnorth: 10\nnodes: [{model: d}]\n");
		auto const read = read_project(files, "a.yaml");

		EXPECT_THAT(files_of(read), ElementsAre("d.yaml", "b.yaml", "d.yaml", "c.yaml", "a.yaml"));
		EXPECT_THAT(messages(read),
		            ElementsAre("c.yaml:1:11: warning: `d.yaml` is read again; its entries are added once more"));
		EXPECT_FALSE(read.has_errors());

		// the including file wins over its includes; d, read last among
		// the includes, gives the north
		EXPECT_EQ("a@a.yaml", top(read, "title"));
		EXPECT_EQ("10@d.yaml", top(read, "north"));

		std::vector<std::string> nodes{};
		for (auto const& node : read.nodes)
			nodes.push_back(text_of({node.file, node.node.find_child("model")}));
		EXPECT_THAT(nodes, ElementsAre("d", "b", "d", "c"));
	}

	TEST(project, includes_relative_to_the_including_file) {
		memory_file_system files{};
		files.add("p/index.yaml", "include: [parts\\walls.yaml]\n")
		    .add("p/parts/walls.yaml", "include: [../shared/defaults.yaml]\nwalls: [{name: W1}]\n")
		    .add("p/shared/defaults.yaml", "defaults: {wall-width: 8}\n");
		auto const read = read_project(files, "p/index.yaml");

		EXPECT_THAT(messages(read), IsEmpty());
		EXPECT_THAT(files_of(read), ElementsAre("p/shared/defaults.yaml", "p/parts/walls.yaml", "p/index.yaml"));
		EXPECT_EQ(1u, read.defaults.size());
		EXPECT_EQ(1u, read.walls.size());
	}

	TEST(project, named_entries_replace_in_place) {
		memory_file_system files{};
		files
		    .add("index.yaml", R"(include: [base.yaml]
walls:
  - name: W2
    length: 22
  - length: 3
  - name: W2
    length: 222
rooms:
  - name: hall
    touches: [W2]
)")
		    .add("base.yaml", R"(walls:
  - name: W1
    length: 1
  - name: W2
    length: 2
  - length: 0
rooms:
  - name: hall
    touches: [W1]
  - name: kitchen
)");
		auto const read = read_project(files, "index.yaml");

		EXPECT_THAT(section(read.walls, "length"),
		            ElementsAre("W1=1@base.yaml", "W2=222@index.yaml", "=0@base.yaml", "=3@index.yaml"));
		EXPECT_THAT(section(read.rooms, "name"), ElementsAre("hall=hall@index.yaml", "kitchen=kitchen@base.yaml"));
		EXPECT_THAT(messages(read),
		            ElementsAre("index.yaml:3:5: warning: the wall `W2` replaces the one at base.yaml:4:5",
		                        "index.yaml:6:5: warning: the wall `W2` replaces the one at index.yaml:3:5",
		                        "index.yaml:9:5: warning: the room `hall` replaces the one at base.yaml:8:5"));
		EXPECT_FALSE(read.has_errors());
	}

	TEST(project, models_by_their_keys) {
		memory_file_system files{};
		files.add("index.yaml", "include: [models.yaml]\nmodels:\n  door: new.glb\n  lamp: lamp.glb\n")
		    .add("models.yaml", "models:\n  chair: chair.glb\n  door: old.glb\n");
		auto const read = read_project(files, "index.yaml");

		std::vector<std::string> models{};
		for (auto const& model : read.models)
			models.push_back(model.name + "=" + text_of(model.value));
		EXPECT_THAT(models, ElementsAre("chair=chair.glb", "door=new.glb", "lamp=lamp.glb"));
		EXPECT_THAT(messages(read),
		            ElementsAre("index.yaml:3:3: warning: the model `door` replaces the one at models.yaml:3:3"));
	}

	TEST(project, single_values_as_a_whole) {
		memory_file_system files{};
		files
		    .add("index.yaml", R"(include: [base.yaml]
defaults:
  materials:
    floor: wood
sky-box:
  picture: night.png
)")
		    .add("base.yaml", R"(defaults:
  wall-width: 8
  materials:
    walls: paint
    floor: tiles
sky-box:
  picture: day.png
  yaw: 10
)");
		auto const read = read_project(files, "index.yaml");

		EXPECT_THAT(messages(read), IsEmpty());
		ASSERT_EQ(2u, read.defaults.size());
		EXPECT_EQ("8", text_of(read.defaults.at("wall-width")));
		auto const materials = read.defaults.at("materials").node;
		EXPECT_EQ(1u, materials.num_children());
		ASSERT_TRUE(read.sky_box);
		EXPECT_EQ(1u, read.sky_box->node.num_children());
		EXPECT_EQ("index.yaml", generic_utf8(read.sky_box->file->path()));
	}

	TEST(project, cycles) {
		memory_file_system files{};
		files.add("a.yaml", "include: [b.yaml]\ntitle: a\n")
		    .add("b.yaml", "include:\n  - c.yaml\n  - ./a.yaml\ntitle: b\n")
		    .add("c.yaml", "include: [c.yaml]\nnorth: 5\n");
		auto const read = read_project(files, "a.yaml");

		EXPECT_THAT(files_of(read), ElementsAre("c.yaml", "b.yaml", "a.yaml"));
		EXPECT_THAT(
		    messages(read),
		    ElementsAre("c.yaml:1:11: error: including `c.yaml` makes a cycle: `c.yaml` -> `c.yaml`",
		                "b.yaml:3:5: error: including `a.yaml` makes a cycle: `a.yaml` -> `b.yaml` -> `a.yaml`"));
		EXPECT_TRUE(read.has_errors());
		// the rest is read anyway
		EXPECT_EQ("a@a.yaml", top(read, "title"));
		EXPECT_EQ("5@c.yaml", top(read, "north"));
	}

	TEST(project, missing_and_unreadable) {
		memory_file_system files{};
		files.add("index.yaml", "include: [missing.yaml, dir, ok.yaml]\n").add_unreadable("dir").add("ok.yaml", "");
		auto const read = read_project(files, "index.yaml");

		EXPECT_THAT(messages(read), ElementsAre("index.yaml:1:11: error: cannot find `missing.yaml`",
		                                        "index.yaml:1:25: error: cannot read `dir`"));
		EXPECT_THAT(files_of(read), ElementsAre("ok.yaml", "index.yaml"));

		EXPECT_THAT(messages(read_project(files, "nothing.yaml")),
		            ElementsAre("nothing.yaml: error: cannot find the project file"));
		EXPECT_THAT(messages(read_project(files, "dir")), ElementsAre("dir: error: cannot read the project file"));
	}

	TEST(project, paths_breaking_the_rules) {
		memory_file_system files{};
		files.add("index.yaml", "include:\n  - /etc/walls.yaml\n  - C:\\walls.yaml\n  - https://x/walls.yaml\n");
		auto const read = read_project(files, "index.yaml");

		EXPECT_THAT(
		    messages(read),
		    ElementsAre(
		        "index.yaml:2:5: error: `/etc/walls.yaml`: the path is absolute; paths are relative to the file naming "
		        "them",
		        "index.yaml:3:5: error: `C:\\walls.yaml`: the path starts with a drive; paths are relative to the file "
		        "naming them",
		        "index.yaml:4:5: error: `https://x/walls.yaml`: the path is a URL; only files are allowed"));
	}

	TEST(project, names_in_another_case) {
		memory_file_system files{true};
		files.add("Index.yaml", "include: [Walls.yaml, models/x.yaml]\n")
		    .add("walls.yaml", "")
		    .add("Models/x.yaml", "");
		// the root is taken as named
		auto const read = read_project(files, "index.yaml");

		EXPECT_THAT(
		    messages(read),
		    ElementsAre(
		        "index.yaml:1:11: error: cannot find `Walls.yaml`: `Walls.yaml` is named `walls.yaml`; paths are "
		        "case-sensitive",
		        "index.yaml:1:23: error: cannot find `models/x.yaml`: `models` is named `Models`; paths are "
		        "case-sensitive"));
	}

	TEST(project, not_yaml) {
		memory_file_system files{};
		files.add("index.yaml", "include: [bad.yaml, two.yaml]\ntitle: x\n")
		    .add("bad.yaml", "walls: [1, 2\n")
		    .add("two.yaml", "title: one\n---\ntitle: two\n");
		auto const read = read_project(files, "index.yaml");

		ASSERT_EQ(2u, read.diagnostics.size());
		EXPECT_EQ(severity::error, read.diagnostics[0].level);
		EXPECT_EQ("bad.yaml", generic_utf8(read.diagnostics[0].where.file));
		EXPECT_NE(0u, read.diagnostics[0].where.line);
		EXPECT_EQ("two.yaml:3:1: error: the file holds more than one YAML document", to_string(read.diagnostics[1]));
		EXPECT_THAT(files_of(read), ElementsAre("index.yaml"));
	}

	TEST(project, shapes_left_to_the_schema) {
		memory_file_system files{};
		files
		    .add("index.yaml", R"(include: [{path: x.yaml}, ~, 7]
defaults: 8
walls: {name: W1}
rooms:
  - name: [a, b]
  - kitchen
models: [a, b]
nodes: {model: x}
unknown: [1]
)")
		    .add("7", "title: seven\n")
		    .add("list.yaml", "- 1\n")
		    .add("empty.yaml", "");
		auto const read = read_project(files, "index.yaml");

		EXPECT_THAT(messages(read), IsEmpty());
		EXPECT_THAT(files_of(read), ElementsAre("7", "index.yaml"));
		EXPECT_TRUE(read.defaults.empty());
		EXPECT_TRUE(read.walls.empty());
		EXPECT_THAT(section(read.rooms, "name"),
		            ElementsAre("=<not a scalar>@index.yaml", "=<not a mapping>@index.yaml"));
		EXPECT_TRUE(read.models.empty());
		EXPECT_TRUE(read.nodes.empty());

		// kept for the schema, though nothing is combined from them
		EXPECT_THAT(files_of(read_project(files, "list.yaml")), ElementsAre("list.yaml"));
		auto const empty = read_project(files, "empty.yaml");
		EXPECT_THAT(files_of(empty), ElementsAre("empty.yaml"));
		EXPECT_THAT(messages(empty), IsEmpty());
	}

	TEST(project, one_document_in_a_stream) {
		memory_file_system files{};
		files.add("index.yaml", R"(%YAML 1.2
---
title: x
...
)");
		auto const read = read_project(files, "index.yaml");
		EXPECT_THAT(messages(read), IsEmpty());
		EXPECT_EQ("x@index.yaml", top(read, "title"));
	}

	TEST(project, byte_order_mark) {
		memory_file_system files{};
		files.add("index.yaml", "\xEF\xBB\xBFtitle: x\n");
		auto const read = read_project(files, "index.yaml");
		EXPECT_THAT(messages(read), IsEmpty());
		EXPECT_EQ("x@index.yaml", top(read, "title"));
	}

	TEST(project, json) {
		memory_file_system files{};
		files.add("index.json", R"({"version": 1, "include": ["walls.json"], "title": "Flat"})")
		    .add("walls.json", R"({"walls": [{"name": "W1", "length": 100}]})");
		auto const read = read_project(files, "index.json");

		EXPECT_THAT(messages(read), IsEmpty());
		EXPECT_EQ("Flat@index.json", top(read, "title"));
		EXPECT_THAT(section(read.walls, "length"), ElementsAre("W1=100@walls.json"));
	}
}  // namespace plans::testing
