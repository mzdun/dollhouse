// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gtest/gtest.h>
#include <pyxel/math/ray.hpp>

namespace pyxel::math::testing {
	namespace {
		// the triangle (0, 0, 0), (1, 0, 0), (0, 1, 0), facing +z
		std::optional<double> hit(ray const& ray) {
			return intersect(ray, {0.0, 0.0, 0.0}, {1.0, 0.0, 0.0}, {0.0, 1.0, 0.0});
		}
	}  // namespace

	TEST(math_ray, at) {
		ray const r{.origin = {1.0, 2.0, 3.0}, .direction = {0.0, 0.0, -2.0}};
		EXPECT_EQ(r.at(0.0), (glm::dvec3{1.0, 2.0, 3.0}));
		EXPECT_EQ(r.at(1.5), (glm::dvec3{1.0, 2.0, 0.0}));
	}

	TEST(math_ray, transformed_keeps_t) {
		ray const r{.origin = {1.0, 0.0, 0.0}, .direction = {0.0, 1.0, 0.0}};
		glm::dmat4 matrix{2.0};
		matrix[3] = glm::dvec4{5.0, 0.0, 0.0, 1.0};
		auto const moved = r.transformed(matrix);
		EXPECT_EQ(moved.at(3.0), (glm::dvec3{matrix * glm::dvec4{r.at(3.0), 1.0}}));
	}

	TEST(math_ray, hits_both_faces) {
		auto const front = hit({.origin = {0.25, 0.25, 2.0}, .direction = {0.0, 0.0, -1.0}});
		ASSERT_TRUE(front);
		EXPECT_DOUBLE_EQ(*front, 2.0);

		auto const back = hit({.origin = {0.25, 0.25, -1.0}, .direction = {0.0, 0.0, 0.5}});
		ASSERT_TRUE(back);
		EXPECT_DOUBLE_EQ(*back, 2.0);
	}

	TEST(math_ray, misses) {
		// outside of the triangle
		EXPECT_FALSE(hit({.origin = {0.75, 0.75, 1.0}, .direction = {0.0, 0.0, -1.0}}));
		EXPECT_FALSE(hit({.origin = {-0.1, 0.5, 1.0}, .direction = {0.0, 0.0, -1.0}}));
		// behind the origin
		EXPECT_FALSE(hit({.origin = {0.25, 0.25, 1.0}, .direction = {0.0, 0.0, 1.0}}));
		// along the plane
		EXPECT_FALSE(hit({.origin = {-1.0, 0.25, 0.0}, .direction = {1.0, 0.0, 0.0}}));
		// a degenerate triangle
		EXPECT_FALSE(intersect({.origin = {0.0, 0.0, 1.0}, .direction = {0.0, 0.0, -1.0}}, {0.0, 0.0, 0.0},
		                       {1.0, 0.0, 0.0}, {2.0, 0.0, 0.0}));
	}
}  // namespace pyxel::math::testing
