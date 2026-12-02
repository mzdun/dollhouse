// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numbers>
#include <pyxel/gfx/light.hpp>
#include <span>
#include <utility>

namespace pyxel::gfx {
	namespace {
		// the sides of the polygon standing in for an ellipse
		constexpr size_t ellipse_sides = 64;

		// The integral of the cosine with `n` over the solid angle of the
		// polygon, its corners given relative to the point lit, clipped to
		// the side of the plane `n` points to; π for a polygon covering
		// the whole half-space.
		double cosine_integral(std::span<glm::dvec3 const> corners, glm::dvec3 const& n) noexcept {
			// Sutherland-Hodgman, for a single plane; a convex polygon gains
			// one corner, at most
			std::array<glm::dvec3, ellipse_sides + 1> clipped{};
			size_t kept = 0;
			auto const count = corners.size();
			for (size_t index = 0; index < count; ++index) {
				auto const& a = corners[index];
				auto const& b = corners[index + 1 == count ? 0 : index + 1];
				auto const above_a = glm::dot(n, a);
				auto const above_b = glm::dot(n, b);
				if (above_a >= 0.0) clipped[kept++] = a;
				if ((above_a >= 0.0) != (above_b >= 0.0))
					clipped[kept++] = a + (b - a) * (above_a / (above_a - above_b));
			}
			if (kept < 3) return 0.0;

			// Lambert's form factor: a sum over the edges, of the angle of
			// each, along the normal of the plane through it and the point
			glm::dvec3 sum{};
			for (size_t index = 0; index < kept; ++index) {
				auto const a = glm::normalize(clipped[index]);
				auto const b = glm::normalize(clipped[index + 1 == kept ? 0 : index + 1]);
				auto const normal = glm::cross(a, b);
				auto const sine = glm::length(normal);
				if (sine < 1e-12) continue;
				sum += normal * (std::acos(std::clamp(glm::dot(a, b), -1.0, 1.0)) / sine);
			}
			// the corners go either way around; above the plane, the
			// integral is never negative
			return 0.5 * std::abs(glm::dot(sum, n));
		}

		// The illuminance of an area light glowing with `radiance` at
		// `point`, in the local space of the light, on a surface facing the
		// nearest point of the light.
		float area_illuminance(light const& self, glm::dvec3 const& point, double radiance) noexcept {
			// the light glows to its front, -z, only
			if (!(point.z < 0.0)) return 0.0f;

			auto const& area = self.area;
			auto const half_width = area.width.count() / 2;
			auto const half_height = area.effective_height().count() / 2;
			auto const ellipse = area.shape == area_shape::disk || area.shape == area_shape::ellipse;

			// The spread and the range are measured from the nearest point
			// of the surface: the end of a long strip still shines straight
			// ahead. For an ellipse, the point is found on the line from its
			// middle, which is exact for disks only.
			glm::dvec3 nearest{std::clamp(point.x, -half_width, half_width),
			                   std::clamp(point.y, -half_height, half_height), 0.0};
			if (ellipse) {
				auto const radius = glm::length(glm::dvec2{point.x / half_width, point.y / half_height});
				auto const scale = radius > 1.0 ? 1.0 / radius : 1.0;
				nearest = {point.x * scale, point.y * scale, 0.0};
			}
			auto const from_nearest = point - nearest;
			auto const dist = glm::length(from_nearest);
			auto const cos_theta = glm::dot(light::direction(), from_nearest / dist);
			if (rad(std::acos(std::clamp(cos_theta, -1.0, 1.0))) > area.spread / 2) return 0.0f;

			auto window = 1.0;
			if (self.range) {
				auto const ratio = dist / self.range->count();
				window = std::clamp(1.0 - ratio * ratio * ratio * ratio, 0.0, 1.0);
				window *= window;
				if (window == 0.0) return 0.0f;
			}

			// the corners of the surface, as seen from the point
			std::array<glm::dvec3, ellipse_sides> corners{};
			size_t count = 0;
			if (ellipse) {
				// a polygon in an ellipse, stretched to the same area
				auto const step = 2 * std::numbers::pi / ellipse_sides;
				auto const stretch = std::sqrt(step / std::sin(step));
				for (size_t index = 0; index < ellipse_sides; ++index) {
					auto const angle = step * static_cast<double>(index);
					corners[count++] = glm::dvec3{stretch * half_width * std::cos(angle),
					                              stretch * half_height * std::sin(angle), 0.0} -
					                   point;
				}
			} else {
				for (auto const& [x, y] : {std::pair{-1.0, -1.0}, {1.0, -1.0}, {1.0, 1.0}, {-1.0, 1.0}})
					corners[count++] = glm::dvec3{x * half_width, y * half_height, 0.0} - point;
			}
			auto const integral = cosine_integral(std::span{corners}.first(count), -from_nearest / dist);
			return static_cast<float>(radiance * integral * window);
		}
	}  // namespace

	float light::cone_t::at(angle off_axis) const noexcept {
		auto const cos_theta = math::cos(off_axis);
		auto const cos_outer = math::cos(outer_angle);

		if (inner_angle >= outer_angle) return cos_theta >= cos_outer ? 1.0f : 0.0f;

		auto const cos_inner = math::cos(inner_angle);
		auto const factor = std::clamp((cos_theta - cos_outer) / (cos_inner - cos_outer), 0.0, 1.0);
		return static_cast<float>(factor * factor);
	}

	math::area<double> light::area_t::surface() const noexcept {
		auto const rect = width * effective_height();
		if (shape == area_shape::disk || shape == area_shape::ellipse) return rect * (std::numbers::pi / 4);
		return rect;
	}

	float light::falloff_at(length distance) const noexcept {
		auto const d = distance.count();
		if (range) {
			auto const ratio = d / range->count();
			auto const window = std::clamp(1.0 - ratio * ratio * ratio * ratio, 0.0, 1.0);
			if (window == 0.0) return 0.0f;
			if (d == 0.0) return std::numeric_limits<float>::infinity();
			return static_cast<float>(window * window / (d * d));
		}
		if (d == 0.0) return std::numeric_limits<float>::infinity();
		return static_cast<float>(1.0 / (d * d));
	}

	float light::illuminance_at(offset const& point) const noexcept {
		if (type == light_type::directional) return intensity;

		auto const to_point = point.to_glm();
		auto const dist = glm::length(to_point);
		auto const falloff = intensity * falloff_at(length{dist});
		if (type == light_type::point || dist == 0.0) return falloff;

		if (type == light_type::spot) {
			auto const cos_theta = glm::dot(direction(), to_point / dist);
			auto const off_axis = rad(std::acos(std::clamp(cos_theta, -1.0, 1.0)));
			return falloff * cone.at(off_axis);
		}

		// a surface with no area is a point, shining along its direction
		auto const surface = area.surface().count();
		if (!(surface > 0.0)) return glm::dot(direction(), to_point) > 0.0 ? falloff : 0.0f;
		return area_illuminance(*this, to_point, static_cast<double>(intensity) / surface);
	}
}  // namespace pyxel::gfx
