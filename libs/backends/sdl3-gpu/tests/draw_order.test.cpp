// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gtest/gtest.h>
#include <draw_order.hpp>
#include <pyxel/camera.hpp>
#include <pyxel/math/glm_ext.hpp>
#include <span>
#include <vector>

namespace pyxel::sdl3::gpu::testing {
	namespace {
		mesh_range opaque{.index_count = 3};
		mesh_range glass{.index_count = 3,
		                 .base_color = {0, 0, 1, 0.4f},
		                 .alpha = gfx::loaded_model::alpha_mode::blend};
		mesh_range empty_glass{.base_color = {0, 0, 1, 0.4f}, .alpha = gfx::loaded_model::alpha_mode::blend};

		draw_item at(size_t mesh, float z) {
			return {.mesh = mesh, .world_from_model = glm::translate(glm::mat4{1.0f}, glm::vec3{0, 0, z})};
		}

		// looking down -z from z = 10
		glm::mat4 camera_on_z(bool orthographic = false) {
			camera cam{.eye = {0, 0, 10}, .target = {0, 0, 0}};
			auto const view = cam.view();
			if (orthographic) return glm::orthoRH_ZO(-5.0f, 5.0f, -5.0f, 5.0f, 0.1f, 100.0f) * view;
			return cam.projection(1.0f) * view;
		}

		TEST(draw_order, mirrored_by_an_odd_number_of_flipped_axes) {
			EXPECT_FALSE(mirrored(glm::mat4{1.0f}));
			EXPECT_FALSE(mirrored(glm::translate(glm::mat4{1.0f}, glm::vec3{-1, -2, -3})));
			EXPECT_TRUE(mirrored(glm::scale(glm::mat4{1.0f}, glm::vec3{-1, 1, 1})));
			EXPECT_TRUE(mirrored(glm::scale(glm::mat4{1.0f}, glm::vec3{0.01f, 0.01f, -0.01f})));
			// two flips are a half turn
			EXPECT_FALSE(mirrored(glm::scale(glm::mat4{1.0f}, glm::vec3{-1, 1, -1})));
			EXPECT_TRUE(mirrored(glm::scale(glm::mat4{1.0f}, glm::vec3{-1, -1, -1})));
		}

		TEST(draw_order, meshes_of_the_model_of_each_draw) {
			std::vector<mesh_range> const house{opaque};
			std::vector<mesh_range> const door{opaque, glass};
			std::span<mesh_range const> const models[] = {house, {}, door};
			auto in = [](size_t model, size_t mesh, float z) {
				auto result = at(mesh, z);
				result.model = model;
				return result;
			};
			// mesh 1 is glass in the door, and not in the house; model 1 has
			// no meshes, and model 3 is not there
			std::vector<draw_item> const draws{in(0, 0, 0), in(2, 1, -5), in(0, 1, 0), in(2, 0, 0),
			                                   in(1, 0, 0), in(3, 0, 0),  in(2, 1, 5)};
			EXPECT_EQ(order_draws(draws, models, camera_on_z()), (draw_order{.opaque = {0, 3}, .transparent = {1, 6}}));
		}

		TEST(draw_order, opaque_keep_their_order) {
			std::vector<mesh_range> const meshes{opaque};
			std::vector<draw_item> const draws{at(0, -5), at(0, 5), at(0, 0)};
			EXPECT_EQ(order_draws(draws, meshes, camera_on_z()), (draw_order{.opaque = {0, 1, 2}}));
		}

		TEST(draw_order, transparent_from_far_to_near) {
			std::vector<mesh_range> const meshes{opaque, glass};
			std::vector<draw_item> const draws{at(1, 5), at(0, 0), at(1, -20), at(1, 0), at(0, 3)};
			EXPECT_EQ(order_draws(draws, meshes, camera_on_z()),
			          (draw_order{.opaque = {1, 4}, .transparent = {2, 3, 0}}));
		}

		TEST(draw_order, transparent_from_far_to_near_in_orthographic_view) {
			std::vector<mesh_range> const meshes{glass};
			std::vector<draw_item> const draws{at(0, 5), at(0, -20), at(0, 0)};
			EXPECT_EQ(order_draws(draws, meshes, camera_on_z(true)).transparent, (std::vector<size_t>{1, 2, 0}));
		}

		TEST(draw_order, behind_the_camera_is_nearest) {
			std::vector<mesh_range> const meshes{glass};
			// at z = 15, behind the camera at z = 10
			std::vector<draw_item> const draws{at(0, 15), at(0, 0)};
			EXPECT_EQ(order_draws(draws, meshes, camera_on_z()).transparent, (std::vector<size_t>{1, 0}));
		}

		TEST(draw_order, equally_far_keep_their_order) {
			std::vector<mesh_range> const meshes{glass, glass};
			std::vector<draw_item> const draws{at(1, 0), at(0, 0), at(1, 0)};
			EXPECT_EQ(order_draws(draws, meshes, camera_on_z()).transparent, (std::vector<size_t>{0, 1, 2}));
		}

		TEST(draw_order, sorted_by_the_center_of_the_mesh) {
			// both at the origin of the world, but the first mesh lies
			// farther from the camera
			auto far = glass;
			far.center = {0, 0, -3};
			auto near = glass;
			near.center = {0, 0, 2};
			std::vector<mesh_range> const meshes{near, far};
			std::vector<draw_item> const draws{at(0, 0), at(1, 0)};
			EXPECT_EQ(order_draws(draws, meshes, camera_on_z()).transparent, (std::vector<size_t>{1, 0}));
		}

		TEST(draw_order, unknown_and_empty_meshes_left_out) {
			std::vector<mesh_range> const meshes{opaque, empty_glass, glass};
			std::vector<draw_item> const draws{at(3, 0), at(1, 0), at(0, 0), at(2, 0)};
			EXPECT_EQ(order_draws(draws, meshes, camera_on_z()), (draw_order{.opaque = {2}, .transparent = {3}}));
		}
	}  // namespace
}  // namespace pyxel::sdl3::gpu::testing
