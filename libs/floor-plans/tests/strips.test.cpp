// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include "strips.hpp"
#include <gtest/gtest.h>
#include <cmath>
#include <cstddef>
#include <pyxel/math/glm_ext.hpp>
#include <vector>

namespace plans::testing {
	namespace {
		using strips::piece;
		using strips::run;
		using strips::surface;
		using mesh = pyxel::gfx::loaded_model::mesh;

		constexpr float near = 1e-4f;

		constexpr glm::vec3 up{0.0f, 1.0f, 0.0f};
		constexpr glm::vec3 down{0.0f, -1.0f, 0.0f};
		constexpr glm::vec3 to_x{1.0f, 0.0f, 0.0f};
		constexpr glm::vec3 from_x{-1.0f, 0.0f, 0.0f};
		constexpr glm::vec3 to_z{0.0f, 0.0f, 1.0f};
		constexpr glm::vec3 from_z{0.0f, 0.0f, -1.0f};

		profile_point at(double depth, double height) { return {.depth = as_cm(depth), .height = as_cm(height)}; }

		// a plain strip, 2 cm deep and 10 cm tall
		std::vector<profile_point> const plain{at(2, 0), at(2, 10), at(0, 10)};

		// The area, in square meters, of the triangles looking the given way,
		// and lying at the given height, if there is one.
		float area_facing(mesh const& target, glm::vec3 const& normal, std::optional<float> height = {}) {
			auto result = 0.0f;
			for (size_t index = 0; index + 2 < target.indices.size(); index += 3) {
				auto const& a = target.positions[target.indices[index]];
				auto const& b = target.positions[target.indices[index + 1]];
				auto const& c = target.positions[target.indices[index + 2]];
				if (height && (std::abs(a.y - *height) > near || std::abs(b.y - *height) > near ||
				               std::abs(c.y - *height) > near))
					continue;
				auto const cross = glm::cross(b - a, c - a);
				auto const size = glm::length(cross);
				if (size <= 0.0f || glm::dot(cross / size, normal) < 1.0f - near) continue;
				result += size / 2;
			}
			return result;
		}

		// Every triangle turns to where its corners look, as glTF 2 has the
		// front faces, and its texture runs along the tangents: u along the
		// tangent, v against the bitangent, both in centimeters.
		void expect_well_formed(mesh const& target) {
			ASSERT_EQ(target.indices.size() % 3, 0u);
			ASSERT_EQ(target.normals.size(), target.positions.size());
			ASSERT_EQ(target.tangents.size(), target.positions.size());
			ASSERT_EQ(target.uvs[0].size(), target.positions.size());
			for (size_t index = 0; index + 2 < target.indices.size(); index += 3) {
				auto const a = target.indices[index];
				auto const b = target.indices[index + 1];
				auto const c = target.indices[index + 2];
				auto const e1 = target.positions[b] - target.positions[a];
				auto const e2 = target.positions[c] - target.positions[a];
				auto const winding = glm::normalize(glm::cross(e1, e2));
				for (auto const corner : {a, b, c}) {
					EXPECT_GT(glm::dot(winding, target.normals[corner]), 0.5f) << "triangle #" << index / 3;
				}

				auto const& uvs = target.uvs[0];
				auto const d1 = uvs[b] - uvs[a];
				auto const d2 = uvs[c] - uvs[a];
				auto const det = d1.x * d2.y - d2.x * d1.y;
				ASSERT_GT(std::abs(det), near) << "triangle #" << index / 3;
				auto const along_u = (e1 * d2.y - e2 * d1.y) / det;
				auto const along_v = (e2 * d1.x - e1 * d2.x) / det;
				auto const& tangent = target.tangents[a];
				auto const bitangent = glm::cross(winding, glm::vec3{tangent}) * tangent.w;
				EXPECT_GT(glm::dot(along_u, glm::vec3{tangent}), 0.0f) << "triangle #" << index / 3;
				EXPECT_NEAR(glm::length(along_u), 0.01f, near) << "triangle #" << index / 3;
				EXPECT_LT(glm::dot(along_v, bitangent), 0.0f) << "triangle #" << index / 3;
			}
		}

		// the inside of a room, 180 cm square, walked as its faces are,
		// counter-clockwise on the screen, looking into it
		run room(bool closed = true) {
			return {.pieces = {{.A = {10, 10}, .B = {10, 190}},
			                   {.A = {10, 190}, .B = {190, 190}},
			                   {.A = {190, 190}, .B = {190, 10}},
			                   {.A = {190, 10}, .B = {10, 10}}},
			        .closed = closed};
		}
	}  // namespace

	TEST(strips, area_closes_the_profile_through_the_corner) {
		EXPECT_DOUBLE_EQ(strips::area_of(plain), 20.0);
		EXPECT_DOUBLE_EQ(strips::area_of(std::vector{at(4, 0), at(0, 3)}), 6.0);
	}

	TEST(strips, union_of_two_profiles_runs_from_the_surface_to_the_wall) {
		auto const merged = strips::union_of(plain, std::vector{at(4, 0), at(4, 6), at(0, 6)});
		std::vector const expected{at(4, 0), at(4, 6), at(2, 6), at(2, 10), at(0, 10)};
		ASSERT_EQ(merged.size(), expected.size());
		for (size_t index = 0; index < expected.size(); ++index) {
			EXPECT_NEAR(merged[index].depth.count(), expected[index].depth.count(), 1e-6) << "point #" << index;
			EXPECT_NEAR(merged[index].height.count(), expected[index].height.count(), 1e-6) << "point #" << index;
		}
	}

	TEST(strips, union_with_a_profile_inside_keeps_the_outer_one) {
		auto const merged = strips::union_of(plain, std::vector{at(1, 0), at(1, 5), at(0, 5)});
		EXPECT_DOUBLE_EQ(strips::area_of(merged), 20.0);
	}

	TEST(strips, closed_run_is_mitred_all_around) {
		mesh target{};
		strips::sweep(target, room(), plain, 0.0, surface::floor);
		expect_well_formed(target);

		// the fronts, 2 cm off the faces, so 176 cm long; no caps
		for (auto const& normal : {to_x, from_x, to_z, from_z}) {
			EXPECT_NEAR(area_facing(target, normal), 1.76f * 0.1f, near);
		}
		// the top, between the faces and the fronts
		EXPECT_NEAR(area_facing(target, up, 0.1f), 1.8f * 1.8f - 1.76f * 1.76f, near);
		// nothing lies on the floor, or against the walls
		EXPECT_NEAR(area_facing(target, down), 0.0f, near);
	}

	TEST(strips, open_run_is_cut_square_and_capped) {
		mesh target{};
		strips::sweep(target, room(false), plain, 0.0, surface::floor);
		expect_well_formed(target);

		// the first piece starts, and the last one ends, at the corner, where
		// the run does not close, so their fronts reach it in full; the cap
		// at the start looks back along the first piece, the one at the end
		// on along the last one, and each is the profile, 2 by 10 cm
		EXPECT_NEAR(area_facing(target, to_x), 1.78f * 0.1f, near);
		EXPECT_NEAR(area_facing(target, from_z), 1.76f * 0.1f + 0.002f, near);
		EXPECT_NEAR(area_facing(target, from_x), 1.76f * 0.1f + 0.002f, near);
		EXPECT_NEAR(area_facing(target, to_z), 1.78f * 0.1f, near);
		EXPECT_NEAR(area_facing(target, down), 0.0f, near);
	}

	TEST(strips, molding_hangs_down_from_the_ceiling) {
		mesh target{};
		strips::sweep(target, room(), plain, 250.0, surface::ceiling);
		expect_well_formed(target);

		for (auto const& pos : target.positions) {
			EXPECT_LE(pos.y, 2.5f + near);
			EXPECT_GE(pos.y, 2.4f - near);
		}
		// the bottom of the molding, 10 cm below the ceiling
		EXPECT_NEAR(area_facing(target, down, 2.4f), 1.8f * 1.8f - 1.76f * 1.76f, near);
		EXPECT_NEAR(area_facing(target, up), 0.0f, near);
	}

	TEST(strips, sharp_joint_is_cut_square) {
		// a wall folding back on itself at 10°
		auto const angle = glm::radians(10.0);
		run const folded{.pieces = {{.A = {0, 0}, .B = {100, 0}},
		                            {.A = {100, 0}, .B = {100 - 100 * std::cos(angle), 100 * std::sin(angle)}}}};
		mesh target{};
		strips::sweep(target, folded, plain, 0.0, surface::floor);
		expect_well_formed(target);
		// four caps: at both ends, and on both sides of the joint
		auto caps = 0;
		for (size_t index = 0; index + 2 < target.indices.size(); index += 3) {
			auto const& normal = target.normals[target.indices[index]];
			if (std::abs(normal.y) < near && std::abs(glm::dot(normal, to_x)) > 0.9f) ++caps;
		}
		EXPECT_GE(caps, 4);
		for (auto const& pos : target.positions) {
			EXPECT_LT(std::abs(pos.x), 1.1f);
			EXPECT_LT(std::abs(pos.z), 0.3f);
		}
	}

	TEST(strips, gentle_curve_is_shaded_smooth) {
		// a quarter of a circle, in steps of 30°: the normals of the steps
		// differ by less than 45°, so each corner gets their average
		std::vector<profile_point> curve{at(3, 0)};
		for (auto const degrees : {30.0, 60.0, 90.0}) {
			auto const angle = glm::radians(degrees);
			curve.push_back(at(3 * std::cos(angle), 3 * std::sin(angle)));
		}
		mesh target{};
		strips::sweep(target, {.pieces = {{.A = {0, 0}, .B = {100, 0}}}}, curve, 0.0, surface::floor);
		expect_well_formed(target);

		// a corner at 30° on the curve looks the same way from both steps
		auto const expected =
		    glm::normalize(glm::vec3{0.0f, std::sin(glm::radians(30.0f)), -std::cos(glm::radians(30.0f))});
		auto found = 0;
		for (size_t index = 0; index < target.positions.size(); ++index) {
			auto const& pos = target.positions[index];
			if (std::abs(pos.y - 0.015f) > near || std::abs(target.normals[index].y) < near) continue;
			EXPECT_NEAR(glm::dot(target.normals[index], expected), 1.0f, near);
			++found;
		}
		EXPECT_EQ(found, 4);
	}
}  // namespace plans::testing
