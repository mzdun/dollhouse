// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include <filesystem>
#include <format>
#include <optional>
#include <plans/floor_plan.hpp>
#include <plans/project.hpp>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace plans::testing {
	using ::testing::ElementsAre;
	using ::testing::IsEmpty;

	namespace {
		using namespace std::literals;

		loaded_floor_plan read(memory_file_system const& files) {
			auto const project = read_project(files, "p/index.yaml"sv);
			return read_floor_plan(project, read_materials(project));
		}

		loaded_floor_plan read(std::string_view text) {
			memory_file_system files{};
			files.add("p/index.yaml", std::string{text});
			return read(files);
		}

		std::filesystem::path normal(std::string_view path) { return std::filesystem::path{path}.lexically_normal(); }

		std::vector<std::string> names_of(std::vector<wall> const& walls) {
			std::vector<std::string> result{};
			for (auto const& item : walls)
				result.push_back(item.name);
			return result;
		}
	}  // namespace

	TEST(floor_plan, empty) {
		auto const result = read("version: 1\n"sv);
		EXPECT_THAT(result.walls, IsEmpty());
		EXPECT_THAT(result.rooms, IsEmpty());
		EXPECT_THAT(result.models, IsEmpty());
		EXPECT_THAT(result.nodes, IsEmpty());
		ASSERT_NE(result.materials, nullptr);
	}

	TEST(floor_plan, walls) {
		auto const result = read(R"(walls:
- name: W123
  direction: 90
  origin: [180.2, 0]
  length: 368.3
  width: 18

- direction: right
  origin:
    from: W123
    side: right
    offset: 30
    anchor: left
  length: 400
  measurement: right
  height: 200

- name: knife
  origin: {from: W123}
  direction: 180
  length: 100
  invisible: true
)"sv);

		ASSERT_EQ(result.walls.size(), 3u);

		auto const& first = result.walls[0];
		EXPECT_EQ(first.name, "W123"s);
		EXPECT_EQ(first.where.line, 2u);
		EXPECT_EQ(first.origin, (std::variant<point_2d, wall_reference>(point_2d{180.2_cm, 0.0_cm})));
		EXPECT_EQ(first.direction, (std::variant<angle, wall_side>{90.0_deg}));
		EXPECT_EQ(first.length, 368.3_cm);
		EXPECT_EQ(first.measurement, measurement_line::inner);
		EXPECT_EQ(first.width, 18.0_cm);
		EXPECT_EQ(first.height, std::nullopt);
		EXPECT_FALSE(first.invisible);

		auto const& second = result.walls[1];
		EXPECT_EQ(second.name, ""s);
		EXPECT_EQ(
		    second.origin,
		    (std::variant<point_2d, wall_reference>{wall_reference{
		        .from = "W123"s, .side = wall_side::right, .offset = 30.0_cm, .anchor = measurement_line::left}}));
		EXPECT_EQ(second.direction, (std::variant<angle, wall_side>{wall_side::right}));
		EXPECT_EQ(second.measurement, measurement_line::right);
		EXPECT_EQ(second.width, std::nullopt);
		EXPECT_EQ(second.height, 200.0_cm);

		auto const& knife = result.walls[2];
		EXPECT_EQ(knife.origin,
		          (std::variant<point_2d, wall_reference>{wall_reference{.from = "W123"s, .offset = 0.0_cm}}));
		EXPECT_TRUE(knife.invisible);
	}

	TEST(floor_plan, walls_of_wrong_shape) {
		auto const result = read(R"(walls:
- {name: no origin, direction: 0, length: 1}
- {name: no direction, origin: [0, 0], length: 1}
- {name: no length, origin: [0, 0], direction: 0}
- {name: flat, origin: [0, 0], direction: 0, length: 0}
- {name: up, origin: [0, 0], direction: up, length: 1}
- {name: no from, origin: {side: left}, direction: 0, length: 1}
- {name: bad side, origin: {from: x, side: up}, direction: 0, length: 1}
- {name: bad anchor, origin: {from: x, anchor: outer}, direction: 0, length: 1}
- {name: short origin, origin: [0], direction: 0, length: 1}
- name: valid
  origin: [0, 0]
  direction: 0
  length: 1
  measurement: outer
  width: -1
  invisible: yes please
)"sv);
		EXPECT_THAT(names_of(result.walls), ElementsAre("valid"s));
		// the optional properties of a wrong shape: their defaults
		auto const& valid = result.walls.front();
		EXPECT_EQ(valid.measurement, measurement_line::inner);
		EXPECT_EQ(valid.width, std::nullopt);
		EXPECT_FALSE(valid.invisible);
	}

	TEST(floor_plan, openings_and_wires) {
		auto const result = read(R"(walls:
- origin: [0, 0]
  direction: 0
  length: 400
  openings:
    - name: bathroom door
      offset: 60
      size: [92, 207]
      model: bathroom
      opens: to-right
      side: left
      state: closed
      wires:
        "": lamp
        handle: [lamp/.enabled, door/frame]
        knob.turned: lamp/bulb.intensity
    - offset: 220
      measured-side: left
      size: [115, 215]
      elevation: 15
    - name: no size
      offset: 0
    - offset: 0
      size: [1, 1]
      wires:
        a.b.c: lamp
        a: lamp/x.y.z
        b: [lamp, /x]
        c: lamp/
        d: []
        e: lamp/.
        f: lamp/a
)"sv);

		ASSERT_EQ(result.walls.size(), 1u);
		auto const& openings = result.walls.front().openings;
		ASSERT_EQ(openings.size(), 3u);

		auto const& door = openings[0];
		EXPECT_EQ(door.name, "bathroom door"s);
		EXPECT_EQ(door.where.line, 6u);
		EXPECT_EQ(door.offset, 60.0_cm);
		EXPECT_EQ(door.measured_side, std::nullopt);
		EXPECT_EQ(door.width, 92.0_cm);
		EXPECT_EQ(door.height, 207.0_cm);
		EXPECT_EQ(door.elevation, 0.0_cm);
		EXPECT_EQ(door.model, "bathroom"s);
		EXPECT_EQ(door.side, wall_side::left);
		EXPECT_EQ(door.opens, opening::direction::to_right);
		EXPECT_EQ(door.state, "closed"s);

		ASSERT_EQ(door.wires.size(), 3u);
		EXPECT_EQ(door.wires[0].output, slot_name{});
		ASSERT_EQ(door.wires[0].inputs.size(), 1u);
		EXPECT_EQ(door.wires[0].inputs[0].node, "lamp"s);
		EXPECT_EQ(door.wires[0].inputs[0].input, slot_name{});

		EXPECT_EQ(door.wires[1].output, slot_name{.object = "handle"s});
		ASSERT_EQ(door.wires[1].inputs.size(), 2u);
		EXPECT_EQ(door.wires[1].inputs[0].node, "lamp"s);
		EXPECT_EQ(door.wires[1].inputs[0].input, (slot_name{.slot = "enabled"s}));
		EXPECT_EQ(door.wires[1].inputs[1].node, "door"s);
		EXPECT_EQ(door.wires[1].inputs[1].input, slot_name{.object = "frame"s});

		EXPECT_EQ(door.wires[2].output, (slot_name{.object = "knob"s, .slot = "turned"s}));

		// a wire is equal to its copy only
		auto changed = door.wires[1];
		EXPECT_EQ(changed, door.wires[1]);
		changed.inputs[1].node = "window"s;
		EXPECT_NE(changed, door.wires[1]);
		EXPECT_NE(changed.inputs[1], door.wires[1].inputs[1]);
		EXPECT_EQ(changed.inputs[0], door.wires[1].inputs[0]);
		ASSERT_EQ(door.wires[2].inputs.size(), 1u);
		EXPECT_EQ(door.wires[2].inputs[0].input, (slot_name{.object = "bulb"s, .slot = "intensity"s}));

		auto const& window = openings[1];
		EXPECT_EQ(window.name, ""s);
		EXPECT_EQ(window.measured_side, wall_side::left);
		EXPECT_EQ(window.elevation, 15.0_cm);
		EXPECT_EQ(window.model, std::nullopt);
		EXPECT_EQ(window.side, wall_side::right);
		EXPECT_EQ(window.opens, opening::direction::to_left);

		// only `f` is a wire
		auto const& wrong = openings[2].wires;
		ASSERT_EQ(wrong.size(), 1u);
		EXPECT_EQ(wrong[0].output, slot_name{.object = "f"s});
		EXPECT_EQ(wrong[0].inputs[0].input, slot_name{.object = "a"s});
	}

	TEST(floor_plan, rooms) {
		auto const result = read(R"(rooms:
  - name: bathroom
    touches: [W123, W124, W130]
    materials:
      floor: gray tiles
      walls: white tiles
    plinth: none
  - name: living room
    touches: [W124]
    avoids: [W130]
    molding:
      profile: [[6, 1], [0, 6]]
      material: white paint
    faces:
      W125:
        material: red brick
        plinth: none
      W126:
        molding: {profile: [2, 3]}
  - name: no touches
    avoids: [W1]
  - name: empty touches
    touches: []
)"sv);

		ASSERT_EQ(result.rooms.size(), 2u);

		auto const& bathroom = result.rooms[0];
		EXPECT_EQ(bathroom.name, "bathroom"s);
		EXPECT_THAT(bathroom.touches, ElementsAre("W123"s, "W124"s, "W130"s));
		EXPECT_THAT(bathroom.avoids, IsEmpty());
		EXPECT_EQ(bathroom.materials, (face_materials{.floor = "gray tiles"s, .walls = "white tiles"s}));
		EXPECT_EQ(bathroom.plinth.use, strip_override::mode::none);
		EXPECT_EQ(bathroom.molding.use, strip_override::mode::inherit);
		EXPECT_THAT(bathroom.faces, IsEmpty());

		auto const& living = result.rooms[1];
		EXPECT_THAT(living.avoids, ElementsAre("W130"s));
		EXPECT_EQ(living.plinth.use, strip_override::mode::inherit);
		EXPECT_EQ(living.molding, (strip_override{.use = strip_override::mode::own,
		                                          .own = {.profile = {{6_cm, 0_cm}, {6_cm, 1_cm}, {0_cm, 6_cm}},
		                                                  .material = "white paint"s}}));
		ASSERT_EQ(living.faces.size(), 2u);
		EXPECT_EQ(living.faces.at("W125"),
		          (face_override{.material = "red brick"s, .plinth = {.use = strip_override::mode::none}}));
		EXPECT_EQ(living.faces.at("W126"),
		          (face_override{.molding = {.use = strip_override::mode::own,
		                                     .own = {.profile = {{2_cm, 0_cm}, {2_cm, 3_cm}, {0_cm, 3_cm}}}}}));
	}

	TEST(floor_plan, models) {
		memory_file_system files{};
		files.add("p/index.yaml", "include: [furniture/models.yaml]\n").add("p/furniture/models.yaml", R"(models:
  chair: models/chair.glb
  wardrobe:
    file: models\wardrobe.obj
    transform:
      - scale: 0.01
      - rotate.x: -90
  sideboard:
    file: ../sideboard.glb
    transform: []
  no transform:
    file: models/a.glb
  absolute: /models/a.glb
  bad setup:
    file: models/a.glb
    transform: [{spin: 1}]
)");

		auto const result = read(files);
		ASSERT_EQ(result.models.size(), 3u);

		auto const& chair = result.models.at("chair");
		EXPECT_EQ(chair.name, "chair"s);
		EXPECT_EQ(chair.file.path, normal("p/furniture/models/chair.glb"));
		EXPECT_THAT(chair.setup, IsEmpty());

		auto const& wardrobe = result.models.at("wardrobe");
		EXPECT_EQ(wardrobe.file.path, normal("p/furniture/models/wardrobe.obj"));
		EXPECT_THAT(wardrobe.setup, ElementsAre(transform_step{scaling{.x = 0.01, .y = 0.01, .vert = 0.01}},
		                                        transform_step{rotation{.x = -90_deg}}));

		EXPECT_EQ(result.models.at("sideboard").file.path, normal("p/sideboard.glb"));
	}

	TEST(floor_plan, transforms) {
		auto const result = read(R"(nodes:
  - room: R1
    transform:
      - translate: {pos: [200, 300], vert: 90}
      - translate: {vert: 5}
      - translate: [100, 200]
      - translate.x: 1
      - translate.y: 2
      - translate.vert: 3
      - rotate: {x: 20, vert: 90}
      - rotate.x: 4
      - rotate.y: 5
      - rotate.vert: 6
      - scale: 2
      - scale: {y: 0.5}
      - scale: [2, 0.5]
      - scale.x: 7
      - scale.y: 8
      - scale.vert: 9
)"sv);

		ASSERT_EQ(result.nodes.size(), 1u);
		EXPECT_THAT(
		    result.nodes.front().transform,
		    ElementsAre(transform_step{translation{.x = 200_cm, .y = 300_cm, .vert = 90_cm}},
		                transform_step{translation{.vert = 5_cm}},
		                transform_step{translation{.x = 100_cm, .y = 200_cm}}, transform_step{translation{.x = 1_cm}},
		                transform_step{translation{.y = 2_cm}}, transform_step{translation{.vert = 3_cm}},
		                transform_step{rotation{.x = 20_deg, .vert = 90_deg}}, transform_step{rotation{.x = 4_deg}},
		                transform_step{rotation{.y = 5_deg}}, transform_step{rotation{.vert = 6_deg}},
		                transform_step{scaling{.x = 2.0, .y = 2.0, .vert = 2.0}}, transform_step{scaling{.y = 0.5}},
		                transform_step{scaling{.x = 2.0, .y = 0.5}}, transform_step{scaling{.x = 7.0}},
		                transform_step{scaling{.y = 8.0}}, transform_step{scaling{.vert = 9.0}}));
	}

	TEST(floor_plan, transforms_of_wrong_shape) {
		for (auto const text : {
		         "[{translate: 1}]"sv,
		         "[{translate: {}}]"sv,
		         "[{translate: {pos: [1]}}]"sv,
		         "[{translate: {x: 1}}]"sv,
		         "[{rotate: 90}]"sv,
		         "[{rotate: {z: 1}}]"sv,
		         "[{rotate: {}}]"sv,
		         "[{scale: [1, 2, 3]}]"sv,
		         "[{scale.x: big}]"sv,
		         "[{translate.x: 1, translate.y: 2}]"sv,
		         "[{}]"sv,
		         "{translate.x: 1}"sv,
		     }) {
			SCOPED_TRACE(text);
			auto const result = read(std::format("nodes:\n  - room: R1\n    transform: {}\n", text));
			EXPECT_THAT(result.nodes, IsEmpty());
		}
	}

	TEST(floor_plan, nodes) {
		memory_file_system files{};
		files
		    .add("p/index.yaml", R"(include: [more.yaml]
nodes:
  - room: dining room
    children:
      - transform: [{translate.x: 10}]
        children:
          - name: dining room door
            model: door
            state: ajar
          - name: switch
            model: light switch
            wires:
              "": lamp
          - name: a/b
            model: lamp
          - transform: [{spin: 1}]
)")
		    .add("p/more.yaml", R"(nodes:
  - name: hall
    room: hall
)");

		auto const result = read(files);
		ASSERT_EQ(result.nodes.size(), 2u);

		// the included file first
		EXPECT_EQ(result.nodes[0].name, "hall"s);
		EXPECT_EQ(result.nodes[0].room, "hall"s);
		EXPECT_EQ(result.nodes[0].where.file, std::filesystem::path{"p/more.yaml"});

		auto const& dining = result.nodes[1];
		EXPECT_EQ(dining.name, ""s);
		EXPECT_EQ(dining.room, "dining room"s);
		EXPECT_THAT(dining.transform, IsEmpty());
		ASSERT_EQ(dining.children.size(), 1u);

		auto const& group = dining.children.front();
		EXPECT_EQ(group.room, std::nullopt);
		EXPECT_THAT(group.transform, ElementsAre(transform_step{translation{.x = 10_cm}}));
		// the node with a wrong transform is left out
		ASSERT_EQ(group.children.size(), 3u);

		auto const& door = group.children[0];
		EXPECT_EQ(door.name, "dining room door"s);
		EXPECT_EQ(door.model, "door"s);
		EXPECT_EQ(door.state, "ajar"s);
		EXPECT_THAT(door.wires, IsEmpty());

		auto const& light_switch = group.children[1];
		ASSERT_EQ(light_switch.wires.size(), 1u);
		EXPECT_EQ(light_switch.wires[0].inputs[0].node, "lamp"s);

		// a name with a slash is no node name
		EXPECT_EQ(group.children[2].name, ""s);
		EXPECT_EQ(group.children[2].model, "lamp"s);
	}

	TEST(floor_plan, materials_are_shared) {
		memory_file_system files{};
		files.add("p/index.yaml", "materials: [{name: white, type: paint, color: '#ffffff'}]\n");
		auto const project = read_project(files, "p/index.yaml"sv);
		auto const materials = read_materials(project);
		auto const result = read_floor_plan(project, materials);
		EXPECT_EQ(result.materials, materials);
		EXPECT_NE(read_floor_plan(project, nullptr).materials, nullptr);
	}
}  // namespace plans::testing
