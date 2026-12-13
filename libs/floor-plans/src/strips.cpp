// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include "strips.hpp"

#include <clipper2/clipper.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <mapbox/earcut.hpp>
#include <optional>
#include <pyxel/math/glm.hpp>
#include <span>
#include <utility>
#include <vector>

namespace plans::strips {
	namespace {
		using mesh = pyxel::gfx::loaded_model::mesh;

		// the plan is in centimeters, the model in meters
		constexpr float meters(double centimeters) noexcept { return static_cast<float>(centimeters / 100.0); }

		// 1 + the cosine of the angle between the normals of two pieces, below
		// which they are not mitred: the faces meet at less than 26°, and the
		// mitre would reach far past them
		constexpr double sharpest = 0.1;

		// the cosine of 45°: two edges of the profile closer to each other
		// than this are shaded as one curve
		constexpr double smooth = 0.7071;

		// twice the area of a triangle, in square meters, too small to see:
		// a square millimeter
		constexpr float flat_epsilon = 2e-6f;

		bool same_point(vec2d const& lhs, vec2d const& rhs) {
			return std::hypot(lhs.x - rhs.x, lhs.y - rhs.y) <= touch_epsilon;
		}

		glm::vec2 unit(glm::vec2 const& vec) {
			auto const length = glm::length(vec);
			return length < 1e-12f ? glm::vec2{} : vec / length;
		}

		// the faces look to the left of A→B
		vec2d normal_of(vec2d const& dir) { return {dir.y, -dir.x}; }

		// A piece of the run, with the way the profile is pushed off the
		// faces at both of its ends: the mitre, where it meets the piece next
		// to it, or the normal of the piece, where it is cut square.
		struct frame {
			vec2d A{};
			vec2d B{};
			vec2d dir{};
			vec2d normal{};
			// along the run, at A
			double u{};
			vec2d start{};
			vec2d end{};
			bool cap_start{};
			bool cap_end{};
		};

		// the way the profile is pushed off both faces at once, where they
		// meet; nothing for a joint too sharp to be mitred
		std::optional<vec2d> mitre(vec2d const& lhs, vec2d const& rhs) {
			auto const bend = 1.0 + dot(lhs, rhs);
			if (bend < sharpest) return std::nullopt;
			return (lhs + rhs) * (1.0 / bend);
		}

		std::vector<frame> frames_of(run const& along) {
			std::vector<frame> result{};
			auto u = 0.0;
			for (auto const& [A, B] : along.pieces) {
				auto const AB = B - A;
				auto const length = std::hypot(AB.x, AB.y);
				if (length < touch_epsilon) continue;
				auto const dir = AB * (1.0 / length);
				auto const normal = normal_of(dir);
				result.push_back({.A = A,
				                  .B = B,
				                  .dir = dir,
				                  .normal = normal,
				                  .u = u,
				                  .start = normal,
				                  .end = normal,
				                  .cap_start = true,
				                  .cap_end = true});
				u += length;
			}

			auto const size = result.size();
			for (size_t index = 0; index < size; ++index) {
				auto const next = index + 1 < size ? index + 1 : 0;
				if (next == index || (next == 0 && !along.closed)) continue;
				auto& lhs = result[index];
				auto& rhs = result[next];
				if (!same_point(lhs.B, rhs.A)) continue;
				auto const joint = mitre(lhs.normal, rhs.normal);
				if (!joint) continue;
				lhs.end = rhs.start = *joint;
				lhs.cap_end = rhs.cap_start = false;
			}
			return result;
		}

		// The edges of the profile between the surface and the wall, with
		// the way each of them looks, in the plane of the profile: depth,
		// then height. An edge of no length is left out.
		struct edge {
			profile_point from{};
			profile_point to{};
			// at `from`, along the profile, from the surface on
			double v{};
			glm::vec2 normal{};
			// the normals of the edge at both of its ends, smoothed with the
			// edges next to it, where they bend less than 45°
			glm::vec2 at_from{};
			glm::vec2 at_to{};
		};

		std::vector<edge> edges_of(std::span<profile_point const> profile) {
			std::vector<edge> result{};
			auto v = 0.0;
			for (size_t index = 0; index + 1 < profile.size(); ++index) {
				auto const& from = profile[index];
				auto const& to = profile[index + 1];
				auto const depth = (to.depth - from.depth).count();
				auto const height = (to.height - from.height).count();
				auto const length = std::hypot(depth, height);
				if (length < touch_epsilon) continue;
				// the profile runs from the surface to the wall, around the
				// corner between them, which lies on its left
				auto const normal = unit(glm::vec2{static_cast<float>(height), static_cast<float>(-depth)});
				result.push_back(
				    {.from = from, .to = to, .v = v, .normal = normal, .at_from = normal, .at_to = normal});
				v += length;
			}

			for (size_t index = 0; index + 1 < result.size(); ++index) {
				auto& lhs = result[index];
				auto& rhs = result[index + 1];
				if (glm::dot(lhs.normal, rhs.normal) < smooth) continue;
				lhs.at_to = rhs.at_from = unit(lhs.normal + rhs.normal);
			}
			return result;
		}

		// The way from the plan and the profile into the model: `up` is 1 for
		// a strip on the floor, and -1 for one under the ceiling.
		struct space {
			double level{};
			float up{};

			glm::vec3 position(vec2d const& on_plan, profile_point const& pt) const {
				return {meters(on_plan.x), meters(level + up * pt.height.count()), meters(on_plan.y)};
			}

			// a direction of the profile, depth and height, at a piece
			// looking along `normal`
			glm::vec3 direction(vec2d const& normal, glm::vec2 const& dir) const {
				return {static_cast<float>(normal.x) * dir.x, up * dir.y, static_cast<float>(normal.y) * dir.x};
			}
		};

		// a triangle wound counter-clockwise, seen from where it looks
		void triangle(mesh& target, unsigned a, unsigned b, unsigned c, glm::vec3 const& facing) {
			auto const& pa = target.positions[a];
			auto const cross = glm::cross(target.positions[b] - pa, target.positions[c] - pa);
			if (glm::length(cross) < flat_epsilon) return;
			if (glm::dot(cross, facing) < 0.0f) std::swap(b, c);
			target.indices.insert(target.indices.end(), {a, b, c});
		}

		// the sign of the bitangent, so that cross(normal, tangent) with it
		// runs against v, up the image
		float sign_of(glm::vec3 const& normal, glm::vec3 const& tangent, glm::vec3 const& along_v) {
			return glm::dot(glm::cross(normal, tangent), along_v) > 0.0f ? -1.0f : 1.0f;
		}

		// the faces of the profile swept along the piece
		void sweep_piece(mesh& target, space const& model, frame const& piece, std::span<edge const> edges) {
			auto const tangent = glm::vec3{static_cast<float>(piece.dir.x), 0.0f, static_cast<float>(piece.dir.y)};
			auto const u_of = [&](vec2d const& pt) {
				return static_cast<float>(piece.u + dot(pt - piece.A, piece.dir));
			};

			for (auto const& item : edges) {
				auto const along_v = glm::normalize(model.direction(
				    piece.normal, glm::vec2{static_cast<float>((item.to.depth - item.from.depth).count()),
				                            static_cast<float>((item.to.height - item.from.height).count())}));
				auto const first = static_cast<unsigned>(target.positions.size());
				auto const v_to = item.v + std::hypot((item.to.depth - item.from.depth).count(),
				                                      (item.to.height - item.from.height).count());

				struct corner {
					vec2d on_plan;
					profile_point const* pt;
					glm::vec2 normal;
					double v;
				};
				for (auto const& [on_plan, pt, normal, v] : {
				         corner{piece.A + item.from.depth.count() * piece.start, &item.from, item.at_from, item.v},
				         corner{piece.A + item.to.depth.count() * piece.start, &item.to, item.at_to, v_to},
				         corner{piece.B + item.from.depth.count() * piece.end, &item.from, item.at_from, item.v},
				         corner{piece.B + item.to.depth.count() * piece.end, &item.to, item.at_to, v_to},
				     }) {
					auto const vertex_normal = glm::normalize(model.direction(piece.normal, normal));
					target.positions.push_back(model.position(on_plan, *pt));
					target.normals.push_back(vertex_normal);
					target.uvs[0].push_back({u_of(on_plan), static_cast<float>(v)});
					target.tangents.push_back(glm::vec4{tangent, sign_of(vertex_normal, tangent, along_v)});
				}

				auto const facing = model.direction(piece.normal, item.normal);
				triangle(target, first + 0, first + 2, first + 1, facing);
				triangle(target, first + 1, first + 2, first + 3, facing);
			}
		}

		// The flat end of a strip cut square at `at`, looking along `looks`:
		// the profile, closed through the corner between the surface and the
		// wall.
		void cap(mesh& target,
		         space const& model,
		         vec2d const& at,
		         vec2d const& normal,
		         vec2d const& looks,
		         std::span<profile_point const> profile) {
			std::vector<std::vector<std::array<double, 2>>> outline{{{0.0, 0.0}}};
			for (auto const& pt : profile) {
				outline.front().push_back({pt.depth.count(), pt.height.count()});
			}
			auto const triangles = mapbox::earcut<unsigned>(outline);
			if (triangles.empty()) return;

			auto const facing = glm::vec3{static_cast<float>(looks.x), 0.0f, static_cast<float>(looks.y)};
			auto const tangent = glm::vec3{static_cast<float>(normal.x), 0.0f, static_cast<float>(normal.y)};
			// v runs down the height, so the bitangent up it
			auto const w = sign_of(facing, tangent, glm::vec3{0.0f, -model.up, 0.0f});
			auto const first = static_cast<unsigned>(target.positions.size());
			for (auto const& [depth, height] : outline.front()) {
				auto const pt = profile_point{.depth = as_cm(depth), .height = as_cm(height)};
				target.positions.push_back(model.position(at + depth * normal, pt));
				target.normals.push_back(facing);
				target.uvs[0].push_back({static_cast<float>(depth), static_cast<float>(-height)});
				target.tangents.push_back(glm::vec4{tangent, w});
			}
			for (size_t index = 0; index + 2 < triangles.size(); index += 3) {
				triangle(target, first + triangles[index], first + triangles[index + 1], first + triangles[index + 2],
				         facing);
			}
		}

		Clipper2Lib::PathD path_of(std::span<profile_point const> profile) {
			Clipper2Lib::PathD result{{0.0, 0.0}};
			for (auto const& pt : profile) {
				result.emplace_back(pt.depth.count(), pt.height.count());
			}
			return result;
		}

		// the points of a profile are read in centimeters: four decimal
		// places keep all of them
		constexpr int precision = 4;
	}  // namespace

	void sweep(pyxel::gfx::loaded_model::mesh& mesh,
	           run const& along,
	           std::span<profile_point const> profile,
	           double level,
	           surface rests_on) {
		auto const edges = edges_of(profile);
		if (edges.empty()) return;
		space const model{.level = level, .up = rests_on == surface::floor ? 1.0f : -1.0f};

		for (auto const& piece : frames_of(along)) {
			sweep_piece(mesh, model, piece, edges);
			if (piece.cap_start) cap(mesh, model, piece.A, piece.normal, -piece.dir, profile);
			if (piece.cap_end) cap(mesh, model, piece.B, piece.normal, piece.dir, profile);
		}
	}

	double area_of(std::span<profile_point const> profile) { return std::abs(Clipper2Lib::Area(path_of(profile))); }

	std::vector<profile_point> union_of(std::span<profile_point const> lhs, std::span<profile_point const> rhs) {
		auto const merged = Clipper2Lib::Union({path_of(lhs), path_of(rhs)}, Clipper2Lib::FillRule::NonZero, precision);
		auto const largest = std::ranges::max_element(
		    merged, {}, [](Clipper2Lib::PathD const& path) { return std::abs(Clipper2Lib::Area(path)); });
		if (largest == merged.end()) return {lhs.begin(), lhs.end()};

		// counter-clockwise, with the depth to the right and the height up,
		// it runs from the corner along the surface, then back along the
		// wall, as the profiles do
		auto outline = *largest;
		if (Clipper2Lib::Area(outline) < 0) std::ranges::reverse(outline);
		auto const corner =
		    std::ranges::min_element(outline, {}, [](Clipper2Lib::PointD const& pt) { return std::hypot(pt.x, pt.y); });
		if (std::hypot(corner->x, corner->y) > touch_epsilon) return {lhs.begin(), lhs.end()};

		std::vector<profile_point> result{};
		auto const size = outline.size();
		auto const start = static_cast<size_t>(corner - outline.begin());
		for (size_t index = 1; index < size; ++index) {
			auto const& pt = outline[(start + index) % size];
			result.push_back({.depth = as_cm(pt.x), .height = as_cm(pt.y)});
		}

		// the outline may pass through the corner of a profile on the
		// surface, or on the wall: the profile starts at the last of the
		// points on the surface, and ends at the first one on the wall
		auto const on_surface = [](profile_point const& pt) { return std::abs(pt.height.count()) <= touch_epsilon; };
		auto const on_wall = [](profile_point const& pt) { return std::abs(pt.depth.count()) <= touch_epsilon; };
		while (result.size() > 2 && on_surface(result[0]) && on_surface(result[1])) {
			result.erase(result.begin());
		}
		while (result.size() > 2 && on_wall(result[result.size() - 1]) && on_wall(result[result.size() - 2])) {
			result.pop_back();
		}
		return result;
	}
}  // namespace plans::strips
