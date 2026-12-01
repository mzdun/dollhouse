// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <cmath>
#include <pyxel/math/ray.hpp>

namespace pyxel::math {
	std::optional<double> intersect(ray const& ray,
	                                glm::dvec3 const& a,
	                                glm::dvec3 const& b,
	                                glm::dvec3 const& c) noexcept {
		// relative to the size of the vectors, so a tiny triangle still
		// counts, while a ray along the plane does not
		constexpr double epsilon = 1e-12;

		auto const edge1 = b - a;
		auto const edge2 = c - a;
		auto const p = glm::cross(ray.direction, edge2);
		auto const det = glm::dot(edge1, p);
		auto const scale = glm::length(ray.direction) * glm::length(edge1) * glm::length(edge2);
		if (!(std::abs(det) > epsilon * scale)) return std::nullopt;

		auto const inverse = 1.0 / det;
		auto const to_origin = ray.origin - a;
		auto const u = glm::dot(to_origin, p) * inverse;
		if (u < 0.0 || u > 1.0) return std::nullopt;

		auto const q = glm::cross(to_origin, edge1);
		auto const v = glm::dot(ray.direction, q) * inverse;
		if (v < 0.0 || u + v > 1.0) return std::nullopt;

		auto const t = glm::dot(edge2, q) * inverse;
		if (t < 0.0) return std::nullopt;
		return t;
	}
}  // namespace pyxel::math
