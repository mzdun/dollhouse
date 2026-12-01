// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <optional>
#include <pyxel/math/glm.hpp>

namespace pyxel::math {
	// A half-line: the points origin + t · direction, t ≥ 0. The direction
	// does not have to be of unit length; an affine transformation of both
	// keeps the t of every point, which lets hits found in different spaces
	// be compared by their t.
	struct ray {
		glm::dvec3 origin{};
		glm::dvec3 direction{0.0, 0.0, -1.0};

		glm::dvec3 at(double t) const noexcept { return origin + t * direction; }

		// the ray in the space `matrix` takes the points to
		ray transformed(glm::dmat4 const& matrix) const noexcept {
			return {.origin = glm::dvec3{matrix * glm::dvec4{origin, 1.0}},
			        .direction = glm::dvec3{matrix * glm::dvec4{direction, 0.0}}};
		}

		bool operator==(ray const&) const = default;
	};

	// The t of the point where the ray crosses the triangle, either face of
	// it, if it does at t ≥ 0 (Möller-Trumbore); nothing for a ray along
	// the plane of the triangle or a degenerate triangle.
	std::optional<double> intersect(ray const& ray,
	                                glm::dvec3 const& a,
	                                glm::dvec3 const& b,
	                                glm::dvec3 const& c) noexcept;
}  // namespace pyxel::math
