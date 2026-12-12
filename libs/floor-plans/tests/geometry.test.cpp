// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gtest/gtest.h>
#include <plans/geometry.hpp>

namespace plans::testing {
	// at run time, so the coverage sees them; the compiler checks the
	// constant expressions anyway
	TEST(vec2d, adds_and_takes_away) {
		auto const lhs = vec2d{3.0, -2.0};
		auto const rhs = vec2d{0.5, 4.0};
		EXPECT_EQ(lhs + rhs, (vec2d{3.5, 2.0}));
		EXPECT_EQ(lhs - rhs, (vec2d{2.5, -6.0}));
		EXPECT_EQ(-lhs, (vec2d{-3.0, 2.0}));
		EXPECT_EQ(-(-lhs), lhs);
		EXPECT_EQ(lhs + -lhs, (vec2d{}));
	}

	TEST(vec2d, scales_both_ways) {
		auto const vec = vec2d{3.0, -2.0};
		EXPECT_EQ(vec * 2.0, (vec2d{6.0, -4.0}));
		EXPECT_EQ(2.0 * vec, vec * 2.0);
		EXPECT_EQ(vec * -1.0, -vec);
	}

	TEST(vec2d, dot_and_cross) {
		auto const along = vec2d{1.0, 0.0};
		auto const down_the_plan = vec2d{0.0, 1.0};
		EXPECT_EQ(dot(along, down_the_plan), 0.0);
		EXPECT_EQ(dot(vec2d{3.0, -2.0}, vec2d{0.5, 4.0}), -6.5);
		// down the plan is clockwise from along it, on the screen
		EXPECT_GT(cross(along, down_the_plan), 0.0);
		EXPECT_LT(cross(down_the_plan, along), 0.0);
		EXPECT_EQ(cross(along, -along), 0.0);
	}

	TEST(vec2d, goes_to_points_and_back) {
		auto const vec = vec2d{12.5, -7.25};
		EXPECT_EQ(as_vec(as_point(vec)), vec);
		EXPECT_EQ(as_vec(glm::vec2{0.5f, -1.0f}), (vec2d{0.5, -1.0}));
	}
}  // namespace plans::testing
