// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <plans/values.hpp>
#include <pyxel/math/glm.hpp>

// The vector arithmetic on the plan, in doubles: the points of the plan are
// floats, so the calculations go through vec2d and come back as point_2d.
namespace plans {
	// in centimeters; the points are floats, so anything closer counts as touching
	constexpr double touch_epsilon = 1e-3;

	struct vec2d {
		double x{};
		double y{};

		constexpr bool operator==(vec2d const&) const noexcept = default;

		constexpr vec2d operator-() const noexcept { return {-x, -y}; }

		friend constexpr vec2d operator+(vec2d const& lhs, vec2d const& rhs) noexcept {
			return {lhs.x + rhs.x, lhs.y + rhs.y};
		}
		friend constexpr vec2d operator-(vec2d const& lhs, vec2d const& rhs) noexcept {
			return {lhs.x - rhs.x, lhs.y - rhs.y};
		}
		friend constexpr vec2d operator*(vec2d const& lhs, double rhs) noexcept { return {lhs.x * rhs, lhs.y * rhs}; }
		friend constexpr vec2d operator*(double lhs, vec2d const& rhs) noexcept { return rhs * lhs; }

		friend constexpr double dot(vec2d const& lhs, vec2d const& rhs) noexcept {
			return lhs.x * rhs.x + lhs.y * rhs.y;
		}
		// positive, if rhs turns clockwise from lhs on the screen, as the plan's Y grows downwards
		friend constexpr double cross(vec2d const& lhs, vec2d const& rhs) noexcept {
			return lhs.x * rhs.y - lhs.y * rhs.x;
		}
	};

	constexpr vec2d as_vec(point_2d const& pt) noexcept { return {pt.x.count(), pt.y.count()}; }
	// for the directions, such as dir_vec
	constexpr vec2d as_vec(glm::vec2 const& dir) noexcept { return {dir.x, dir.y}; }
	constexpr point_2d as_point(vec2d const& vec) noexcept { return {.x = as_cm(vec.x), .y = as_cm(vec.y)}; }
}  // namespace plans
