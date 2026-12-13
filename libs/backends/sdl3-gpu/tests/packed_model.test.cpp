// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gtest/gtest.h>
#include <cstdint>
#include <numbers>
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
			model.materials = {
			    {.name = "red", .base_color = {1, 0, 0, 1}},
			    {.name = "glass", .base_color = {0, 0, 1, 0.5f}, .alpha = gfx::loaded_model::alpha_mode::blend}};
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
			                                        .center = {0.5f, 0.5f, 0},
			                                        .alpha = gfx::loaded_model::alpha_mode::blend}));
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

		TEST(packed_model, the_alpha_mode_decides_the_blending) {
			using enum gfx::loaded_model::alpha_mode;
			gfx::loaded_model model{};
			model.materials = {
			    // the alpha of an opaque material does nothing
			    {.name = "opaque", .base_color = {1, 1, 1, 0.5f}},
			    // a texture may bring an alpha the color does not have
			    {.name = "blend", .alpha = blend},
			    {.name = "mask", .base_color = {1, 1, 1, 0.5f}, .alpha = mask, .alpha_cutoff = 0.25f},
			};
			model.meshes = {triangle(0), triangle(1), triangle(2)};
			auto const packed = pack(model);
			ASSERT_EQ(packed.meshes.size(), 3u);
			EXPECT_FALSE(packed.meshes[0].transparent());
			EXPECT_TRUE(packed.meshes[1].transparent());
			// cut in the shader, and drawn with the opaque meshes
			EXPECT_FALSE(packed.meshes[2].transparent());
			EXPECT_EQ(packed.meshes[2].alpha, mask);
			EXPECT_EQ(packed.meshes[2].alpha_cutoff, 0.25f);
		}

		TEST(packed_model, coords_of_a_texture) {
			auto const apply = [](gfx::loaded_model::uv_transform const& transform, glm::vec2 uv) {
				auto const coords = coords_of(gfx::loaded_model::texture{.transform = transform});
				glm::vec3 const point{uv, 1.0f};
				return glm::vec2{glm::dot(glm::vec3{coords.u_row}, point), glm::dot(glm::vec3{coords.v_row}, point)};
			};
			auto const expect_near = [](glm::vec2 actual, glm::vec2 expected) {
				EXPECT_NEAR(actual.x, expected.x, 1e-6f);
				EXPECT_NEAR(actual.y, expected.y, 1e-6f);
			};

			expect_near(apply({}, {0.25f, 0.75f}), {0.25f, 0.75f});
			// V upside down
			expect_near(apply({.offset = {0, 1}, .scale = {1, -1}}, {0.25f, 0.75f}), {0.25f, 0.25f});
			// scaled first, then turned, then moved: a quarter turn takes
			// (1, 0) to (0, -1), as the matrix of the extension has it
			expect_near(
			    apply({.offset = {0.5f, 0.5f}, .rotation = std::numbers::pi_v<float> / 2, .scale = {2, 1}}, {0.5f, 0}),
			    {0.5f, -0.5f});

			// the set of texture coordinates goes along, in u_row.w
			EXPECT_EQ(coords_of(gfx::loaded_model::texture{.uv_set = 1}).u_row.w, 1.0f);
			// with no texture, the first set, as it is
			auto const none = coords_of(std::nullopt);
			EXPECT_EQ(none.u_row, (glm::vec4{1, 0, 0, 0}));
			EXPECT_EQ(none.v_row, (glm::vec4{0, 1, 0, 0}));
		}

		TEST(packed_model, metallic_roughness_and_occlusion_textures) {
			using gfx::loaded_model;
			loaded_model model{};
			model.images = {{.name = "orm", .width = 1, .height = 1, .pixels = {255, 128, 0, 255}}};
			model.materials = {
			    {.name = "stone",
			     .metallic_roughness_texture = loaded_model::texture{.image = 0},
			     .occlusion_texture = loaded_model::texture{.image = 0, .uv_set = 1},
			     .occlusion_strength = 0.5f},
			    // an image the model does not have
			    {.name = "lost", .occlusion_texture = loaded_model::texture{.image = 3}},
			};
			model.meshes = {triangle(0), triangle(1)};
			auto const packed = pack(model);
			ASSERT_EQ(packed.meshes.size(), 2u);
			EXPECT_EQ(packed.meshes[0].metallic_roughness_texture, loaded_model::texture{.image = 0});
			EXPECT_EQ(packed.meshes[0].occlusion_texture, (loaded_model::texture{.image = 0, .uv_set = 1}));
			EXPECT_EQ(packed.meshes[0].occlusion_strength, 0.5f);
			EXPECT_EQ(packed.meshes[1].occlusion_texture, std::nullopt);
		}

		TEST(packed_model, normal_texture_and_tangents) {
			using gfx::loaded_model;
			loaded_model model{};
			model.images = {{.name = "bumps", .width = 1, .height = 1, .pixels = {128, 128, 255, 255}}};
			model.materials = {
			    {.name = "brick",
			     .normal_texture = loaded_model::texture{.image = 0, .uv_set = 1},
			     .normal_scale = 0.5f},
			    // an image the model does not have
			    {.name = "lost", .normal_texture = loaded_model::texture{.image = 3}},
			};
			model.meshes = {triangle(0), triangle(1)};
			model.meshes[0].tangents = {{1, 0, 0, 1}, {0, 1, 0, -1}, {1, 0, 0, 1}};
			auto const packed = pack(model);
			ASSERT_EQ(packed.meshes.size(), 2u);
			EXPECT_EQ(packed.meshes[0].normal_texture, (loaded_model::texture{.image = 0, .uv_set = 1}));
			EXPECT_EQ(packed.meshes[0].normal_scale, 0.5f);
			EXPECT_EQ(packed.meshes[1].normal_texture, std::nullopt);

			ASSERT_EQ(packed.vertices.size(), 6u);
			EXPECT_EQ(packed.vertices[1].tangent, (glm::vec4{0, 1, 0, -1}));
			// a mesh with no tangents
			EXPECT_EQ(packed.vertices[4].tangent, glm::vec4{0.0f});
		}

		TEST(packed_model, tiles_of_the_material) {
			using gfx::loaded_model;
			loaded_model model{};
			loaded_model::tiling const tiles{.size = {60, 30},
			                                 .offset = {15, 0},
			                                 .grout_width = 0.25f,
			                                 .grout_color = {1, 0, 0},
			                                 .grout_depth = 0.2f};
			model.materials = {{.name = "tiles", .tiles = tiles}, {.name = "paint"}};
			model.meshes = {triangle(0), triangle(1)};
			auto const packed = pack(model);
			ASSERT_EQ(packed.meshes.size(), 2u);
			EXPECT_EQ(packed.meshes[0].tiles, tiles);
			EXPECT_EQ(packed.meshes[1].tiles, std::nullopt);
		}

		TEST(packed_model, emissive_with_its_strength) {
			using gfx::loaded_model;
			loaded_model model{};
			model.images = {{.name = "glow", .width = 1, .height = 1, .pixels = {255, 255, 255, 255}}};
			model.materials = {
			    {.name = "lamp",
			     .emissive = {1, 0.5f, 0},
			     .emissive_strength = 4.0f,
			     .emissive_texture = loaded_model::texture{.image = 0}},
			    {.name = "plain"},
			};
			model.meshes = {triangle(0), triangle(1)};
			auto const packed = pack(model);
			ASSERT_EQ(packed.meshes.size(), 2u);
			// the strength goes into the color
			EXPECT_EQ(packed.meshes[0].emissive, (glm::vec3{4, 2, 0}));
			EXPECT_EQ(packed.meshes[0].emissive_texture, loaded_model::texture{.image = 0});
			EXPECT_EQ(packed.meshes[1].emissive, glm::vec3{0.0f});
			EXPECT_EQ(packed.meshes[1].emissive_texture, std::nullopt);
		}

		TEST(packed_model, texture_coordinates_of_both_sets) {
			gfx::loaded_model model{};
			model.meshes = {triangle(0)};
			model.meshes[0].uvs[0] = {{0, 0}, {1, 0}, {0, 1}};
			// a set shorter than the vertices: the rest is (0, 0)
			model.meshes[0].uvs[1] = {{0.5f, 0.25f}};
			auto const packed = pack(model);
			ASSERT_EQ(packed.vertices.size(), 3u);
			EXPECT_EQ(packed.vertices[1].uv0, (glm::vec2{1, 0}));
			EXPECT_EQ(packed.vertices[2].uv0, (glm::vec2{0, 1}));
			EXPECT_EQ(packed.vertices[0].uv1, (glm::vec2{0.5f, 0.25f}));
			EXPECT_EQ(packed.vertices[2].uv1, (glm::vec2{0, 0}));
		}

		TEST(packed_model, base_color_texture_with_its_image) {
			using gfx::loaded_model;
			loaded_model model{};
			loaded_model::texture const texture{
			    .image = 0, .uv_set = 1, .sampling = {.wrap_u = loaded_model::wrap::clamp_to_edge}};
			model.images = {{.name = "checker", .width = 1, .height = 1, .pixels = {1, 2, 3, 4}}};
			model.materials = {
			    {.name = "textured", .base_color_texture = texture},
			    // an image the model does not have, and a set no mesh has
			    {.name = "lost", .base_color_texture = loaded_model::texture{.image = 1}},
			    {.name = "third set", .base_color_texture = loaded_model::texture{.image = 0, .uv_set = 2}},
			};
			model.meshes = {triangle(0), triangle(1), triangle(2)};
			auto const packed = pack(model);
			EXPECT_EQ(packed.images, model.images);
			ASSERT_EQ(packed.meshes.size(), 3u);
			EXPECT_EQ(packed.meshes[0].base_color_texture, texture);
			EXPECT_EQ(packed.meshes[1].base_color_texture, std::nullopt);
			EXPECT_EQ(packed.meshes[2].base_color_texture, std::nullopt);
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
