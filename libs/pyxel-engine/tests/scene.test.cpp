// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gtest/gtest.h>
#include <array>
#include <numbers>
#include <pyxel/math/glm.hpp>
#include <pyxel/scene.hpp>
#include <pyxel/sun.hpp>
#include <vector>

#ifdef __GNUC__
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wnull-dereference"
#endif
#include <glm/gtc/matrix_transform.hpp>
#ifdef __GNUC__
#pragma GCC diagnostic pop
#endif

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
	}  // namespace
}  // namespace pyxel::testing
