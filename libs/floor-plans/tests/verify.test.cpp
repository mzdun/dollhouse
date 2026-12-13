// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include <plans/project.hpp>
#include <plans/verify.hpp>
#include <string>
#include <string_view>
#include <vector>

namespace plans::testing {
	using ::testing::ElementsAre;
	using ::testing::IsEmpty;

	namespace {
		using namespace std::literals;

		constexpr auto header = R"(version: 1
defaults:
  wall-width: 8
  wall-height: 260
)"sv;

		// the diagnostics added by verify_project(), after those of
		// reading the project
		std::vector<std::string> verify(memory_file_system const& files, std::string_view root = "p/index.yaml"sv) {
			auto read = read_project(files, root);
			auto const before = read.diagnostics.size();
			verify_project(read);

			std::vector<std::string> result{};
			for (auto index = before; index < read.diagnostics.size(); ++index)
				result.push_back(to_string(read.diagnostics[index]));
			return result;
		}

		std::vector<std::string> verify(std::string_view text) {
			memory_file_system files{};
			files.add("p/index.yaml", std::string{header} + std::string{text});
			return verify(files);
		}
	}  // namespace

	TEST(verify, valid_project) {
		EXPECT_THAT(verify(R"(
walls:
  - name: W1
    origin: [0, 0]
    direction: 0
    length: 300
    openings:
      - name: door
        offset: 20
        size: [90, 205]
        model: door
        wires:
          "": lamp
          handle: [lamp/.enabled, door/frame]
  - origin: {from: W1, offset: 30}
    direction: right
    length: 200
    measurement: left
  - name: W3
    origin: {from: W1, side: left}
    direction: -90
    length: 200
rooms:
  - name: kitchen
    touches: [W1]
    avoids: [W3]
    faces:
      W1: {material: paint}
nodes:
  - room: kitchen
    transform:
      - rotate.vert: 90
    children:
      - name: lamp
        model: lamp
        children:
          - model: lamp
cameras:
  - name: entry
    room: kitchen
    offset: [10, 10]
models:
  door: door.glb
  lamp: {file: lamp.glb, transform: [scale: 0.01]}
)"),
		            IsEmpty());
	}

	TEST(verify, files_against_the_schema) {
		memory_file_system files{};
		files.add("p/index.yaml", std::string{header} + "include: [walls.yaml, walls.yaml, empty.yaml]\ntitle: [x]\n");
		files.add("p/walls.yaml", "walls:\n  - origin: [0, 0]\n    direction: 0\n    length: -1\n");
		files.add("p/empty.yaml", "# nothing here\n");
		EXPECT_THAT(verify(files), ElementsAre("p/walls.yaml:4:5: error: `walls[0].length` must be larger than 0",
		                                       "p/index.yaml:6:1: error: `title` must be a string"));
	}

	TEST(verify, bump_map_with_its_depth) {
		memory_file_system files{};
		files.add("p/index.yaml", std::string{header} + R"(materials:
  - {name: a, type: tiles, size: [1, 1], base: a.png, bump map: b.png, max depth: 0.1}
  - {name: b, type: tiles, size: [1, 1], base: a.png, bump map: b.png}
  - {name: c, type: tiles, size: [1, 1], base: a.png, max depth: 0.1}
  - {name: d, type: tiles, size: [1, 1], base: a.png, bump map: b.png, max depth: 0}
)");
		EXPECT_THAT(verify(files),
		            ElementsAre("p/index.yaml:7:5: error: `materials[1]` needs `max depth`",
		                        "p/index.yaml:8:5: error: `materials[2]` needs `bump map`",
		                        "p/index.yaml:9:72: error: `materials[3].max depth` must be larger than 0"));
	}

	TEST(verify, file_of_another_shape) {
		memory_file_system files{};
		files.add("p/index.yaml", "- a\n- b\n");
		EXPECT_THAT(verify(files),
		            ElementsAre("p/index.yaml:1:1: error: the file must be a map",
		                        "p/index.yaml: error: no file of the project gives `version`",
		                        "p/index.yaml: error: no file of the project gives `wall-width` in `defaults`",
		                        "p/index.yaml: error: no file of the project gives `wall-height` in `defaults`"));
	}

	TEST(verify, unreadable_project) {
		memory_file_system files{};
		EXPECT_THAT(verify(files), IsEmpty());
	}

	TEST(verify, required_anywhere) {
		memory_file_system files{};
		files.add("p/index.yaml", "include: [a.yaml, b.yaml]\ndefaults: {wall-height: 250}\n");
		files.add("p/a.yaml", "version: 1\n");
		files.add("p/b.yaml", "title: B\n");
		EXPECT_THAT(verify(files),
		            ElementsAre("p/index.yaml: error: no file of the project gives `wall-width` in `defaults`"));
	}

	TEST(verify, names_of_nodes_and_openings) {
		memory_file_system files{};
		files.add("p/index.yaml", std::string{header} + R"(include: [nodes.yaml]
walls:
  - origin: [0, 0]
    direction: 0
    length: 100
    openings:
      - {name: door, offset: 0, size: [90, 200]}
      - {name: window, offset: 0, size: [90, 200]}
      - {name: window, offset: 0, size: [90, 200]}
rooms:
  - {name: R, touches: [x]}
)");
		files.add("p/nodes.yaml", R"(nodes:
  - room: R
    name: door
    children:
      - name: lamp
      - name: lamp
)");
		EXPECT_THAT(
		    verify(files),
		    ElementsAre("p/index.yaml:13:10: error: the name `window` is already used by the opening at "
		                "p/index.yaml:12:10",
		                "p/nodes.yaml:3:5: error: the name `door` is already used by the opening at "
		                "p/index.yaml:11:10",
		                "p/nodes.yaml:6:9: error: the name `lamp` is already used by the node at p/nodes.yaml:5:9",
		                "p/index.yaml:15:25: error: there is no wall `x`"));
	}

	TEST(verify, missing_references) {
		EXPECT_THAT(
		    verify(R"(walls:
  - name: W1
    origin: {from: W0}
    direction: 0
    length: 100
    openings:
      - {offset: 0, size: [90, 200], model: gate, wires: {"": [ghost, hole/.open]}}
      - {name: hole, offset: 0, size: [90, 200]}
rooms:
  - name: R
    touches: [W1, W2]
    avoids: [W3]
    faces: {W4: {material: paint}}
nodes:
  - room: S
    children:
      - model: lamp
        wires: {switch: nobody/light}
cameras:
  - {name: c, room: T, offset: [0, 0]}
)"),
		    ElementsAre(
		        "p/index.yaml:7:14: error: there is no wall `W0`",
		        "p/index.yaml:11:38: error: there is no model `gate`",
		        "p/index.yaml:11:64: error: there is no node `ghost`",
		        "p/index.yaml:11:71: error: the opening `hole` has no model, so there is nothing to wire to",
		        "p/index.yaml:15:19: error: there is no wall `W2`", "p/index.yaml:16:14: error: there is no wall `W3`",
		        "p/index.yaml:17:13: error: there is no wall `W4`", "p/index.yaml:19:5: error: there is no room `S`",
		        "p/index.yaml:21:9: error: there is no model `lamp`",
		        "p/index.yaml:22:17: error: there is no node `nobody`",
		        "p/index.yaml:24:15: error: there is no room `T`"));
	}

	TEST(verify, walls_in_a_cycle) {
		EXPECT_THAT(verify(R"(walls:
  - name: A
    origin: [0, 0]
    direction: 0
    length: 100
  - name: B
    origin: {from: D}
    direction: right
    length: 100
  - name: C
    origin: {from: B}
    direction: left
    length: 100
  - name: D
    origin: {from: C}
    direction: 90
    length: 100
  - name: E
    origin: {from: C}
    direction: right
    length: 100
    measurement: left
  - name: F
    origin: {from: F}
    direction: 0
    length: 100
)"),
		            ElementsAre("p/index.yaml:11:14: error: the walls start from one another in a cycle: `B` -> `D` -> "
		                        "`C` -> `B`",
		                        "p/index.yaml:28:14: error: the walls start from one another in a cycle: `F` -> `F`"));
	}

	TEST(verify, parallel_walls) {
		// A: 90, B: 0, C: 180 (parallel to B), D: 90, E: 180; then 450 is
		// parallel to A, and -270 to D
		EXPECT_THAT(
		    verify(R"(walls:
  - name: A
    origin: [0, 0]
    direction: 90
    length: 100
  - name: B
    origin: {from: A, side: right}
    direction: left
    length: 100
    measurement: inner
  - name: C
    origin: {from: B, side: left, offset: 10}
    direction: 180
    length: 100
    measurement: right
  - name: D
    origin: {from: C, side: left}
    direction: left
    length: 100
    measurement: left
  - name: E
    origin: {from: D}
    direction: right
    length: 100
  - origin: {from: A}
    direction: 450
    length: 100
    measurement: inner
  - origin: {from: D, side: right}
    direction: -270
    length: 100
  - origin: {from: missing}
    direction: left
    length: 100
    measurement: inner
)"),
		    ElementsAre("p/index.yaml:36:14: error: there is no wall `missing`",
		                "p/index.yaml:19:5: error: this wall lies on the line of `B`, which it starts from, so it "
		                "cannot set `measurement`",
		                "p/index.yaml:16:23: error: this wall lies on the line of `B`, which it starts from, so "
		                "its `origin` cannot set `side`",
		                "p/index.yaml:32:5: error: this wall lies on the line of `A`, which it starts from, so it "
		                "cannot set `measurement`",
		                "p/index.yaml:33:23: error: this wall lies on the line of `D`, which it starts from, so "
		                "its `origin` cannot set `side`"));
	}

	TEST(verify, room_without_a_name) {
		EXPECT_THAT(verify(R"(walls:
  - {name: W, origin: [0, 0], direction: 0, length: 100}
rooms:
  - touches: [W]
)"),
		            ElementsAre("p/index.yaml:8:5: warning: this room has no `name`, so nothing can be placed in it"));
	}
}  // namespace plans::testing
