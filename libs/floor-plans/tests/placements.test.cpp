// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gtest/gtest.h>
#include <functional>
#include <map>
#include <optional>
#include <plans/placements.hpp>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace plans::testing {
	using namespace std::literals;

	namespace {
		constexpr float near = 1e-5f;

		void expect_near(glm::vec4 const& actual, glm::vec4 const& expected) {
			for (int index = 0; index < 4; ++index) {
				EXPECT_NEAR(actual[index], expected[index], near) << "[" << index << "]";
			}
		}

		glm::vec4 moved(glm::mat4 const& matrix, glm::vec3 const& point) { return matrix * glm::vec4{point, 1.0f}; }

		// a lone wall 20 cm wide, along `degrees`, from (0, 0), with one
		// opening 100 cm wide, 50 cm from the start of its right side
		blueprint with_door(double degrees, opening door, std::map<std::string, model, std::less<>> models = {}) {
			door.offset = as_cm(50);
			door.width = as_cm(100);
			door.height = as_cm(200);
			wall lone{.name = "lone", .origin = point_2d{}, .direction = as_deg(degrees), .length = as_cm(300)};
			lone.openings.push_back(std::move(door));

			blueprint result{};
			result.settings.defaults.wall_width = as_cm(20);
			result.settings.defaults.wall_height = as_cm(250);
			result.floor_plan.walls = {std::move(lone)};
			if (models.empty()) models.emplace("door", model{.name = "door"});
			result.floor_plan.models = std::move(models);
			return result;
		}

		std::vector<placement> placed(blueprint const& project) {
			return opening_placements(project, lay_out(project));
		}
	}  // namespace

	TEST(placements, translation_in_meters) {
		auto const matrix =
		    matrix_of({translation{.x = as_cm(100), .y = as_cm(200), .vert = as_cm(50)}, translation{.x = as_cm(-50)}});
		expect_near(moved(matrix, {}), {0.5f, 0.5f, 2.0f, 1.0f});
	}

	TEST(placements, rotations_turn_clockwise_on_the_plan) {
		// vert: the plan's x turns towards its y, which is +Z
		expect_near(moved(matrix_of({rotation{.vert = as_deg(90)}}), {1, 0, 0}), {0, 0, 1, 1});
		// x: up turns towards -Z, the top of the screen
		expect_near(moved(matrix_of({rotation{.x = as_deg(90)}}), {0, 1, 0}), {0, 0, -1, 1});
		// y: the plan's x turns down
		expect_near(moved(matrix_of({rotation{.y = as_deg(90)}}), {1, 0, 0}), {0, -1, 0, 1});
		// in the order of x, y and vert
		auto const all = matrix_of({rotation{.x = as_deg(90), .y = as_deg(90), .vert = as_deg(90)}});
		auto const each =
		    matrix_of({rotation{.x = as_deg(90)}, rotation{.y = as_deg(90)}, rotation{.vert = as_deg(90)}});
		for (int column = 0; column < 4; ++column) {
			expect_near(all[column], each[column]);
		}
	}

	TEST(placements, scale_along_the_axes_of_the_plan) {
		auto const matrix = matrix_of({scaling{.x = 2.0, .y = 3.0, .vert = 4.0}});
		expect_near(moved(matrix, {1, 1, 1}), {2, 4, 3, 1});
	}

	TEST(placements, each_step_on_top_of_the_ones_before) {
		// moved by a meter, then scaled, so the scale acts first
		auto const matrix = matrix_of({translation{.x = as_cm(100)}, scaling{.x = 2.0}});
		expect_near(moved(matrix, {1, 0, 0}), {3, 0, 0, 1});
	}

	TEST(placements, door_in_the_middle_of_its_opening) {
		auto const result = placed(with_door(0, {.name = "front", .model = "door"}));
		ASSERT_EQ(result.size(), 1u);
		EXPECT_EQ(result[0].name, "front");
		EXPECT_EQ(result[0].model, "door");
		// along the wall, with +Z on its right side, which is down the
		// screen for a wall along X
		expect_near(result[0].matrix[0], {1, 0, 0, 0});
		expect_near(result[0].matrix[1], {0, 1, 0, 0});
		expect_near(result[0].matrix[2], {0, 0, 1, 0});
		expect_near(result[0].matrix[3], {1.0f, 0.0f, 0.0f, 1.0f});
	}

	TEST(placements, door_along_a_turned_wall_raised_by_its_elevation) {
		auto const result = placed(with_door(90, {.elevation = as_cm(80), .model = "door"}));
		ASSERT_EQ(result.size(), 1u);
		EXPECT_EQ(result[0].name, "");
		// the wall goes down the screen, along +Z, with its right side
		// towards -X
		expect_near(result[0].matrix[0], {0, 0, 1, 0});
		expect_near(result[0].matrix[2], {-1, 0, 0, 0});
		expect_near(result[0].matrix[3], {0.0f, 0.8f, 1.0f, 1.0f});
	}

	TEST(placements, left_side_turns_the_model_around) {
		auto const result = placed(with_door(0, {.model = "door", .side = wall_side::left}));
		ASSERT_EQ(result.size(), 1u);
		expect_near(result[0].matrix[0], {-1, 0, 0, 0});
		expect_near(result[0].matrix[1], {0, 1, 0, 0});
		expect_near(result[0].matrix[2], {0, 0, -1, 0});
		expect_near(result[0].matrix[3], {1.0f, 0.0f, 0.0f, 1.0f});
	}

	TEST(placements, opening_to_the_right_mirrors_the_model) {
		auto const right = placed(with_door(0, {.model = "door", .opens = opening::direction::to_right}));
		ASSERT_EQ(right.size(), 1u);
		expect_near(right[0].matrix[0], {-1, 0, 0, 0});
		expect_near(right[0].matrix[2], {0, 0, 1, 0});

		// turned around, then mirrored back along the wall
		auto const both =
		    placed(with_door(0, {.model = "door", .side = wall_side::left, .opens = opening::direction::to_right}));
		ASSERT_EQ(both.size(), 1u);
		expect_near(both[0].matrix[0], {1, 0, 0, 0});
		expect_near(both[0].matrix[2], {0, 0, -1, 0});
	}

	TEST(placements, setup_acts_on_the_model_first) {
		std::map<std::string, model, std::less<>> models{};
		models.emplace("door", model{.name = "door", .setup = {scaling{.x = 0.01, .y = 0.01, .vert = 0.01}}});
		auto const result = placed(with_door(90, {.model = "door"}, std::move(models)));
		ASSERT_EQ(result.size(), 1u);
		// a centimeter of the model along its X goes a centimeter along
		// the wall, from the middle of the opening
		expect_near(moved(result[0].matrix, {1, 0, 0}), {0.0f, 0.0f, 1.01f, 1.0f});
	}

	TEST(placements, openings_keep_their_wires) {
		std::vector<wire> const wires{{.output = {.object = "bell"}, .inputs = {{.node = "chime"}}}};
		auto const result = placed(with_door(0, {.name = "front", .model = "door", .wires = wires}));
		ASSERT_EQ(result.size(), 1u);
		EXPECT_EQ(result[0].wires, wires);
	}

	TEST(placements, openings_without_a_known_model_are_left_out) {
		EXPECT_TRUE(placed(with_door(0, {.name = "hole"})).empty());
		EXPECT_TRUE(placed(with_door(0, {.model = "missing"})).empty());
	}

	namespace {
		wall at(std::string name, double x, double y, double degrees) {
			return {.name = std::move(name),
			        .origin = point_2d{.x = as_cm(x), .y = as_cm(y)},
			        .direction = as_deg(degrees),
			        .length = as_cm(220)};
		}

		// a room with the floor from (10, 10) to (190, 190), inside walls
		// 20 cm wide, holding the given nodes, and a model named "chair",
		// lifted by its setup by 10 cm
		blueprint with_nodes(std::vector<node> nodes) {
			blueprint result{};
			result.settings.defaults.wall_width = as_cm(20);
			result.settings.defaults.wall_height = as_cm(250);
			result.floor_plan.walls = {
			    at("north", -10, 0, 0),
			    at("east", 200, -10, 90),
			    at("south", 210, 200, 180),
			    at("west", 0, 210, 270),
			};
			result.floor_plan.rooms = {{.name = "room", .touches = {"north"}}};
			result.floor_plan.models.emplace("chair",
			                                 model{.name = "chair", .setup = {translation{.vert = as_cm(10)}}});
			result.floor_plan.nodes = std::move(nodes);
			return result;
		}

		std::vector<placement> nodes_of(blueprint const& project) { return node_placements(project, lay_out(project)); }

		node top(transform_list transform, std::vector<node> children) {
			return {.room = "room", .transform = std::move(transform), .children = std::move(children)};
		}

		node chair(std::string name, transform_list transform = {}, std::vector<node> children = {}) {
			return {.name = std::move(name),
			        .transform = std::move(transform),
			        .children = std::move(children),
			        .model = "chair"};
		}
	}  // namespace

	TEST(placements, nodes_start_at_the_top_left_corner_of_the_floor) {
		auto const result = nodes_of(with_nodes({top({}, {chair("a")})}));
		ASSERT_EQ(result.size(), 1u);
		EXPECT_EQ(result[0].name, "a"sv);
		EXPECT_EQ(result[0].room, "room"sv);
		EXPECT_EQ(result[0].model, "chair"sv);
		// with the setup of the model lifting it
		expect_near(moved(result[0].matrix, {}), {0.1f, 0.1f, 0.1f, 1.0f});
	}

	TEST(placements, turned_nodes_start_at_the_next_corners) {
		struct expected {
			double degrees;
			glm::vec4 corner;
			glm::vec4 along_x;
		};
		for (auto const& [degrees, corner, along_x] : {
		         expected{90, {1.9f, 0.1f, 0.1f, 1}, {1.9f, 0.1f, 1.1f, 1}},
		         expected{180, {1.9f, 0.1f, 1.9f, 1}, {0.9f, 0.1f, 1.9f, 1}},
		         expected{270, {0.1f, 0.1f, 1.9f, 1}, {0.1f, 0.1f, 0.9f, 1}},
		         expected{-90, {0.1f, 0.1f, 1.9f, 1}, {0.1f, 0.1f, 0.9f, 1}},
		         expected{360, {0.1f, 0.1f, 0.1f, 1}, {1.1f, 0.1f, 0.1f, 1}},
		     }) {
			SCOPED_TRACE(degrees);
			auto const result = nodes_of(with_nodes({top({rotation{.vert = as_deg(degrees)}}, {chair("a")})}));
			ASSERT_EQ(result.size(), 1u);
			expect_near(moved(result[0].matrix, {}), corner);
			// the x of the model runs along the wall the corner starts
			expect_near(moved(result[0].matrix, {1, 0, 0}), along_x);
		}
	}

	TEST(placements, the_turns_of_a_top_level_node_add_up) {
		auto const result = nodes_of(with_nodes({top(
		    {rotation{.vert = as_deg(90)}, rotation{.vert = as_deg(90)}, translation{.x = as_cm(20)}}, {chair("a")})}));
		ASSERT_EQ(result.size(), 1u);
		// the bottom-right corner, moved 20 cm along the south wall
		expect_near(moved(result[0].matrix, {}), {1.7f, 0.1f, 1.9f, 1.0f});
	}

	TEST(placements, children_move_with_their_parents) {
		auto const result = nodes_of(with_nodes(
		    {top({translation{.x = as_cm(50)}},
		         {chair("a", {translation{.y = as_cm(30)}}, {chair("b", {translation{.vert = as_cm(70)}})})})}));
		ASSERT_EQ(result.size(), 2u);
		EXPECT_EQ(result[0].name, "a"sv);
		EXPECT_EQ(result[1].name, "b"sv);
		expect_near(moved(result[0].matrix, {}), {0.6f, 0.1f, 0.4f, 1.0f});
		// the setup of the parent's model does not lift its children
		expect_near(moved(result[1].matrix, {}), {0.6f, 0.8f, 0.4f, 1.0f});
	}

	TEST(placements, nodes_without_a_model_only_move_their_children) {
		auto const result = nodes_of(with_nodes(
		    {top({}, {node{.name = "group", .transform = {translation{.x = as_cm(40)}}, .children = {chair("a")}}})}));
		ASSERT_EQ(result.size(), 1u);
		EXPECT_EQ(result[0].name, "a"sv);
		expect_near(moved(result[0].matrix, {}), {0.5f, 0.1f, 0.1f, 1.0f});
	}

	TEST(placements, nodes_keep_their_wires) {
		std::vector<wire> const wires{{.output = {.slot = "enabled"}, .inputs = {{.node = "b"}}}};
		auto wired = chair("a");
		wired.wires = wires;
		auto const result = nodes_of(with_nodes({top({}, {wired, chair("b")})}));
		ASSERT_EQ(result.size(), 2u);
		EXPECT_EQ(result[0].wires, wires);
		EXPECT_TRUE(result[1].wires.empty());
	}

	TEST(placements, nodes_out_of_a_known_room_are_left_out) {
		auto missing = top({}, {chair("a")});
		missing.room = "missing";
		auto nowhere = top({}, {chair("b")});
		nowhere.room.reset();
		auto unknown = top({}, {chair("c")});
		unknown.children.front().model = "missing";
		EXPECT_TRUE(nodes_of(with_nodes({missing, nowhere, unknown})).empty());
	}
}  // namespace plans::testing
