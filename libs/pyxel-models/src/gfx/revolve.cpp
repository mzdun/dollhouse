// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <algorithm>
#include <cmath>
#include <numbers>
#include <pyxel/gfx/solid.hpp>
#include <stdexcept>
#include <utility>
#include <vector>

namespace pyxel::gfx {
	namespace {
		// twice the area, positive for a counter-clockwise profile, in m²
		double signed_area(std::span<solid::profile_point const> profile) {
			double result = 0.0;
			for (size_t index = 0; index < profile.size(); ++index) {
				auto const& [x0, y0] = profile[index];
				auto const& [x1, y1] = profile[(index + 1) % profile.size()];
				result += x0.count() * y1.count() - x1.count() * y0.count();
			}
			return result;
		}

		// below 1 um², the profile is taken as flat
		constexpr double min_area = 1e-12;
	}  // namespace

	solid solid::revolve(std::span<profile_point const> profile, size_t sides) { return revolve(profile, sides, {}); }

	solid solid::revolve(std::span<profile_point const> profile,
	                     size_t sides,
	                     std::span<profile_normal const> normals) {
		if (sides < 3) throw std::invalid_argument("revolve: at least 3 sides are needed");
		for (auto const& [x, y] : profile) {
			if (!std::isfinite(x.count()) || !std::isfinite(y.count()))
				throw std::invalid_argument("revolve: the profile points must be finite");
			if (x < length{}) throw std::invalid_argument("revolve: the profile must not cross the Y axis");
		}
		if (!normals.empty()) {
			if (normals.size() != profile.size())
				throw std::invalid_argument("revolve: there must be a normal for each point of the profile");
			for (auto const& normal : normals) {
				auto const length = glm::length(normal);
				if (!(length > 0.0) || !std::isfinite(length))
					throw std::invalid_argument("revolve: the normals must be finite, and not zero");
			}
		}
		auto const area = signed_area(profile);
		if (!(std::abs(area) > 2 * min_area)) throw std::invalid_argument("revolve: the profile encloses no area");
		auto const counter_clockwise = area > 0;

		auto const angle_of = [sides](double side) { return 2 * std::numbers::pi * side / static_cast<double>(sides); };

		// the rings of points, one per profile point; points on the axis
		// collapse to a single point
		std::vector<std::vector<offset>> rings{};
		rings.reserve(profile.size());
		for (auto const& [x, y] : profile) {
			std::vector<offset> ring{};
			ring.reserve(sides);
			for (size_t side = 0; side < sides; ++side) {
				auto const angle = angle_of(static_cast<double>(side));
				ring.push_back({length{x * std::cos(angle)}, y, length{x * std::sin(angle)}});
			}
			rings.push_back(std::move(ring));
		}

		// the normal of the profile, (x, y), turned around the axis
		auto const turned = [](profile_normal const& normal, double angle) {
			return glm::dvec3{normal.x * std::cos(angle), normal.y, normal.x * std::sin(angle)};
		};

		// vertices are added, when a face needs them, so the center of a cap
		// is not left behind unused
		solid result{};
		auto const add_face = [&result](std::vector<offset> const& points, corner_normals const& corners) {
			std::vector<size_t> face{};
			corner_normals kept{};
			face.reserve(points.size());
			kept.reserve(points.size());
			for (size_t index = 0; index < points.size(); ++index) {
				auto const vertex = result.add_vert(points[index]);
				// a point on the axis turns a quad into a triangle
				if (!face.empty() && face.back() == vertex) continue;
				face.push_back(vertex);
				kept.push_back(corners[index]);
			}
			if (face.size() > 1 && face.front() == face.back()) {
				face.pop_back();
				kept.pop_back();
			}
			result.add_face(face, std::move(kept));
		};

		for (size_t index = 0; index < profile.size(); ++index) {
			auto const next = (index + 1) % profile.size();
			auto const& [from_x, from_y] = profile[index];
			auto const& [to_x, to_y] = profile[next];

			auto const from_axis = from_x == length{};
			auto const to_axis = to_x == length{};
			if (from_axis && to_axis) continue;              // along the axis
			if (from_x == to_x && from_y == to_y) continue;  // repeated point

			auto const& from = rings[index];
			auto const& to = rings[next];

			// pointing outwards: to the right of the segment, when the
			// profile runs counter-clockwise, to the left otherwise
			auto const dx = (to_x - from_x).count();
			auto const dy = (to_y - from_y).count();
			auto const segment = counter_clockwise ? profile_normal{dy, -dx} : profile_normal{-dy, dx};

			// flat from or to the axis: one cap, instead of a fan of triangles
			if ((from_axis || to_axis) && from_y == to_y) {
				auto cap = from_axis ? to : from;
				// the order the fan of triangles would have
				if (from_axis != counter_clockwise) std::ranges::reverse(cap);
				add_face(cap, corner_normals(cap.size(), {0.0, segment.y, 0.0}));
				continue;
			}

			auto const& from_normal = normals.empty() ? segment : normals[index];
			auto const& to_normal = normals.empty() ? segment : normals[next];

			for (size_t side = 0; side < sides; ++side) {
				auto const following = (side + 1) % sides;
				auto const here = angle_of(static_cast<double>(side));
				auto const there = angle_of(static_cast<double>(side) + 1);
				// the tip on the axis has no direction of its own; it takes
				// the one in the middle of the triangle, as a cone is shaded
				auto const middle = angle_of(static_cast<double>(side) + .5);

				std::vector<offset> face{from[side], to[side], to[following], from[following]};
				corner_normals corners{
				    turned(from_normal, from_axis ? middle : here),
				    turned(to_normal, to_axis ? middle : here),
				    turned(to_normal, to_axis ? middle : there),
				    turned(from_normal, from_axis ? middle : there),
				};
				if (!counter_clockwise) {
					std::ranges::reverse(face);
					std::ranges::reverse(corners);
				}
				add_face(face, corners);
			}
		}
		return result;
	}
}  // namespace pyxel::gfx
