// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gtest/gtest.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <optional>
#include <pyxel/math/glm.hpp>
#include <pyxel/math/glm_ext.hpp>
#include <pyxel/scene.hpp>
#include <pyxel/sun.hpp>
#include <vector>

namespace pyxel::testing {
	namespace {
		void expect_near(glm::vec3 const& actual, glm::vec3 const& expected, float tolerance = 1e-5f) {
			EXPECT_NEAR(actual.x, expected.x, tolerance);
			EXPECT_NEAR(actual.y, expected.y, tolerance);
			EXPECT_NEAR(actual.z, expected.z, tolerance);
		}

		gfx::loaded_model two_nodes() {
			gfx::loaded_model model{};
			model.meshes.resize(3);
			model.nodes.push_back({.name = "root", .meshes = {0}});
			model.nodes.push_back({
			    .parent = 0,
			    .name = "child",
			    .local = glm::translate(glm::mat4{1.0f}, glm::vec3{1, 2, 3}),
			    .meshes = {2, 7, 1},  // 7 is not in the model
			});
			model.nodes.push_back({.parent = 1, .name = "empty"});
			return model;
		}

		TEST(draw_list, every_mesh_of_every_node) {
			auto const draws = draw_list(two_nodes());
			ASSERT_EQ(draws.size(), 3u);
			EXPECT_EQ(draws[0].mesh, 0u);
			EXPECT_EQ(draws[1].mesh, 2u);
			EXPECT_EQ(draws[2].mesh, 1u);
			EXPECT_EQ(draws[0].node, 0u);
			EXPECT_EQ(draws[1].node, 1u);
			EXPECT_EQ(draws[2].node, 1u);
			EXPECT_EQ(draws[0].world_from_model, glm::mat4{1.0f});
			expect_near(glm::vec3{draws[1].world_from_model[3]}, {1, 2, 3});
			EXPECT_EQ(draws[1].world_from_model, draws[2].world_from_model);
		}

		TEST(draw_list, follows_the_moves) {
			auto const model = two_nodes();
			std::vector<glm::mat4> const moves{
			    glm::translate(glm::mat4{1.0f}, glm::vec3{10, 0, 0}),
			    glm::mat4{1.0f},
			    glm::mat4{1.0f},
			};
			auto const draws = draw_list(model, moves);
			ASSERT_EQ(draws.size(), 3u);
			expect_near(glm::vec3{draws[0].world_from_model[3]}, {10, 0, 0});
			expect_near(glm::vec3{draws[1].world_from_model[3]}, {11, 2, 3});
		}

		TEST(draw_list, glows_with_its_node) {
			EXPECT_EQ(draw_list(two_nodes())[0].glow, 1.0f);

			std::vector<float> const glows{0.25f, 0.5f, 0.75f};
			auto const draws = draw_list(two_nodes(), {}, glows);
			ASSERT_EQ(draws.size(), 3u);
			EXPECT_EQ(draws[0].glow, 0.25f);
			EXPECT_EQ(draws[1].glow, 0.5f);
			EXPECT_EQ(draws[2].glow, 0.5f);

			// a node past the end glows with 1
			std::vector<float> const only_root{0.0f};
			EXPECT_EQ(draw_list(two_nodes(), {}, only_root)[1].glow, 1.0f);
		}

		TEST(draw_list, empty_model) { EXPECT_TRUE(draw_list(gfx::loaded_model{}).empty()); }

		TEST(draw_list, of_a_single_model) {
			for (auto const& draw : draw_list(two_nodes()))
				EXPECT_EQ(draw.model, 0u);
		}

		TEST(place_draws, placement_comes_first) {
			auto draws = draw_list(two_nodes());
			// a mirror along x, moved 10 m up
			auto const placement =
			    glm::scale(glm::translate(glm::mat4{1.0f}, glm::vec3{0, 10, 0}), glm::vec3{-1, 1, 1});
			place_draws(draws, placement, 4);
			ASSERT_EQ(draws.size(), 3u);
			for (auto const& draw : draws) {
				EXPECT_EQ(draw.model, 4u);
				EXPECT_EQ(draw.normal_from_model, normal_matrix(draw.world_from_model));
			}
			expect_near(glm::vec3{draws[0].world_from_model[3]}, {0, 10, 0});
			expect_near(glm::vec3{draws[1].world_from_model[3]}, {-1, 12, 3});
			// the meshes and the nodes stay
			EXPECT_EQ(draws[1].mesh, 2u);
			EXPECT_EQ(draws[1].node, 1u);
		}

		TEST(normal_matrix, rotation_stays) {
			auto const world = glm::rotate(glm::mat4{1.0f}, 0.7f, glm::normalize(glm::vec3{1, 2, 3}));
			auto const normal = normal_matrix(glm::translate(world, glm::vec3{5, 6, 7}));
			for (int column = 0; column < 3; ++column)
				expect_near(glm::vec3{normal[column]}, glm::vec3{world[column]});
			expect_near(glm::vec3{normal[3]}, {});
		}

		TEST(normal_matrix, keeps_normals_perpendicular_under_a_squash) {
			// a slope x + y = 0 squashed to half its height: its normal must
			// stay perpendicular to the squashed surface
			auto const world = glm::scale(glm::mat4{1.0f}, glm::vec3{1.0f, 0.5f, 1.0f});
			glm::vec3 const along{1.0f, -1.0f, 0.0f};
			glm::vec3 const normal{1.0f, 1.0f, 0.0f};
			auto const moved_along = glm::vec3{world * glm::vec4{along, 0.0f}};
			auto const moved_normal = glm::vec3{normal_matrix(world) * glm::vec4{normal, 0.0f}};
			EXPECT_NEAR(glm::dot(moved_along, moved_normal), 0.0f, 1e-6f);
		}

		TEST(normal_matrix, singular_matrix_is_kept) {
			auto const flat = glm::scale(glm::mat4{1.0f}, glm::vec3{1.0f, 0.0f, 1.0f});
			EXPECT_EQ(normal_matrix(flat), flat);
		}

		TEST(lighting, linear_rgb) {
			expect_near(linear_rgb(gfx::rgb(255, 255, 255)), {1, 1, 1});
			expect_near(linear_rgb(gfx::rgb(0, 0, 0)), {0, 0, 0});
			// sRGB 50% grey is about 21.4% linear
			expect_near(linear_rgb(gfx::rgb(128, 128, 128)), glm::vec3{0.2158605f}, 1e-4f);
			// the linear segment near black
			expect_near(linear_rgb(gfx::rgb(10, 0, 0)), {10.0f / 255.0f / 12.92f, 0, 0});
		}

		TEST(lighting, of_the_default_sun) {
			auto const light = lighting_of(sun{});
			expect_near(light.towards_sun, sun{}.towards);
			expect_near(light.sun_illuminance, {1, 1, 1});
			expect_near(light.ambient_illuminance, glm::vec3{0.2f});
			EXPECT_EQ(light.exposure, 1.0f);
			EXPECT_EQ(light.tone, tone_map::neutral);
			// an emissive 1 as bright as white facing the sun of 1 lux
			EXPECT_FLOAT_EQ(light.emissive_luminance, std::numbers::inv_pi_v<float>);
		}

		TEST(lighting, of_a_colored_sun) {
			sun source{.towards = {0, 2, 0}};
			source.light.color = gfx::rgb(255, 128, 0);
			source.light.intensity = 3.0f;
			source.ambient = 0.5f;
			auto const light = lighting_of(source, 0.25f);
			expect_near(light.towards_sun, {0, 1, 0});
			expect_near(light.sun_illuminance, {3.0f, 3.0f * 0.2158605f, 0.0f}, 1e-4f);
			expect_near(light.ambient_illuminance, light.sun_illuminance * 0.5f);
			EXPECT_EQ(light.exposure, 0.25f);
		}

		// a lamp, a quarter turn around x at (1, 2, 3), shining up, with a
		// light of each type in it
		gfx::loaded_model lamps() {
			gfx::loaded_model model{};
			model.nodes.push_back({.name = "root"});
			auto const at = glm::translate(glm::mat4{1.0f}, glm::vec3{1, 2, 3});
			model.nodes.push_back({
			    .parent = 0,
			    .name = "lamp",
			    .local = glm::rotate(at, std::numbers::pi_v<float> / 2, glm::vec3{1, 0, 0}),
			});
			auto const pi = std::numbers::pi_v<float>;
			model.lights = {
			    {.name = "spot",
			     .node = 1,
			     .type = gfx::light_type::spot,
			     .color = {2, 4, 6},
			     .range = 5.0f,
			     .inner_cone = pi / 6,
			     .outer_cone = pi / 3},
			    {.name = "point", .node = 1, .type = gfx::light_type::point, .color = {1, 1, 1}},
			    {.name = "sun", .node = 1, .type = gfx::light_type::directional, .color = {3, 3, 3}},
			    {.name = "panel", .node = 1, .type = gfx::light_type::area},
			    {.name = "nowhere", .node = 7},  // no such node
			};
			return model;
		}

		TEST(punctual_lights, placed_by_their_nodes) {
			auto const lights = punctual_lights(lamps());
			ASSERT_EQ(lights.size(), 3u);

			auto const& spot = lights[0];
			EXPECT_FALSE(spot.directional);
			expect_near(spot.position, {1, 2, 3});
			// -z, turned a quarter around x
			expect_near(spot.direction, {0, 1, 0});
			expect_near(spot.intensity, {2, 4, 6});
			EXPECT_EQ(spot.range, 5.0f);

			EXPECT_EQ(lights[1].range, std::nullopt);
			EXPECT_FALSE(lights[1].directional);
			EXPECT_TRUE(lights[2].directional);
			expect_near(lights[2].direction, {0, 1, 0});
		}

		TEST(punctual_lights, spot_cone) {
			auto const lights = punctual_lights(lamps());
			ASSERT_FALSE(lights.empty());
			auto const& spot = lights[0];
			auto const reaching = [&spot](float degrees) {
				auto const cosine = std::cos(degrees * std::numbers::pi_v<float> / 180.0f);
				auto const value = std::clamp(cosine * spot.cone_scale + spot.cone_offset, 0.0f, 1.0f);
				return value * value;
			};
			// the same as the cone of gfx::light
			gfx::light const reference{.cone = {.inner_angle = gfx::deg(30), .outer_angle = gfx::deg(60)}};
			for (auto const degrees : {0.0f, 20.0f, 30.0f, 45.0f, 59.0f, 60.0f, 80.0f})
				EXPECT_NEAR(reaching(degrees), reference.cone.at(gfx::deg(degrees)), 1e-4f) << degrees;

			// the other lights shine everywhere
			EXPECT_EQ(lights[1].cone_scale, 0.0f);
			EXPECT_EQ(lights[1].cone_offset, 1.0f);
		}

		TEST(punctual_lights, follow_the_moves) {
			std::vector<glm::mat4> const moves{glm::translate(glm::mat4{1.0f}, glm::vec3{10, 0, 0}), glm::mat4{1.0f}};
			auto const lights = punctual_lights(lamps(), moves);
			ASSERT_FALSE(lights.empty());
			expect_near(lights[0].position, {11, 2, 3});
		}

		TEST(punctual_lights, with_the_factor_of_their_source) {
			auto model = lamps();
			// a geometry-based object, then the light source of the spot
			model.objects.resize(2);
			model.objects[1].object.kind = gfx::interactions::object_kind::light;
			model.objects[1].light = 0;

			std::vector<double> const half{0.0, 0.5};
			auto lights = punctual_lights(model, {}, half);
			ASSERT_EQ(lights.size(), 3u);
			expect_near(lights[0].intensity, {1, 2, 3});
			// a light no source describes is fully on
			expect_near(lights[1].intensity, {1, 1, 1});

			// switched off: left out
			std::vector<double> const off{1.0, 0.0};
			lights = punctual_lights(model, {}, off);
			ASSERT_EQ(lights.size(), 2u);
			expect_near(lights[0].intensity, {1, 1, 1});

			// past the end of the factors: fully on
			lights = punctual_lights(model, {}, {});
			ASSERT_EQ(lights.size(), 3u);
			expect_near(lights[0].intensity, {2, 4, 6});
		}

		TEST(punctual_lights, empty_model) { EXPECT_TRUE(punctual_lights(gfx::loaded_model{}).empty()); }

		// the lamp of lamps(), with area lights of each shape in it
		gfx::loaded_model panels() {
			auto model = lamps();
			auto const pi = std::numbers::pi_v<float>;
			model.lights = {
			    {.name = "strip",
			     .node = 1,
			     .type = gfx::light_type::area,
			     .color = {4, 8, 12},
			     .range = 3.0f,
			     .shape = gfx::area_shape::rectangle,
			     .width = 2.0f,
			     .height = 0.5f,
			     .spread = pi},
			    {.name = "tile",
			     .node = 1,
			     .type = gfx::light_type::area,
			     .color = {1, 1, 1},
			     .shape = gfx::area_shape::square,
			     .width = 0.5f,
			     .height = 7.0f,  // not used by squares
			     .spread = pi / 2},
			    {.name = "plate",
			     .node = 1,
			     .type = gfx::light_type::area,
			     .color = {1, 1, 1},
			     .shape = gfx::area_shape::disk,
			     .width = 2.0f,
			     .spread = pi},
			    {.name = "bulb", .node = 1, .type = gfx::light_type::point},
			    {.name = "flat", .node = 1, .type = gfx::light_type::area, .width = 0.0f, .spread = pi},
			    {.name = "nowhere", .node = 7, .type = gfx::light_type::area, .width = 1.0f},
			};
			return model;
		}

		TEST(area_lights, placed_by_their_nodes) {
			auto const lights = area_lights(panels());
			ASSERT_EQ(lights.size(), 3u);

			auto const& strip = lights[0];
			expect_near(strip.center, {1, 2, 3});
			// the lamp turns a quarter around x: y goes to z, -z to y
			expect_near(strip.half_width, {1, 0, 0});
			expect_near(strip.half_height, {0, 0, 0.25f});
			expect_near(strip.direction, {0, 1, 0});
			EXPECT_FALSE(strip.ellipse);
			EXPECT_EQ(strip.range, 3.0f);
			EXPECT_NEAR(strip.cos_half_spread, 0.0f, 1e-6f);

			// a square takes its width for the height, too
			auto const& tile = lights[1];
			expect_near(tile.half_height, {0, 0, 0.25f});
			EXPECT_NEAR(tile.cos_half_spread, std::cos(std::numbers::pi_v<float> / 4), 1e-6f);
			EXPECT_EQ(tile.range, std::nullopt);

			EXPECT_TRUE(lights[2].ellipse);
			expect_near(lights[2].half_height, {0, 0, 1});
		}

		TEST(area_lights, intensity_spread_over_the_surface) {
			auto const lights = area_lights(panels());
			ASSERT_EQ(lights.size(), 3u);
			// 2 m by 0.5 m
			expect_near(lights[0].radiance, {4, 8, 12});
			// 0.5 m by 0.5 m
			expect_near(lights[1].radiance, glm::vec3{4});
			// a disk 2 m across
			expect_near(lights[2].radiance, glm::vec3{1 / std::numbers::pi_v<float>});
		}

		TEST(area_lights, scaled_with_their_nodes) {
			std::vector<glm::mat4> const moves{glm::scale(glm::mat4{1.0f}, glm::vec3{2.0f}), glm::mat4{1.0f}};
			auto const lights = area_lights(panels(), moves);
			ASSERT_EQ(lights.size(), 3u);
			expect_near(lights[0].center, {2, 4, 6});
			expect_near(lights[0].half_width, {2, 0, 0});
			// the same intensity, over four times the surface
			expect_near(lights[0].radiance, {1, 2, 3});
		}

		TEST(area_lights, with_the_factor_of_their_source) {
			auto model = panels();
			model.objects.resize(1);
			model.objects[0].object.kind = gfx::interactions::object_kind::light;
			model.objects[0].light = 0;

			std::vector<double> const half{0.5};
			auto lights = area_lights(model, {}, half);
			ASSERT_EQ(lights.size(), 3u);
			expect_near(lights[0].radiance, {2, 4, 6});

			std::vector<double> const off{0.0};
			lights = area_lights(model, {}, off);
			ASSERT_EQ(lights.size(), 2u);
			EXPECT_TRUE(lights[1].ellipse);
		}

		TEST(area_lights, punctual_lights_leave_them_out) {
			auto const lights = punctual_lights(panels());
			ASSERT_EQ(lights.size(), 1u);
			EXPECT_FALSE(lights[0].directional);
		}

		TEST(area_lights, empty_model) { EXPECT_TRUE(area_lights(gfx::loaded_model{}).empty()); }

		// a mirror along x, turned a quarter around y and moved 10 m up
		glm::mat4 placed_aside() {
			auto const moved = glm::translate(glm::mat4{1.0f}, glm::vec3{0, 10, 0});
			auto const turned = glm::rotate(moved, std::numbers::pi_v<float> / 2, glm::vec3{0, 1, 0});
			return glm::scale(turned, glm::vec3{-1, 1, 1});
		}

		TEST(place_lights, punctual_placement_comes_first) {
			auto const placement = placed_aside();
			auto const lights = place_lights(punctual_lights(lamps()), placement);
			ASSERT_EQ(lights.size(), 3u);
			// (1, 2, 3) mirrored to (-1, 2, 3), turned to (3, 2, 1), then up
			expect_near(lights[0].position, {3, 12, 1});
			expect_near(lights[0].direction, {0, 1, 0});
			// what the placement does not move stays
			expect_near(lights[0].intensity, {2, 4, 6});
			EXPECT_EQ(lights[0].range, 5.0f);
		}

		TEST(place_lights, punctual_the_same_as_a_move_of_the_root) {
			auto const placement = placed_aside();
			std::vector<glm::mat4> const moves{placement, glm::mat4{1.0f}};
			auto const placed = place_lights(punctual_lights(lamps()), placement);
			auto const moved = punctual_lights(lamps(), moves);
			ASSERT_EQ(placed.size(), moved.size());
			for (size_t index = 0; index < placed.size(); ++index) {
				expect_near(placed[index].position, moved[index].position);
				expect_near(placed[index].direction, moved[index].direction);
			}
		}

		TEST(place_lights, area_the_same_as_a_move_of_the_root) {
			auto const placement = glm::scale(placed_aside(), glm::vec3{2, 3, 0.5f});
			std::vector<glm::mat4> const moves{placement, glm::mat4{1.0f}};
			auto const placed = place_lights(area_lights(panels()), placement);
			auto const moved = area_lights(panels(), moves);
			ASSERT_EQ(placed.size(), 3u);
			ASSERT_EQ(placed.size(), moved.size());
			for (size_t index = 0; index < placed.size(); ++index) {
				expect_near(placed[index].center, moved[index].center, 1e-4f);
				expect_near(placed[index].half_width, moved[index].half_width, 1e-4f);
				expect_near(placed[index].half_height, moved[index].half_height, 1e-4f);
				expect_near(placed[index].direction, moved[index].direction);
				expect_near(placed[index].radiance, moved[index].radiance);
				EXPECT_EQ(placed[index].ellipse, moved[index].ellipse);
				EXPECT_EQ(placed[index].range, moved[index].range);
				EXPECT_EQ(placed[index].cos_half_spread, moved[index].cos_half_spread);
			}
		}

		TEST(place_lights, nothing_left_is_left_out) {
			// shining up, from a panel lying flat in x and z
			std::vector<punctual_light> const bulbs{{.direction = {0, 1, 0}},
			                                        {.directional = true, .direction = {0, 1, 0}}};
			std::vector<area_light> const tiles{{
			    .half_width = {0.5f, 0, 0},
			    .half_height = {0, 0, 0.5f},
			    .direction = {0, 1, 0},
			    .radiance = glm::vec3{1},
			}};

			// squashed to nothing along the direction; the panel keeps its
			// surface, but not the side it shines to
			auto const flat = glm::scale(glm::mat4{1.0f}, glm::vec3{1, 0, 1});
			EXPECT_TRUE(place_lights(bulbs, flat).empty());
			EXPECT_TRUE(place_lights(tiles, flat).empty());

			// no width left; the punctual lights need none
			auto const thin = glm::scale(glm::mat4{1.0f}, glm::vec3{0, 1, 1});
			EXPECT_TRUE(place_lights(tiles, thin).empty());
			EXPECT_EQ(place_lights(bulbs, thin).size(), 2u);

			// half the width: the same intensity over half the surface
			auto const narrow = place_lights(tiles, glm::scale(glm::mat4{1.0f}, glm::vec3{0.5f, 1, 1}));
			ASSERT_EQ(narrow.size(), 1u);
			expect_near(narrow[0].radiance, glm::vec3{2});
		}

		// the lamps, with the spot described by a light source, after a
		// geometry-based object
		gfx::loaded_model switched_lamps() {
			auto model = lamps();
			model.objects.resize(2);
			model.objects[1].object.kind = gfx::interactions::object_kind::light;
			model.objects[1].light = 0;
			return model;
		}

		TEST(light_factors, one_per_object) {
			auto const model = switched_lamps();
			std::vector<gfx::interactions::storage> storage(2);
			storage[1].light = 0.25;
			EXPECT_EQ(light_factors(model, storage), (std::vector{1.0, 0.25}));
			// past the end of the storage: fully on
			EXPECT_EQ(light_factors(model, {}), (std::vector{1.0, 1.0}));
			EXPECT_TRUE(light_factors(gfx::loaded_model{}, storage).empty());
		}

		TEST(pose, with_no_storage_as_the_model_has_it) {
			auto model = switched_lamps();
			model.meshes.resize(1);
			model.nodes[1].meshes = {0};
			auto const posed = pose(model);
			EXPECT_EQ(posed.draws, draw_list(model));
			EXPECT_EQ(posed.lights, punctual_lights(model));
			EXPECT_EQ(posed.area_lights, area_lights(model));
		}

		TEST(pose, lights_with_their_sources) {
			auto const model = switched_lamps();
			std::vector<gfx::interactions::storage> storage(2);
			storage[1].light = 0.5;
			auto posed = pose(model, storage);
			ASSERT_EQ(posed.lights.size(), 3u);
			expect_near(posed.lights[0].intensity, {1, 2, 3});

			storage[1].light = 0.0;
			posed = pose(model, storage);
			ASSERT_EQ(posed.lights.size(), 2u);
			expect_near(posed.lights[0].intensity, {1, 1, 1});
		}

		// a square of 1 m facing +z, from (0, 0) to (1, 1), at z
		gfx::loaded_model::mesh square(float z) {
			return {
			    .positions = {{0, 0, z}, {1, 0, z}, {1, 1, z}, {0, 1, z}},
			    .indices = {0, 1, 2, 0, 2, 3},
			};
		}

		// a square in the group of an active object, which highlights it
		gfx::loaded_model button() {
			namespace ia = gfx::interactions;
			gfx::loaded_model model{
			    .nodes = {{.name = ""}, {.parent = 0, .name = "face", .meshes = {0}}},
			    .meshes = {square(0)},
			};
			ia::geo_active_object const press{
			    .name = "press",
			    .states = {ia::state("up"),
			               ia::state("down").transform("face", ia::channel::translate_z(math::meters_f{-0.01}))},
			    .actions = {{"Press", "up", "down"}, {"Release", "down", "up"}},
			};
			model.resolve(ia::load({press}, {}));
			return model;
		}

		// a square of no object
		gfx::loaded_model pane() { return {.nodes = {{.name = "", .meshes = {0}}}, .meshes = {square(0)}}; }

		std::vector<gfx::interactions::storage> storage_of(gfx::loaded_model const& model) {
			std::vector<gfx::interactions::storage> result{};
			for (auto const& active : model.objects)
				result.push_back(active.object.storage);
			return result;
		}

		glm::mat4 moved_to(float x, float y, float z) { return glm::translate(glm::mat4{1.0f}, glm::vec3{x, y, z}); }

		// down -z, from 10 m away
		math::ray down_to(double x, double y) { return {.origin = {x, y, 10.0}, .direction = {0.0, 0.0, -1.0}}; }

		TEST(aim, at_the_placed_object) {
			auto const model = button();
			auto const storage = storage_of(model);
			std::vector<placed_model> const placed{
			    {.model = &model, .placement = moved_to(0, 0, 0), .storage = storage},
			    {.model = &model, .placement = moved_to(5, 0, 2), .storage = storage},
			};

			auto const first = aim(placed, down_to(0.5, 0.5));
			ASSERT_TRUE(first);
			EXPECT_EQ(first->placement, 0u);
			EXPECT_EQ(first->object, 0u);
			EXPECT_EQ(first->node, 1u);
			EXPECT_DOUBLE_EQ(first->t, 10.0);

			auto const second = aim(placed, down_to(5.5, 0.5));
			ASSERT_TRUE(second);
			EXPECT_EQ(second->placement, 1u);
			EXPECT_DOUBLE_EQ(second->t, 8.0);

			EXPECT_FALSE(aim(placed, down_to(3, 0.5)));
		}

		TEST(aim, the_nearest_of_the_models) {
			auto const model = button();
			auto const storage = storage_of(model);
			// one button over the other, the upper one placed second
			std::vector<placed_model> const placed{
			    {.model = &model, .placement = moved_to(0, 0, 0), .storage = storage},
			    {.model = &model, .placement = moved_to(0, 0, 1), .storage = storage},
			};
			auto const aimed = aim(placed, down_to(0.5, 0.5));
			ASSERT_TRUE(aimed);
			EXPECT_EQ(aimed->placement, 1u);
		}

		TEST(aim, hidden_by_a_surface_of_no_object) {
			auto const model = button();
			auto const glass = pane();
			auto const storage = storage_of(model);
			std::vector<placed_model> placed{
			    {.model = &glass, .placement = moved_to(0, 0, 1)},
			    {.model = &model, .storage = storage},
			};
			EXPECT_FALSE(aim(placed, down_to(0.5, 0.5)));

			// behind the button, the pane hides nothing
			placed[0].placement = moved_to(0, 0, -1);
			EXPECT_TRUE(aim(placed, down_to(0.5, 0.5)));

			// with no storage, the button is no object, and hides the pane
			placed[1].storage = {};
			EXPECT_FALSE(aim(placed, down_to(0.5, 0.5)));
		}

		TEST(aim, skips_flattened_and_missing_models) {
			auto const model = button();
			auto const storage = storage_of(model);
			std::vector<placed_model> const placed{
			    {.model = nullptr},
			    {.model = &model, .placement = glm::scale(glm::mat4{1.0f}, glm::vec3{1, 1, 0}), .storage = storage},
			};
			EXPECT_FALSE(aim(placed, down_to(0.5, 0.5)));
			EXPECT_FALSE(aim({}, down_to(0.5, 0.5)));
		}
	}  // namespace
}  // namespace pyxel::testing
