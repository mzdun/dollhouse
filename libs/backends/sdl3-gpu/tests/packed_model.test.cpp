// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gtest/gtest.h>
#include <cstdint>
#include <packed_model.hpp>
#include <vector>

namespace pyxel::sdl3::gpu::testing {
	namespace {
		gfx::loaded_model::mesh triangle(unsigned material, glm::vec3 const& normal = {0, 0, 1}) {
			return {
			    .positions = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}},
			    .normals = {normal, normal, normal},
			    .indices = {0, 1, 2},
			    .material = material,
			};
		}

		TEST(packed_model, empty) {
			auto const packed = pack(gfx::loaded_model{});
			EXPECT_TRUE(packed.vertices.empty());
			EXPECT_TRUE(packed.indices.empty());
			EXPECT_TRUE(packed.meshes.empty());
		}

		TEST(packed_model, meshes_one_after_another) {
			gfx::loaded_model model{};
			model.materials = {{.name = "red", .base_color = {1, 0, 0, 1}},
			                   {.name = "glass", .base_color = {0, 0, 1, 0.5f}}};
			model.meshes = {triangle(1), triangle(0, {0, 1, 0})};
			// a quad: two triangles over four vertices
			model.meshes[1].positions.push_back({1, 1, 0});
			model.meshes[1].normals.push_back({0, 1, 0});
			model.meshes[1].indices.insert(model.meshes[1].indices.end(), {1, 3, 2});

			auto const packed = pack(model);
			ASSERT_EQ(packed.vertices.size(), 7u);
			EXPECT_EQ(packed.vertices[1].position, (glm::vec3{1, 0, 0}));
			EXPECT_EQ(packed.vertices[3].normal, (glm::vec3{0, 1, 0}));
			EXPECT_EQ(packed.vertices[6].position, (glm::vec3{1, 1, 0}));

			// the indices stay relative to their mesh
			EXPECT_EQ(packed.indices, (std::vector<std::uint32_t>{0, 1, 2, 0, 1, 2, 1, 3, 2}));

			ASSERT_EQ(packed.meshes.size(), 2u);
			EXPECT_EQ(packed.meshes[0], (mesh_range{.first_index = 0,
			                                        .index_count = 3,
			                                        .vertex_offset = 0,
			                                        .base_color = {0, 0, 1, 0.5f},
			                                        .center = {0.5f, 0.5f, 0}}));
			EXPECT_EQ(packed.meshes[1], (mesh_range{.first_index = 3,
			                                        .index_count = 6,
			                                        .vertex_offset = 3,
			                                        .base_color = {1, 0, 0, 1},
			                                        .center = {0.5f, 0.5f, 0}}));
			EXPECT_TRUE(packed.meshes[0].transparent());
			EXPECT_FALSE(packed.meshes[1].transparent());
		}

		TEST(packed_model, center_of_the_box_around_the_vertices) {
			gfx::loaded_model model{};
			model.meshes = {{.positions = {{-1, 0, 2}, {3, 4, 2}, {1, -2, 6}}, .indices = {0, 1, 2}}};
			auto const packed = pack(model);
			ASSERT_EQ(packed.meshes.size(), 1u);
			EXPECT_EQ(packed.meshes[0].center, (glm::vec3{1, 1, 4}));
		}

		TEST(packed_model, white_without_a_material) {
			gfx::loaded_model model{};
			model.meshes = {triangle(4)};
			auto const packed = pack(model);
			ASSERT_EQ(packed.meshes.size(), 1u);
			EXPECT_EQ(packed.meshes[0].base_color, glm::vec4{1.0f});
			EXPECT_EQ(packed.meshes[0].metallic, 0.0f);
			EXPECT_EQ(packed.meshes[0].roughness, 1.0f);
		}

		TEST(packed_model, metallic_and_roughness_of_the_material) {
			gfx::loaded_model model{};
			model.materials = {{.name = "matte"}, {.name = "gold", .metallic = 1.0f, .roughness = 0.25f}};
			model.meshes = {triangle(1), triangle(0)};
			auto const packed = pack(model);
			ASSERT_EQ(packed.meshes.size(), 2u);
			EXPECT_EQ(packed.meshes[0].metallic, 1.0f);
			EXPECT_EQ(packed.meshes[0].roughness, 0.25f);
			EXPECT_EQ(packed.meshes[1].metallic, 0.0f);
			EXPECT_EQ(packed.meshes[1].roughness, 1.0f);
		}

		TEST(packed_model, missing_normals_are_zero) {
			gfx::loaded_model model{};
			model.meshes = {triangle(0)};
			model.meshes[0].normals.resize(1);
			auto const packed = pack(model);
			ASSERT_EQ(packed.vertices.size(), 3u);
			EXPECT_EQ(packed.vertices[0].normal, (glm::vec3{0, 0, 1}));
			EXPECT_EQ(packed.vertices[1].normal, glm::vec3{});
			EXPECT_EQ(packed.vertices[2].normal, glm::vec3{});
		}

		TEST(packed_model, broken_triangles_left_out) {
			gfx::loaded_model model{};
			model.meshes = {triangle(0)};
			// out of range, then a triangle with only two corners
			model.meshes[0].indices.insert(model.meshes[0].indices.end(), {0, 1, 3, 2, 1});
			auto const packed = pack(model);
			EXPECT_EQ(packed.indices, (std::vector<std::uint32_t>{0, 1, 2}));
			ASSERT_EQ(packed.meshes.size(), 1u);
			EXPECT_EQ(packed.meshes[0].index_count, 3u);
		}

		TEST(packed_model, mesh_with_no_triangles_keeps_its_place) {
			gfx::loaded_model model{};
			model.meshes = {gfx::loaded_model::mesh{}, triangle(0)};
			auto const packed = pack(model);
			ASSERT_EQ(packed.meshes.size(), 2u);
			EXPECT_EQ(packed.meshes[0].index_count, 0u);
			EXPECT_EQ(packed.meshes[1].first_index, 0u);
			EXPECT_EQ(packed.meshes[1].vertex_offset, 0);
		}
	}  // namespace
}  // namespace pyxel::sdl3::gpu::testing
