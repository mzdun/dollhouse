// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gtest/gtest.h>
#include <cstddef>
#include <optional>
#include <pyxel/gfx/loaded_model.hpp>
#include <string>
#include <vector>

namespace pyxel::gfx::testing {
	using namespace math::literals;

	namespace {
		glm::mat4 translate(float x, float y, float z) {
			glm::mat4 result{1.0f};
			result[3] = glm::vec4{x, y, z, 1.0f};
			return result;
		}

		// a quarter turn around +y: x goes to -z
		glm::mat4 quarter_turn_y() {
			glm::mat4 result{1.0f};
			result[0] = glm::vec4{0.0f, 0.0f, -1.0f, 0.0f};
			result[2] = glm::vec4{1.0f, 0.0f, 0.0f, 0.0f};
			return result;
		}

		// root > frame (1 m up) > hinge (0.5 m right) > leaf; the leaf holds
		// a unit cube spanning 0..1 on every axis, and the root a lamp
		loaded_model door() {
			loaded_model::mesh cube{};
			for (auto const x : {0.0f, 1.0f}) {
				for (auto const y : {0.0f, 1.0f}) {
					for (auto const z : {0.0f, 1.0f})
						cube.positions.emplace_back(x, y, z);
				}
			}

			return {
			    .nodes = {{.name = ""},
			              {.parent = 0, .name = "frame", .local = translate(0, 1, 0)},
			              {.parent = 1, .name = "hinge", .local = translate(0.5f, 0, 0)},
			              {.parent = 2, .name = "leaf", .meshes = {0}},
			              {.parent = 0, .name = "lamp", .lights = {0}}},
			    .meshes = {cube},
			    .materials = {{.name = "Material"}},
			    .lights = {{.name = "lamp", .node = 4}},
			};
		}

		// a square of 1 m facing +z, from (x, y) to (x + 1, y + 1), at z
		loaded_model::mesh square(float x, float y, float z, float side = 1.0f) {
			return {
			    .positions = {{x, y, z}, {x + side, y, z}, {x + side, y + side, z}, {x, y + side, z}},
			    .indices = {0, 1, 2, 0, 2, 3},
			};
		}

		// root > leaf > handle, with the wall standing in front of the left
		// edge of the leaf; the handle is in front of the leaf, in its
		// middle; the leaf opens by moving 10 m along +x
		loaded_model wall_and_door() {
			namespace ia = interactions;
			loaded_model model{
			    .nodes = {{.name = ""},
			              {.parent = 0, .name = "leaf", .meshes = {0}},
			              {.parent = 1, .name = "handle", .meshes = {1}},
			              {.parent = 0, .name = "wall", .meshes = {2}}},
			    .meshes = {square(0, 0, 0), square(0.4f, 0.4f, 0.1f, 0.2f), square(-1, 0, 1, 1.2f)},
			    .materials = {{.name = "Material"}},
			};

			ia::geo_active_object const door{
			    .name = "door",
			    .states = {ia::state("closed"), ia::state("opened").transform("leaf", ia::channel::translate_x(10_m))},
			    .actions = {{"Open", "closed", "opened"}},
			};
			ia::geo_active_object const handle{
			    .name = "handle",
			    .states = {ia::state("up"), ia::state("down").transform("handle", ia::channel::rotate_z(-45_deg))},
			    .actions = {{"Press", "up", "down"}, {"Release", "down", "up"}},
			};
			model.resolve(ia::load({door, handle}, {}));
			return model;
		}

		std::vector<interactions::storage> storage_of(loaded_model const& model) {
			std::vector<interactions::storage> result{};
			for (auto const& active : model.objects)
				result.push_back(active.object.storage);
			return result;
		}

		// straight down -z, from 5 m away
		math::ray towards(double x, double y) { return {.origin = {x, y, 5.0}, .direction = {0.0, 0.0, -1.0}}; }

		void expect_vec3(glm::vec3 const& actual, glm::vec3 const& expected) {
			EXPECT_NEAR(actual.x, expected.x, 1e-6);
			EXPECT_NEAR(actual.y, expected.y, 1e-6);
			EXPECT_NEAR(actual.z, expected.z, 1e-6);
		}
	}  // namespace

	TEST(gfx_loaded_model, find_node) {
		auto const model = door();
		EXPECT_EQ(model.find_node("hinge"), 2u);
		EXPECT_EQ(model.find_node("lamp"), 4u);
		EXPECT_EQ(model.find_node("nowhere"), std::nullopt);
	}

	TEST(gfx_loaded_model, world_matrices_follow_the_parents) {
		auto const world = door().world_matrices();
		ASSERT_EQ(world.size(), 5u);
		expect_vec3(world[3][3], {0.5f, 1.0f, 0.0f});
		expect_vec3(world[4][3], {0.0f, 0.0f, 0.0f});
	}

	TEST(gfx_loaded_model, moves_follow_the_local_matrices) {
		auto const model = door();
		std::vector<glm::mat4> moves(model.nodes.size(), glm::mat4{1.0f});
		moves[2] = quarter_turn_y();

		// the hinge turns around its own origin, so the leaf stays at the
		// hinge, and its x axis now points along -z
		auto const world = model.world_matrices(moves);
		expect_vec3(world[3][3], {0.5f, 1.0f, 0.0f});
		expect_vec3(world[3][0], {0.0f, 0.0f, -1.0f});
	}

	TEST(gfx_loaded_model, bounds) {
		auto const model = door();
		auto const still = model.bounds();
		expect_vec3(still.min, {0.5f, 1.0f, 0.0f});
		expect_vec3(still.max, {1.5f, 2.0f, 1.0f});

		std::vector<glm::mat4> moves(model.nodes.size(), glm::mat4{1.0f});
		moves[2] = quarter_turn_y();
		auto const turned = model.bounds(moves);
		expect_vec3(turned.min, {0.5f, 1.0f, -1.0f});
		expect_vec3(turned.max, {1.5f, 2.0f, 0.0f});

		EXPECT_TRUE(loaded_model{}.bounds().empty());
	}

	TEST(gfx_loaded_model, bounds_of_some_nodes) {
		auto const model = wall_and_door();
		std::vector<glm::mat4> moves(model.nodes.size(), glm::mat4{1.0f});

		// the leaf and the handle in front of it, without the wall
		std::vector<size_t> const door{1, 2};
		auto const closed = model.bounds(moves, door);
		expect_vec3(closed.min, {0.0f, 0.0f, 0.0f});
		expect_vec3(closed.max, {1.0f, 1.0f, 0.1f});

		// the handle goes with the leaf it is on
		moves[1] = translate(10, 0, 0);
		std::vector<size_t> const handle{2};
		auto const opened = model.bounds(moves, handle);
		expect_vec3(opened.min, {10.4f, 0.4f, 0.1f});
		expect_vec3(opened.max, {10.6f, 0.6f, 0.1f});

		// nothing, or nothing but the root and a node out of range
		EXPECT_TRUE(model.bounds(moves, {}).empty());
		std::vector<size_t> const meshless{0, 9};
		EXPECT_TRUE(model.bounds(moves, meshless).empty());
	}

	TEST(gfx_loaded_model, move_of_composes_in_the_given_order) {
		namespace ia = interactions;
		auto const point = [](glm::dmat4 const& m, glm::dvec3 const& v) {
			auto const result = m * glm::dvec4{v, 1.0};
			return glm::vec3{result};
		};

		EXPECT_EQ(move_of({}), glm::dmat4{1.0});

		// moved along x first, then turned: the origin stays 1 m along x
		std::vector<ia::group_transformation> const move_then_turn{ia::channel::translate_x(1_m),
		                                                           ia::channel::rotate_y(90_deg)};
		auto const m1 = move_of(move_then_turn);
		expect_vec3(point(m1, {0, 0, 0}), {1, 0, 0});
		expect_vec3(point(m1, {1, 0, 0}), {1, 0, -1});

		// turned first: the move goes along the turned x, that is -z
		std::vector<ia::group_transformation> const turn_then_move{ia::channel::rotate_y(90_deg),
		                                                           ia::channel::translate_x(1_m)};
		expect_vec3(point(move_of(turn_then_move), {0, 0, 0}), {0, 0, -1});

		// rotate: [x, y, z] is rotate.x, rotate.y and rotate.z, in this order
		std::vector<ia::group_transformation> const all{ia::channel::rotate(90_deg, 90_deg, 0_deg)};
		std::vector<ia::group_transformation> const each{ia::channel::rotate_x(90_deg), ia::channel::rotate_y(90_deg)};
		auto const lhs = move_of(all);
		auto const rhs = move_of(each);
		for (glm::length_t column = 0; column < 4; ++column)
			expect_vec3(glm::vec3{lhs[column]}, glm::vec3{rhs[column]});

		std::vector<ia::group_transformation> const scaled{ia::channel::scale_y(2), ia::channel::scale(3, 1, 4)};
		expect_vec3(point(move_of(scaled), {1, 1, 1}), {3, 2, 4});

		std::vector<ia::group_transformation> const moved{ia::channel::translate(offset{1_m, 2_m, 3_m})};
		expect_vec3(point(move_of(moved), {0, 0, 0}), {1, 2, 3});
	}

	TEST(gfx_loaded_model, moves_of_settled_objects) {
		namespace ia = interactions;
		auto model = door();
		ia::geo_active_object const swing{
		    .name = "swing",
		    .states = {ia::state("closed"), ia::state("opened").transform("hinge", ia::channel::rotate_y(90_deg))},
		    .actions = {{"Open", "closed", "opened"}},
		};
		ia::geo_active_object const lift{
		    .name = "lift",
		    .states = {ia::state("down"), ia::state("up").transform("hinge", ia::channel::translate_x(1_m))},
		    .actions = {{"Lift", "down", "up"}},
		};
		std::vector<std::string> const light_names{"lamp"};
		model.resolve(ia::load({swing, lift}, light_names));
		ASSERT_EQ(model.objects.size(), 3u);

		auto const starting = model.start_states();
		EXPECT_EQ(starting, (std::vector<std::optional<size_t>>{0u, 0u, std::nullopt}));
		for (auto const& move : model.moves(starting))
			EXPECT_EQ(move, glm::dmat4{1.0});

		// M = M(swing) · M(lift): the lift moves along the turned x, -z
		std::vector<std::optional<size_t>> const settled{1u, 1u, std::nullopt};
		auto const moves = model.moves(settled);
		ASSERT_EQ(moves.size(), model.nodes.size());
		auto const origin = moves[2] * glm::dvec4{0, 0, 0, 1};
		expect_vec3(glm::vec3{origin}, {0, 0, -1});
		EXPECT_EQ(moves[3], glm::dmat4{1.0});

		// unknown states and missing entries move nothing
		std::vector<std::optional<size_t>> const unknown{7u};
		for (auto const& move : model.moves(unknown))
			EXPECT_EQ(move, glm::dmat4{1.0});
	}

	TEST(gfx_loaded_model, moves_of_stored_channels) {
		namespace ia = interactions;
		auto model = door();
		ia::geo_active_object const swing{
		    .name = "swing",
		    .states = {ia::state("closed"), ia::state("opened").transform("hinge", ia::channel::rotate_y(90_deg))},
		    .actions = {{"Open", "closed", "opened"}},
		};
		ia::geo_active_object const lift{
		    .name = "lift",
		    .states = {ia::state("down"), ia::state("up").transform("hinge", ia::channel::translate_x(1_m))},
		    .actions = {{"Lift", "down", "up"}},
		};
		std::vector<std::string> const light_names{"lamp"};
		model.resolve(ia::load({swing, lift}, light_names));
		ASSERT_EQ(model.objects.size(), 3u);

		std::vector<ia::storage> storage{};
		for (auto const& active : model.objects)
			storage.push_back(active.object.storage);
		for (auto const& move : model.moves(storage))
			EXPECT_EQ(move, glm::dmat4{1.0});

		// the stored values move the nodes, whatever the state says
		for (auto& stored : storage) {
			if (!stored.state) continue;
			auto const& object = model.objects[static_cast<size_t>(&stored - storage.data())].object;
			stored.channels.groups = object.states[1].values.groups;
		}
		auto const moves = model.moves(storage);
		ASSERT_EQ(moves.size(), model.nodes.size());
		auto const origin = moves[2] * glm::dvec4{0, 0, 0, 1};
		expect_vec3(glm::vec3{origin}, {0, 0, -1});
		EXPECT_EQ(moves, model.moves(std::vector<std::optional<size_t>>{1u, 1u, std::nullopt}));

		// missing entries move nothing
		storage.resize(1);
		auto const swung = model.moves(storage);
		expect_vec3(glm::vec3{swung[2] * glm::dvec4{0, 0, 0, 1}}, {0, 0, 0});
		expect_vec3(glm::vec3{swung[2] * glm::dvec4{1, 0, 0, 1}}, {0, 0, -1});
	}

	TEST(gfx_loaded_model, objects_find_their_nodes_and_lights) {
		auto model = door();
		interactions::geo_active_object const swing{
		    .name = "swing",
		    .states = {interactions::state("closed"), interactions::state("opened")
		                                                  .transform("hinge", interactions::channel::rotate_y(rad(1)))
		                                                  .transform("gone", interactions::channel::rotate_y(rad(1)))},
		    .actions = {{"Open", "closed", "opened"}},
		};
		std::vector<std::string> const light_names{"lamp"};
		model.resolve(interactions::load({swing}, light_names));

		ASSERT_EQ(model.objects.size(), 2u);
		auto const& geo = model.objects[0];
		EXPECT_EQ(geo.object.name, "swing");
		ASSERT_EQ(geo.nodes.size(), geo.object.groups.size());
		for (size_t index = 0; index < geo.nodes.size(); ++index) {
			auto const& group = geo.object.groups[index].group;
			EXPECT_EQ(geo.nodes[index], group == "hinge" ? std::optional<size_t>{2u} : std::nullopt) << group;
		}
		EXPECT_EQ(geo.light, std::nullopt);

		auto const& lamp = model.objects[1];
		EXPECT_EQ(lamp.object.kind, interactions::object_kind::light);
		EXPECT_EQ(lamp.nodes, std::vector<std::optional<size_t>>{});
		EXPECT_EQ(lamp.light, 0u);
		EXPECT_EQ(lamp.glowing, std::vector<std::optional<size_t>>{});
	}

	// root > frame > hinge > leaf, root > lamp; `lamp` makes `hinge` and
	// `gone` glow, `ceiling` (no light of the model) makes `frame` glow
	TEST(gfx_loaded_model, glow_factors) {
		auto model = door();
		std::vector<std::string> const light_names{"lamp"};
		model.resolve(interactions::load({interactions::geo_active_object{.name = "swing"},
		                                  interactions::light_active_object{.name = "lamp", .glows = {"hinge", "gone"}},
		                                  interactions::light_active_object{.name = "ceiling", .glows = {"frame"}}},
		                                 light_names));

		ASSERT_EQ(model.objects.size(), 3u);
		EXPECT_EQ(model.objects[1].glowing, (std::vector<std::optional<size_t>>{2u, std::nullopt}));
		EXPECT_EQ(model.objects[2].glowing, (std::vector<std::optional<size_t>>{1u}));

		// fully on by default; nodes no light reaches keep 1
		EXPECT_EQ(model.glow_factors(), (std::vector<float>{1, 1, 1, 1, 1}));

		// the geometry-based object's entry is not used; the hinge and the
		// leaf below it take the larger of the two lights
		std::vector<double> const factors{0.0, 0.25, 0.5};
		EXPECT_EQ(model.glow_factors(factors), (std::vector<float>{1, 0.5f, 0.5f, 0.5f, 1}));

		std::vector<double> const lamp_brighter{0.0, 0.75, 0.0};
		EXPECT_EQ(model.glow_factors(lamp_brighter), (std::vector<float>{1, 0, 0.75f, 0.75f, 1}));

		// a missing entry is fully on
		std::vector<double> const only_lamp{0.0, 0.0};
		EXPECT_EQ(model.glow_factors(only_lamp), (std::vector<float>{1, 1, 1, 1, 1}));
	}

	TEST(gfx_loaded_model, aim_at_highlighted_groups) {
		auto const model = wall_and_door();
		auto storage = storage_of(model);

		auto const leaf = model.aim(towards(0.8, 0.8), storage);
		ASSERT_TRUE(leaf);
		EXPECT_EQ(leaf->object, 0u);
		EXPECT_EQ(leaf->node, 1u);
		EXPECT_DOUBLE_EQ(leaf->t, 5.0);

		// the handle is the group nearest to its own node
		auto const handle = model.aim(towards(0.5, 0.5), storage);
		ASSERT_TRUE(handle);
		EXPECT_EQ(handle->object, 1u);
		EXPECT_EQ(handle->node, 2u);
		EXPECT_NEAR(handle->t, 4.9, 1e-6);

		// with no actions in the current state, the handle belongs to the
		// leaf, as any other part of it
		storage[1].state = std::nullopt;
		auto const unhandled = model.aim(towards(0.5, 0.5), storage);
		ASSERT_TRUE(unhandled);
		EXPECT_EQ(unhandled->object, 0u);
		EXPECT_EQ(unhandled->node, 2u);
	}

	TEST(gfx_loaded_model, aim_misses) {
		auto const model = wall_and_door();
		auto storage = storage_of(model);

		// past the door
		EXPECT_FALSE(model.aim(towards(1.5, 0.5), storage));
		// the wall hides the door, and is not an object
		EXPECT_FALSE(model.aim(towards(0.1, 0.5), storage));
		// no storage, no highlights
		EXPECT_FALSE(model.aim(towards(0.8, 0.8), {}));

		// the opened door has no actions, so no highlights, and it is not
		// there anymore
		storage[0].state = 1;
		storage[0].channels.groups = model.objects[0].object.states[1].values.groups;
		EXPECT_FALSE(model.aim(towards(0.8, 0.8), storage));
	}

	TEST(gfx_loaded_model, aim_follows_the_moves) {
		auto const model = wall_and_door();
		auto storage = storage_of(model);

		// halfway through opening, still in a state with highlights
		storage[0].channels.groups = {{interactions::channel::translate_x(math::meters_f{5.0})}};
		EXPECT_FALSE(model.aim(towards(0.8, 0.8), storage));
		auto const moved = model.aim(towards(5.8, 0.8), storage);
		ASSERT_TRUE(moved);
		EXPECT_EQ(moved->object, 0u);
	}

	TEST(gfx_loaded_model, highlighted_nodes) {
		auto const model = wall_and_door();
		auto storage = storage_of(model);

		// the leaf, with the handle below it
		EXPECT_EQ(model.highlighted_nodes(0, storage[0]), (std::vector<size_t>{1, 2}));
		EXPECT_EQ(model.highlighted_nodes(1, storage[1]), (std::vector<size_t>{2}));

		// no actions in the opened state, no current state, no object
		storage[0].state = 1;
		EXPECT_TRUE(model.highlighted_nodes(0, storage[0]).empty());
		storage[0].state = std::nullopt;
		EXPECT_TRUE(model.highlighted_nodes(0, storage[0]).empty());
		EXPECT_TRUE(model.highlighted_nodes(5, storage[1]).empty());
	}

	TEST(gfx_loaded_model, parts_of_another_model_go_past_its_own) {
		loaded_model house{
		    .nodes = {{.name = "walls", .meshes = {0}}},
		    .meshes = {square(0, 0, 0)},
		    .materials = {{.name = "walls"}},
		    .images = {{.name = "bricks"}},
		};
		auto part = door();
		part.images = {{.name = "oak"}};
		part.materials[0].base_color_texture = loaded_model::texture{.image = 0};
		part.materials[0].normal_texture = loaded_model::texture{.image = 0};

		auto const at = house.add_parts(part);
		EXPECT_EQ(at, (loaded_model::parts{.meshes = 1, .materials = 1, .images = 1}));
		ASSERT_EQ(house.meshes.size(), 2u);
		EXPECT_EQ(house.meshes[1].material, 1u);
		ASSERT_EQ(house.materials.size(), 2u);
		EXPECT_EQ(house.materials[1].base_color_texture->image, 1u);
		EXPECT_EQ(house.materials[1].normal_texture->image, 1u);
		EXPECT_FALSE(house.materials[1].emissive_texture);
		ASSERT_EQ(house.images.size(), 2u);
		EXPECT_EQ(house.images[1].name, "oak");
		// the parts alone, no nodes yet
		EXPECT_EQ(house.nodes.size(), 1u);
	}

	TEST(gfx_loaded_model, each_placed_copy_has_nodes_and_lights_of_its_own) {
		loaded_model house{.nodes = {{.name = "walls"}}};
		auto const part = door();
		auto const at = house.add_parts(part);
		auto const first = house.place(part, at, translate(10, 0, 0), "front door");
		auto const second = house.place(part, at, translate(20, 0, 0), "back door");
		EXPECT_EQ(first, 1u);
		EXPECT_EQ(second, 7u);

		ASSERT_EQ(house.nodes.size(), 1u + 2u * 6u);
		EXPECT_EQ(house.nodes[first].name, "front door");
		EXPECT_EQ(house.nodes[first].parent, 0u);
		// the root of the door, then its frame, under it
		EXPECT_EQ(house.nodes[first + 1].parent, first);
		EXPECT_EQ(house.nodes[first + 2].parent, first + 1);
		EXPECT_EQ(house.nodes[second + 4].name, "leaf");
		EXPECT_EQ(house.nodes[second + 4].meshes, (std::vector<size_t>{0}));
		for (size_t index = 1; index < house.nodes.size(); ++index) {
			EXPECT_LT(*house.nodes[index].parent, index) << index;
		}

		// the leaf: 20 m along x, then 1 m up and 0.5 m right
		auto const world = house.world_matrices();
		expect_vec3(glm::vec3{world[second + 4][3]}, {20.5f, 1.0f, 0.0f});
		expect_vec3(glm::vec3{world[first + 4][3]}, {10.5f, 1.0f, 0.0f});

		ASSERT_EQ(house.lights.size(), 2u);
		EXPECT_EQ(house.lights[0].node, first + 5);
		EXPECT_EQ(house.lights[1].node, second + 5);
		EXPECT_EQ(house.nodes[second + 5].lights, (std::vector<size_t>{1}));
	}

	TEST(gfx_loaded_model, placed_copies_move_on_their_own) {
		loaded_model house{};
		auto const part = wall_and_door();
		auto const at = house.add_parts(part);
		house.place(part, at, glm::mat4{1.0f}, "one");
		house.place(part, at, glm::mat4{1.0f}, "two");
		// an empty root, given to a model with no nodes
		EXPECT_EQ(house.nodes[0].name, "");
		EXPECT_EQ(house.nodes[0].parent, std::nullopt);

		ASSERT_EQ(house.objects.size(), 4u);
		// the leaf of the second copy: after the root and the first copy,
		// the child of the root placing it, then its own root
		EXPECT_EQ(house.objects[2].nodes, (std::vector<std::optional<size_t>>{8u}));
		EXPECT_EQ(house.nodes[8].name, "leaf");
		EXPECT_EQ(house.objects[0].nodes, (std::vector<std::optional<size_t>>{3u}));

		// the second door opened, the first one left closed
		auto const moves = house.moves(std::vector<std::optional<size_t>>{0, 0, 1, 0});
		EXPECT_EQ(moves[3], glm::dmat4{1.0});
		EXPECT_EQ(moves[8][3], (glm::dvec4{10.0, 0.0, 0.0, 1.0}));
	}
}  // namespace pyxel::gfx::testing
