// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gtest/gtest.h>
#include <cmath>
#include <tangents.hpp>
#include <utility>
#include <vector>

namespace pyxel::io::testing {
	namespace {
		using gfx::loaded_model;

		// A unit square facing +Z, two triangles, counter-clockwise from the
		// front, with `uvs` at its corners: (0, 0), (1, 0), (1, 1), (0, 1).
		loaded_model::mesh square(std::vector<glm::vec2> uvs, size_t uv_set = 0) {
			loaded_model::mesh result{
			    .positions = {{0, 0, 0}, {1, 0, 0}, {1, 1, 0}, {0, 1, 0}},
			    .normals = {{0, 0, 1}, {0, 0, 1}, {0, 0, 1}, {0, 0, 1}},
			    .indices = {0, 1, 2, 0, 2, 3},
			};
			result.uvs[uv_set] = std::move(uvs);
			return result;
		}

		void expect_near(glm::vec4 const& actual, glm::vec4 const& expected) {
			EXPECT_NEAR(actual.x, expected.x, 1e-6f);
			EXPECT_NEAR(actual.y, expected.y, 1e-6f);
			EXPECT_NEAR(actual.z, expected.z, 1e-6f);
			EXPECT_EQ(actual.w, expected.w);
		}

		void expect_all(std::vector<glm::vec4> const& actual, glm::vec4 const& expected) {
			ASSERT_EQ(actual.size(), 4u);
			for (auto const& tangent : actual)
				expect_near(tangent, expected);
		}
	}  // namespace

	TEST(tangents, image_upright_on_the_square) {
		// the top of the image at the top of the square: V goes down, the
		// bitangent up, along cross(normal, tangent)
		expect_all(tangents::generate(square({{0, 1}, {1, 1}, {1, 0}, {0, 0}}), 0), {1, 0, 0, 1});
	}

	TEST(tangents, image_upside_down_is_mirrored) {
		// V goes up the square, with U still to the right: the bitangent
		// points against cross(normal, tangent)
		expect_all(tangents::generate(square({{0, 0}, {1, 0}, {1, 1}, {0, 1}}), 0), {1, 0, 0, -1});
	}

	TEST(tangents, image_turned_a_quarter) {
		// U goes up the square, V to the right: the top of the image on
		// the left
		expect_all(tangents::generate(square({{0, 0}, {0, 1}, {1, 1}, {1, 0}}), 0), {0, 1, 0, 1});
		// U goes up the square, V to the left: mirrored
		expect_all(tangents::generate(square({{0, 1}, {0, 0}, {1, 0}, {1, 1}}), 0), {0, 1, 0, -1});
	}

	TEST(tangents, scale_of_the_image_does_not_matter) {
		expect_all(tangents::generate(square({{0, 4}, {2, 4}, {2, 0}, {0, 0}}), 0), {1, 0, 0, 1});
	}

	TEST(tangents, at_right_angles_to_the_normal) {
		auto mesh = square({{0, 1}, {1, 1}, {1, 0}, {0, 0}});
		auto const tilted = glm::normalize(glm::vec3{1, 0, 1});
		mesh.normals.assign(4, tilted);
		auto const actual = tangents::generate(mesh, 0);
		auto const expected = glm::normalize(glm::vec3{1, 0, -1});
		expect_all(actual, {expected, 1});
	}

	TEST(tangents, from_the_set_of_the_texture) {
		auto const mesh = square({{0, 0}, {0, 1}, {1, 1}, {1, 0}}, 1);
		EXPECT_TRUE(tangents::generate(mesh, 0).empty());
		expect_all(tangents::generate(mesh, 1), {0, 1, 0, 1});
		EXPECT_TRUE(tangents::generate(mesh, loaded_model::uv_sets).empty());
	}

	TEST(tangents, none_without_normals) {
		auto mesh = square({{0, 1}, {1, 1}, {1, 0}, {0, 0}});
		mesh.normals.clear();
		EXPECT_TRUE(tangents::generate(mesh, 0).empty());
	}

	TEST(tangents, any_direction_for_an_image_squeezed_into_a_point) {
		auto const actual = tangents::generate(square({{0.5f, 0.5f}, {0.5f, 0.5f}, {0.5f, 0.5f}, {0.5f, 0.5f}}), 0);
		ASSERT_EQ(actual.size(), 4u);
		for (auto const& tangent : actual) {
			EXPECT_NEAR(glm::length(glm::vec3{tangent}), 1.0f, 1e-6f);
			EXPECT_NEAR(tangent.z, 0.0f, 1e-6f);
			EXPECT_EQ(tangent.w, 1.0f);
		}
	}

	TEST(tangents, vertex_outside_of_triangles_gets_any_direction) {
		auto mesh = square({{0, 1}, {1, 1}, {1, 0}, {0, 0}});
		mesh.positions.push_back({2, 2, 0});
		mesh.normals.push_back({0, 0, 1});
		mesh.uvs[0].push_back({0, 0});
		// and a triangle pointing past the vertices, which is left out
		mesh.indices.insert(mesh.indices.end(), {0, 1, 9});
		auto const actual = tangents::generate(mesh, 0);
		ASSERT_EQ(actual.size(), 5u);
		expect_near(actual[0], {1, 0, 0, 1});
		expect_near(actual[4], {1, 0, 0, 1});
	}

	TEST(tangents, handedness_follows_the_bitangent) {
		EXPECT_EQ(tangents::handedness({0, 0, 1}, {1, 0, 0}, {0, 1, 0}), 1.0f);
		EXPECT_EQ(tangents::handedness({0, 0, 1}, {1, 0, 0}, {0, -1, 0}), -1.0f);
		// a bitangent which is not there goes with the cross product
		EXPECT_EQ(tangents::handedness({0, 0, 1}, {1, 0, 0}, {0, 0, 0}), 1.0f);
	}
}  // namespace pyxel::io::testing
