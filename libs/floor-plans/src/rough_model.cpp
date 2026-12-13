// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <plans/rough_model.hpp>

#include <clipper2/clipper.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <format>
#include <functional>
#include <limits>
#include <map>
#include <mapbox/earcut.hpp>
#include <optional>
#include <plans/geometry.hpp>
#include <plans/relief.hpp>
#include <ranges>
#include <span>
#include <string>
#include <system_error>
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include "strips.hpp"

namespace plans {
	namespace {
		// the plan is in centimeters, the model in meters
		constexpr float meters(double centimeters) noexcept { return static_cast<float>(centimeters / 100.0); }

		constexpr glm::vec3 up{0.0f, 1.0f, 0.0f};
		constexpr glm::vec3 down{0.0f, -1.0f, 0.0f};
		// twice the area of a triangle, in square meters, too small to see:
		// a square millimeter
		constexpr float flat_epsilon = 2e-6f;

		bool same_point(point_2d const& lhs, point_2d const& rhs) {
			auto const diff = as_vec(lhs) - as_vec(rhs);
			return std::hypot(diff.x, diff.y) <= touch_epsilon;
		}

		// the faces in conflict follow each other in a cycle and lie on each
		// other, so only the first of them is raised
		bool walks_again(wall_face const& previous, wall_face const& face) {
			return previous.conflicts_with && face.conflicts_with && same_point(previous.A, face.A) &&
			       same_point(previous.B, face.B);
		}

		using point = std::array<double, 2>;
		using ring = std::vector<point>;
		// the outline first, the holes in it after it, as earcut takes them
		using polygon = std::vector<ring>;

		constexpr vec2d vec_of(point const& pt) noexcept { return {pt[0], pt[1]}; }
		constexpr point point_of(vec2d const& vec) noexcept { return {vec.x, vec.y}; }

		// A rectangle standing on a line of the plan: `u` runs along the
		// line, `z` up from the floor, both in centimeters.
		struct rect {
			double u0{};
			double u1{};
			double z0{};
			double z1{};
		};

		bool covers(rect const& outer, double u, double z) {
			return outer.u0 <= u && u <= outer.u1 && outer.z0 <= z && z <= outer.z1;
		}

		// What is left of the rectangle with the holes taken out of it, but
		// where it is kept, in the cells of the grid their edges make; the
		// cells share whole edges, so no corner of one lies on an edge of
		// another.
		std::vector<rect> remaining(rect const& whole, std::span<rect const> holes, std::span<rect const> kept = {}) {
			std::vector<double> us{whole.u0, whole.u1};
			std::vector<double> zs{whole.z0, whole.z1};
			for (auto const& hole : std::array{holes, kept} | std::views::join) {
				for (auto const u : {hole.u0, hole.u1}) {
					if (u > whole.u0 && u < whole.u1) us.push_back(u);
				}
				for (auto const z : {hole.z0, hole.z1}) {
					if (z > whole.z0 && z < whole.z1) zs.push_back(z);
				}
			}

			auto const breaks = [](std::vector<double>& values) {
				std::ranges::sort(values);
				auto const [first, last] =
				    std::ranges::unique(values, [](double lhs, double rhs) { return rhs - lhs < touch_epsilon; });
				values.erase(first, last);
			};
			breaks(us);
			breaks(zs);

			std::vector<rect> result{};
			for (size_t u = 0; u + 1 < us.size(); ++u) {
				for (size_t z = 0; z + 1 < zs.size(); ++z) {
					auto const cell = rect{.u0 = us[u], .u1 = us[u + 1], .z0 = zs[z], .z1 = zs[z + 1]};
					auto const mid_u = (cell.u0 + cell.u1) / 2;
					auto const mid_z = (cell.z0 + cell.z1) / 2;
					auto const has = [&](rect const& outer) { return covers(outer, mid_u, mid_z); };
					if (!std::ranges::any_of(holes, has) || std::ranges::any_of(kept, has)) result.push_back(cell);
				}
			}
			return result;
		}

		// The texture coordinates are in centimeters, with the pictures the
		// way glTF 2 has them: u runs to the right of someone looking at the
		// face, v down. They are measured on the plan from the origin of the
		// tiles, `from`: a flat face takes (x, y) less `from`, and a face
		// standing on a line takes the distance from `from` along the line,
		// with the floor at v = 0, so the rows of the tiles start there. The
		// tangent runs along u, with the bitangent, which the sign in its w
		// turns, against v, up the image, as loaded_model::mesh has it.

		// Two triangles, counter-clockwise seen from the side the rectangle
		// looks at, as glTF 2 has the front faces. The rectangle stands on
		// the line from `origin` along `along`, a unit vector, and looks to
		// the left of it: (dy, -dx) on the plan. Seen from there, `along`
		// runs to the left, so u falls along it.
		void stand(pyxel::gfx::loaded_model::mesh& mesh,
		           vec2d const& origin,
		           vec2d const& along,
		           rect const& r,
		           vec2d const& from = {}) {
			if (r.u1 - r.u0 < touch_epsilon || r.z1 - r.z0 < touch_epsilon) return;

			auto const start = -dot(origin - from, along);
			auto const A = origin + r.u0 * along;
			auto const B = origin + r.u1 * along;
			auto const normal = glm::vec3{static_cast<float>(along.y), 0.0f, static_cast<float>(-along.x)};
			auto const first = static_cast<unsigned>(mesh.positions.size());

			auto const uA = static_cast<float>(start - r.u0);
			auto const uB = static_cast<float>(start - r.u1);
			auto const v0 = static_cast<float>(-r.z0);
			auto const v1 = static_cast<float>(-r.z1);
			mesh.uvs[0].insert(mesh.uvs[0].end(), {{uA, v0}, {uA, v1}, {uB, v0}, {uB, v1}});
			// cross(normal, tangent) is up, against v
			mesh.tangents.insert(mesh.tangents.end(), 4,
			                     glm::vec4{static_cast<float>(-along.x), 0.0f, static_cast<float>(-along.y), 1.0f});

			mesh.positions.insert(mesh.positions.end(), {
			                                                {meters(A.x), meters(r.z0), meters(A.y)},
			                                                {meters(A.x), meters(r.z1), meters(A.y)},
			                                                {meters(B.x), meters(r.z0), meters(B.y)},
			                                                {meters(B.x), meters(r.z1), meters(B.y)},
			                                            });
			mesh.normals.insert(mesh.normals.end(), 4, normal);
			mesh.indices.insert(mesh.indices.end(), {
			                                            first + 0,
			                                            first + 1,
			                                            first + 2,
			                                            first + 2,
			                                            first + 1,
			                                            first + 3,
			                                        });
		}

		// The hole an opening cuts through its wall (see Openings, doors and
		// windows in plans-schema.md), where it overlaps the wall.
		struct hole {
			size_t wall{};
			// along the line of the wall, from its point A
			double start{};
			double end{};
			// above the floor, within the wall
			double bottom{};
			double top{};
			// the band of the wall between `start` and `end`, seen from above
			ring footprint{};
			// the same, a hair wider on both sides of the wall, so taking it
			// away from an outline running along a face of the wall leaves no
			// sliver of it behind
			ring cut{};
			// the opening has a model, set into the wall from `side`
			bool has_model{};
			wall_side side{wall_side::right};
		};

		// how far along the line of the wall, from its point A
		double along(wall_shape const& wall, vec2d const& pt) {
			return dot(pt - as_vec(wall.A.origin), as_vec(glm::vec2{wall.dir}));
		}

		// a corner of the band of a wall, pushed out of it by `extra`
		point corner(endpoint const& end, wall_side side, double extra) {
			auto const width = end.width.count() / 2 + extra;
			auto const normal = as_vec(glm::vec2{end.normal(side)});
			return point_of(as_vec(end.origin) + width * normal);
		}

		// the footprint of a wall, from above
		ring band_of(wall_shape const& wall, double extra = 0.0) {
			return {
			    corner(wall.A, wall_side::left, extra),
			    corner(wall.B, wall_side::left, extra),
			    corner(wall.B, wall_side::right, extra),
			    corner(wall.A, wall_side::right, extra),
			};
		}

		polygon lid_of(wall_shape const& wall) { return {band_of(wall)}; }

		// the part of a convex outline, where `keep` is not negative
		ring cut_off(ring const& shape, auto const& keep) {
			ring result{};
			auto const size = shape.size();
			for (size_t index = 0; index < size; ++index) {
				auto const& from = shape[index];
				auto const& to = shape[(index + 1) % size];
				auto const at_from = keep(from);
				auto const at_to = keep(to);
				if (at_from >= 0) result.push_back(from);
				if ((at_from >= 0) == (at_to >= 0)) continue;
				auto const ratio = at_from / (at_from - at_to);
				result.push_back({from[0] + ratio * (to[0] - from[0]), from[1] + ratio * (to[1] - from[1])});
			}
			return result;
		}

		// the band of a wall between two distances along it
		ring slice(wall_shape const& wall, ring const& band, double start, double end) {
			auto const after = cut_off(band, [&](point const& pt) { return along(wall, vec_of(pt)) - start; });
			return cut_off(after, [&](point const& pt) { return end - along(wall, vec_of(pt)); });
		}

		double area_of(ring const& outline) {
			auto area = 0.0;
			auto const size = outline.size();
			for (size_t index = 0; index < size; ++index) {
				auto const& [ax, ay] = outline[index];
				auto const& [bx, by] = outline[(index + 1) % size];
				area += ax * by - ay * bx;
			}
			return area / 2;
		}

		// The holes of the openings of every wall, by the index of the wall;
		// an opening lying wholly outside its wall cuts nothing.
		std::vector<std::vector<hole>> holes_of(std::vector<wall_shape> const& walls) {
			// a hundredth of a millimeter: more than the points of the
			// outlines are off from the faces of the walls
			static constexpr double widening = 10 * touch_epsilon;

			std::vector<std::vector<hole>> result(walls.size());
			for (size_t index = 0; index < walls.size(); ++index) {
				auto const& wall = walls[index];
				if (wall.invisible || wall.width.count() <= touch_epsilon) continue;

				auto const band = band_of(wall);
				auto const wide = band_of(wall, widening);
				auto const height = wall.height.count();
				for (auto const& opening : wall.openings) {
					auto const side = opening.measured_side.value_or(wall_side::right);
					auto const start = along(wall, as_vec(wall.A.exposed_side(side))) + opening.offset.count();
					auto const end = start + opening.width.count();
					auto const bottom = std::max(opening.elevation.count(), 0.0);
					auto const top = std::min(opening.elevation.count() + opening.height.count(), height);
					if (end - start < touch_epsilon || top - bottom < touch_epsilon) continue;

					auto footprint = slice(wall, band, start, end);
					if (footprint.size() < 3 || std::abs(area_of(footprint)) <= touch_epsilon) continue;
					result[index].push_back({
					    .wall = index,
					    .start = start,
					    .end = end,
					    .bottom = bottom,
					    .top = top,
					    .footprint = std::move(footprint),
					    .cut = slice(wall, wide, start, end),
					    .has_model = opening.model.has_value(),
					    .side = opening.side,
					});
				}
			}
			return result;
		}

		// The part of the line from `origin` along `dir`, between `low` and
		// `high`, lying in a convex outline; nothing, if it misses it, or
		// crosses only its corner. A line running along an edge is outside,
		// unless `with_edges` is set.
		std::optional<std::pair<double, double>> inside(ring const& convex,
		                                                vec2d const& origin,
		                                                vec2d const& dir,
		                                                double low,
		                                                double high,
		                                                bool with_edges = false) {
			auto center = vec2d{};
			for (auto const& pt : convex) {
				center = center + vec_of(pt) * (1.0 / static_cast<double>(convex.size()));
			}

			auto const size = convex.size();
			for (size_t index = 0; index < size; ++index) {
				auto const from = vec_of(convex[index]);
				auto const edge = vec_of(convex[(index + 1) % size]) - from;
				auto const edge_length = std::hypot(edge.x, edge.y);
				if (edge_length < touch_epsilon) continue;

				// pointing out of the outline
				auto normal = vec2d{edge.y / edge_length, -edge.x / edge_length};
				if (dot(normal, center - from) > 0) normal = -normal;

				// the line is inside this edge, while distance + s * approach <= 0
				auto const distance = dot(normal, origin - from);
				auto const approach = dot(normal, dir);
				if (std::abs(approach) < 1e-9) {
					if (distance > (with_edges ? touch_epsilon : -touch_epsilon)) return std::nullopt;
					continue;
				}
				auto const limit = -distance / approach;
				if (approach > 0) {
					high = std::min(high, limit);
				} else {
					low = std::max(low, limit);
				}
			}
			if (high - low < touch_epsilon) return std::nullopt;
			return std::pair{low, high};
		}

		// A wall face raised from `bottom` to `top`, with the holes of its
		// wall cut out of it, but where the face lies in another wall, or
		// along it, as that wall stays whole. The face runs clockwise around
		// its wall on the plan, so its wall lies to the right of A→B, and the
		// face looks to the left. The tiles start at `tiles_from`, as stand()
		// has it.
		void raise(pyxel::gfx::loaded_model::mesh& mesh,
		           std::vector<wall_shape> const& walls,
		           wall_face const& face,
		           std::span<hole const> holes,
		           double bottom,
		           double top,
		           vec2d const& tiles_from = {}) {
			auto const& wall = walls[face.parent];
			auto const A = as_vec(face.A);
			auto const AB = as_vec(face.B) - A;
			auto const length = std::hypot(AB.x, AB.y);
			if (length < touch_epsilon || top - bottom < touch_epsilon) return;
			auto const dir = AB * (1 / length);

			// the distance along the wall grows by `step` with each
			// centimeter along the face
			auto const from = along(wall, A);
			auto const step = dot(dir, as_vec(glm::vec2{wall.dir}));

			std::vector<rect> cuts{};
			for (auto const& item : holes) {
				auto u0 = 0.0;
				auto u1 = length;
				if (std::abs(step) < 1e-9) {
					// across the wall, at its end
					if (from < item.start - touch_epsilon || from > item.end + touch_epsilon) continue;
				} else {
					auto const first = (item.start - from) / step;
					auto const second = (item.end - from) / step;
					u0 = std::max(u0, std::min(first, second));
					u1 = std::min(u1, std::max(first, second));
					if (u1 - u0 < touch_epsilon) continue;
				}
				cuts.push_back({.u0 = u0, .u1 = u1, .z0 = item.bottom, .z1 = item.top});
			}

			std::vector<rect> kept{};
			for (size_t index = 0; !cuts.empty() && index < walls.size(); ++index) {
				auto const& other = walls[index];
				if (index == face.parent || other.invisible || other.width.count() <= touch_epsilon) continue;
				if (auto const part = inside(band_of(other), A, dir, 0, length, true)) {
					kept.push_back({.u0 = part->first, .u1 = part->second, .z0 = 0, .z1 = other.height.count()});
				}
			}

			for (auto const& cell : remaining({.u0 = 0, .u1 = length, .z0 = bottom, .z1 = top}, cuts, kept)) {
				stand(mesh, A, dir, cell, tiles_from);
			}
		}

		// Lays a flat polygon at the given height, looking up or down. Each
		// triangle is wound counter-clockwise, seen from where it looks: the
		// lids and the plugs from the top spin one way, the plugs from the
		// bottom the other.
		void lay(pyxel::gfx::loaded_model::mesh& mesh,
		         polygon const& shape,
		         double height,
		         glm::vec3 const& normal,
		         vec2d const& from = {}) {
			auto const triangles = mapbox::earcut<unsigned>(shape);
			if (triangles.empty()) return;

			auto const first = static_cast<unsigned>(mesh.positions.size());
			for (auto const& outline : shape) {
				for (auto const& [x, y] : outline) {
					mesh.positions.push_back({meters(x), meters(height), meters(y)});
				}
			}
			mesh.normals.resize(mesh.positions.size(), normal);
			for (auto const& outline : shape) {
				for (auto const& [x, y] : outline) {
					mesh.uvs[0].push_back({static_cast<float>(x - from.x), static_cast<float>(y - from.y)});
				}
			}
			// v is the plan's y, z of the model, with the bitangent against
			// it: cross(normal, x) is -z, looking up
			mesh.tangents.resize(mesh.positions.size(), {1.0f, 0.0f, 0.0f, normal.y > 0.0f ? 1.0f : -1.0f});

			for (size_t index = 0; index + 2 < triangles.size(); index += 3) {
				std::array corners{first + triangles[index], first + triangles[index + 1],
				                   first + triangles[index + 2]};
				auto const& a = mesh.positions[corners[0]];
				auto const& b = mesh.positions[corners[1]];
				auto const& c = mesh.positions[corners[2]];
				auto const facing = glm::dot(glm::cross(b - a, c - a), normal);
				// three corners in a line, where a face was split in two
				if (std::abs(facing) < flat_epsilon) continue;
				if (facing < 0.0f) std::swap(corners[1], corners[2]);
				mesh.indices.insert(mesh.indices.end(), corners.begin(), corners.end());
			}
		}

		// The corners of a closed cycle, each edge once, without the faces
		// hidden behind a lower wall, which the cycle walks around instead.
		// Nothing for an open chain or a cycle with no area.
		ring ring_of(std::vector<wall_face> const& cycle, double& area) {
			ring result{};
			area = 0.0;
			wall_face const* first = nullptr;
			wall_face const* last = nullptr;
			for (auto const& face : cycle) {
				if (face.hidden_below) continue;
				if (last && walks_again(*last, face)) continue;
				auto const pt = as_vec(face.A);
				result.push_back({pt.x, pt.y});
				if (!first) first = &face;
				last = &face;
			}
			if (!last || !same_point(last->B, first->A) || result.size() < 3) return {};

			area = area_of(result);
			if (std::abs(area) <= touch_epsilon) return {};
			return result;
		}

		// even-odd, as the outline never touches itself
		bool contains(ring const& outline, point const& pt) {
			auto inside = false;
			auto const size = outline.size();
			for (size_t index = 0, prev = size - 1; index < size; prev = index++) {
				auto const& [lx, ly] = outline[index];
				auto const& [rx, ry] = outline[prev];
				if ((ly > pt[1]) == (ry > pt[1])) continue;
				auto const x = lx + (pt[1] - ly) * (rx - lx) / (ry - ly);
				if (pt[0] < x) inside = !inside;
			}
			return inside;
		}

		// The plan, seen from above, split into what the walls stand on and
		// what lies between them.
		struct floor_plan_shapes {
			// the outlines of the outside, the cycle group zero of
			// room_faces(), with the floors of the rooms taken away; the
			// structures standing free in a room are outlines of their own,
			// inside the hole the floor of the room makes
			std::vector<polygon> footprint{};
			// the floors of the rooms, with the structures standing free in
			// them taken away
			std::vector<polygon> rooms{};
		};

		floor_plan_shapes shapes_of(std::vector<wall_shape> const& walls) {
			auto const cycles = outlines(walls);
			auto const groups = room_faces(cycles, walls, {});

			struct solid {
				polygon shape{};
				double area{};
			};
			std::vector<solid> solids{};
			std::vector<ring> floors{};
			floor_plan_shapes result{};

			for (size_t group = 0; group < groups.size(); ++group) {
				auto const& ids = groups[group].cycles;
				polygon room{};
				for (size_t index = 0; index < ids.size(); ++index) {
					auto area = 0.0;
					auto outline = ring_of(cycles[ids[index]], area);
					if (outline.empty()) continue;
					// a room starts with the cycle around its floor
					if (group > 0 && index == 0) {
						room.push_back(outline);
						floors.push_back(std::move(outline));
					} else {
						if (!room.empty()) room.push_back(outline);
						solids.push_back({.shape = {std::move(outline)}, .area = std::abs(area)});
					}
				}
				if (!room.empty()) result.rooms.push_back(std::move(room));
			}

			// each floor is a hole in the smallest outline around it
			for (auto& floor : floors) {
				solid* parent = nullptr;
				for (auto& candidate : solids) {
					if (parent && candidate.area >= parent->area) continue;
					if (contains(candidate.shape.front(), floor.front())) parent = &candidate;
				}
				if (parent) parent->shape.push_back(std::move(floor));
			}

			result.footprint.reserve(solids.size());
			for (auto& item : solids) {
				result.footprint.push_back(std::move(item.shape));
			}
			return result;
		}

		// --- the openings, through the walls ---

		// The sides of a hole, where the wall goes on past it, looking into
		// the hole. What lies in another hole of the wall, or in another wall,
		// which the hole does not cut, is left out. Each rectangle goes to
		// `place(origin, across, cell)`, as stand() takes it: it runs across
		// the wall, and 0 lies on the line of the wall.
		void line_sides(std::vector<wall_shape> const& walls,
		                std::span<hole const> holes,
		                hole const& item,
		                auto const& place) {
			auto const& wall = walls[item.wall];
			auto const band = band_of(wall);
			auto const dir = as_vec(glm::vec2{wall.dir});
			auto const [first, last] = std::ranges::minmax(
			    band | std::views::transform([&](point const& pt) { return along(wall, vec_of(pt)); }));

			struct side {
				double at;
				// the way the side looks, along the wall
				double looks;
				bool wall_goes_on;
			};
			for (auto const& [at, looks, wall_goes_on] : {
			         side{.at = item.start, .looks = 1.0, .wall_goes_on = first < item.start - touch_epsilon},
			         side{.at = item.end, .looks = -1.0, .wall_goes_on = last > item.end + touch_epsilon},
			     }) {
				if (!wall_goes_on) continue;

				// across the wall, so the side looks to the left of it
				auto const normal = dir * looks;
				auto const across = vec2d{-normal.y, normal.x};
				auto const origin = as_vec(wall.A.origin) + at * dir;
				static constexpr auto far = std::numeric_limits<double>::max() / 4;
				auto const span = inside(band, origin, across, -far, far);
				if (!span) continue;
				auto const [low, high] = *span;

				std::vector<rect> cuts{};
				for (auto const& other : holes) {
					if (&other == &item || at < other.start - touch_epsilon || at > other.end + touch_epsilon) continue;
					cuts.push_back({.u0 = low, .u1 = high, .z0 = other.bottom, .z1 = other.top});
				}
				for (size_t index = 0; index < walls.size(); ++index) {
					auto const& other = walls[index];
					if (index == item.wall || other.invisible || other.width.count() <= touch_epsilon) continue;
					if (auto const part = inside(band_of(other), origin, across, low, high)) {
						cuts.push_back({.u0 = part->first, .u1 = part->second, .z0 = 0, .z1 = other.height.count()});
					}
				}

				for (auto const& cell : remaining({.u0 = low, .u1 = high, .z0 = item.bottom, .z1 = item.top}, cuts)) {
					place(origin, across, cell);
				}
			}
		}

		// --- the outlines, through Clipper2 ---

		// the points of the plan are floats: four decimal places of a
		// centimeter keep all of them
		constexpr int precision = 4;

		Clipper2Lib::PathD path_of(ring const& outline) {
			Clipper2Lib::PathD result{};
			result.reserve(outline.size());
			for (auto const& [x, y] : outline) {
				result.emplace_back(x, y);
			}
			return result;
		}

		Clipper2Lib::PathsD paths_of(std::span<polygon const> shapes) {
			Clipper2Lib::PathsD result{};
			for (auto const& shape : shapes) {
				for (auto const& outline : shape) {
					result.push_back(path_of(outline));
				}
			}
			return result;
		}

		ring ring_of(Clipper2Lib::PathD const& path) {
			ring result{};
			result.reserve(path.size());
			for (auto const& pt : path) {
				result.push_back({pt.x, pt.y});
			}
			return result;
		}

		// every outline of the tree, with its holes, the islands in the
		// holes coming as outlines of their own
		void collect(Clipper2Lib::PolyPathD const& parent, std::vector<polygon>& shapes) {
			for (auto const& outline : parent) {
				polygon shape{ring_of(outline->Polygon())};
				for (auto const& hole : *outline) {
					shape.push_back(ring_of(hole->Polygon()));
					collect(*hole, shapes);
				}
				shapes.push_back(std::move(shape));
			}
		}

		// The shapes, outlines with holes in them, joined with the cuts or
		// with the cuts taken out of them. The cuts may overlap, and come
		// from union_of().
		std::vector<polygon> combine(std::vector<polygon> const& shapes,
		                             Clipper2Lib::PathsD const& cuts,
		                             Clipper2Lib::ClipType operation) {
			if (cuts.empty()) return shapes;
			Clipper2Lib::ClipperD clipper{precision};
			clipper.AddSubject(paths_of(shapes));
			clipper.AddClip(cuts);
			Clipper2Lib::PolyTreeD tree{};
			clipper.Execute(operation, Clipper2Lib::FillRule::EvenOdd, tree);
			std::vector<polygon> result{};
			collect(tree, result);
			return result;
		}

		// the outlines, which may overlap, joined into ones, which do not
		Clipper2Lib::PathsD union_of(Clipper2Lib::PathsD const& outlines) {
			return Clipper2Lib::Union(outlines, Clipper2Lib::FillRule::NonZero, precision);
		}

		// the outline, with the walls of the list, but the wall `skip`,
		// taken out of it
		Clipper2Lib::PathsD outside_of(ring const& outline,
		                               std::span<wall_shape const> walls,
		                               std::optional<size_t> skip = {}) {
			Clipper2Lib::PathsD others{};
			for (size_t index = 0; index < walls.size(); ++index) {
				if (index == skip || walls[index].width.count() <= touch_epsilon) continue;
				others.push_back(path_of(band_of(walls[index])));
			}
			return Clipper2Lib::Difference({path_of(outline)}, others, Clipper2Lib::FillRule::NonZero, precision);
		}

		// The sill of a hole, looking up at `height`, or its head, looking
		// down: what lies in another hole of the wall, or in another wall
		// reaching above it, is left out.
		std::vector<polygon> close_hole(std::vector<wall_shape> const& walls,
		                                std::span<hole const> holes,
		                                hole const& item,
		                                bool sill) {
			auto const height = sill ? item.bottom : item.top;
			std::vector<wall_shape> others{};
			for (size_t index = 0; index < walls.size(); ++index) {
				auto const& other = walls[index];
				if (index == item.wall || other.invisible || other.height.count() <= height + touch_epsilon) continue;
				others.push_back(other);
			}

			Clipper2Lib::PathsD cuts{};
			for (auto const& other : holes) {
				if (&other == &item) continue;
				// the other hole goes on below the sill, or above the head
				auto const goes_on = sill
				                         ? other.bottom + touch_epsilon < height && height <= other.top + touch_epsilon
				                         : other.bottom - touch_epsilon <= height && height + touch_epsilon < other.top;
				if (goes_on) cuts.push_back(path_of(other.cut));
			}
			for (auto const& other : others) {
				cuts.push_back(path_of(band_of(other)));
			}

			return combine({polygon{item.footprint}}, union_of(cuts), Clipper2Lib::ClipType::Difference);
		}
		// --- the materials of the project ---

		float linear(std::uint8_t channel) {
			auto const value = static_cast<float>(channel) / 255.0f;
			return value <= 0.04045f ? value / 12.92f : std::pow((value + 0.055f) / 1.055f, 2.4f);
		}

		// the deliberately distinct material of plans-schema.md
		constexpr glm::vec4 magenta{1.0f, 0.0f, 1.0f, 1.0f};

		pyxel::gfx::loaded_model::material material_of(std::string const& name, paint const& look) {
			return {
			    .name = name,
			    .base_color = {linear(look.color.r), linear(look.color.g), linear(look.color.b),
			                   static_cast<float>(look.alpha)},
			    .metallic = static_cast<float>(look.metallic),
			    .roughness = static_cast<float>(look.roughness),
			    .alpha = look.alpha < 1.0 ? pyxel::gfx::loaded_model::alpha_mode::blend
			                              : pyxel::gfx::loaded_model::alpha_mode::opaque,
			};
		}

		glm::vec3 linear(color const& shade) { return {linear(shade.r), linear(shade.g), linear(shade.b)}; }

		// the number of a fraction, or what it falls back on for a map,
		// which is not read yet
		float fraction_of(fraction_or_map const& value, double fallback) {
			auto const* number = std::get_if<double>(&value);
			return static_cast<float>(number ? *number : fallback);
		}

		// the tiles, with the picture of a tile, if it can be read, and
		// in magenta, if it cannot, and with the normals of its bump map,
		// if it has one and it can be read
		pyxel::gfx::loaded_model::material material_of(std::string const& name,
		                                               tiles const& look,
		                                               std::optional<size_t> picture,
		                                               std::optional<size_t> normals) {
			pyxel::gfx::loaded_model::material result{
			    .name = name,
			    .base_color = picture ? glm::vec4{1.0f} : magenta,
			    .metallic = fraction_of(look.metallic, 0.0),
			    .roughness = fraction_of(look.roughness, 1.0),
			    .tiles = pyxel::gfx::loaded_model::tiling{
			        .size = {look.size.width.count(), look.size.height.count()},
			        .offset = {look.offset_x.value_or(0_cm).count(), look.offset_y.value_or(0_cm).count()},
			        .grout_width = look.grout ? static_cast<float>(look.grout->width.count()) : 0.0f,
			        .grout_color = look.grout ? linear(look.grout->color) : glm::vec3{},
			        .grout_depth = look.grout ? static_cast<float>(look.grout->depth.count()) : 0.0f,
			    }};
			// the pictures are one tile, which the shader repeats
			using wrap = pyxel::gfx::loaded_model::wrap;
			constexpr pyxel::gfx::loaded_model::sampler one_tile{.wrap_u = wrap::clamp_to_edge,
			                                                     .wrap_v = wrap::clamp_to_edge};
			if (picture)
				result.base_color_texture = pyxel::gfx::loaded_model::texture{.image = *picture, .sampling = one_tile};
			if (normals)
				result.normal_texture = pyxel::gfx::loaded_model::texture{.image = *normals, .sampling = one_tile};
			return result;
		}

		// the three kinds of faces of Materials in plans-schema.md
		enum class face_kind { floor, wall, ceiling };

		// the two strips of Plinths and moldings in plans-schema.md
		enum class strip_kind { plinth, molding };

		// a polygon smaller than this, in square centimeters, is a sliver
		// left by the cuts: a square millimeter
		constexpr double sliver = 1e-2;

		// the outlines, with their holes, of the operation; the slivers are
		// left out
		std::vector<polygon> polygons_of(Clipper2Lib::PathsD const& subject,
		                                 Clipper2Lib::PathsD const& clip,
		                                 Clipper2Lib::ClipType operation) {
			Clipper2Lib::ClipperD clipper{precision};
			clipper.AddSubject(subject);
			if (!clip.empty()) clipper.AddClip(clip);
			Clipper2Lib::PolyTreeD tree{};
			clipper.Execute(operation, Clipper2Lib::FillRule::NonZero, tree);
			std::vector<polygon> result{};
			collect(tree, result);
			std::erase_if(result, [](polygon const& shape) { return std::abs(area_of(shape.front())) < sliver; });
			return result;
		}

		// the shapes, outlines with holes in them, as outlines which do not
		// overlap, the holes turning the other way
		Clipper2Lib::PathsD outlines_of(std::vector<polygon> const& shapes) {
			return Clipper2Lib::Union(paths_of(shapes), Clipper2Lib::FillRule::EvenOdd, precision);
		}

		Clipper2Lib::PathD counter_clockwise(Clipper2Lib::PathD path) {
			if (Clipper2Lib::Area(path) < 0) std::ranges::reverse(path);
			return path;
		}

		// the sides of the wall itself, looking along it; not the normals of
		// its ends, which a wall starting from another one has across the
		// face of that wall
		vec2d left_of(wall_shape const& wall) { return as_vec(glm::vec2{wall.dir.normal_for(wall_side::left)}); }

		// how far to the left of the line of the wall; negative on its right
		double leftwards(wall_shape const& wall, vec2d const& pt) {
			return dot(pt - as_vec(wall.A.origin), left_of(wall));
		}

		// the plan on one side of the line of the wall, as far as it goes
		Clipper2Lib::PathsD half_plane(wall_shape const& wall, bool left) {
			// a kilometer
			static constexpr double far = 1e5;
			auto const origin = as_vec(wall.A.origin);
			auto const dir = as_vec(glm::vec2{wall.dir});
			auto const side = left_of(wall) * (left ? far : -far);
			return {path_of({
			    point_of(origin - far * dir),
			    point_of(origin + far * dir),
			    point_of(origin + far * dir + side),
			    point_of(origin - far * dir + side),
			})};
		}

		double distance(vec2d const& pt, vec2d const& A, vec2d const& B) {
			auto const AB = B - A;
			auto const length = dot(AB, AB);
			auto const ratio = length < 1e-12 ? 0.0 : std::clamp(dot(pt - A, AB) / length, 0.0, 1.0);
			auto const diff = pt - (A + ratio * AB);
			return std::hypot(diff.x, diff.y);
		}

		// The rooms the new faces of a hole go to (see Openings, doors and
		// windows in plans-schema.md), on the left and on the right of its
		// wall; the same room on both sides, when one of them takes all.
		struct owners {
			std::optional<size_t> left{};
			std::optional<size_t> right{};
		};

		// Where the faces of a finished model go: each face takes the material
		// of its room, as Materials in plans-schema.md selects it by the kind
		// of the face, and every material gets a mesh of its own. The faces
		// of the outside take the material of the walls of the rough model,
		// and a face no room takes, or naming a material missing from the
		// project, the deliberately distinct one.
		//
		// The flat faces are split between the rooms by their territories:
		// the floor of the room, with the half of the band of each wall
		// between the line of the wall and a face of the room. What is left
		// goes to the room on the other side of the wall, as a wall between
		// a room and the outside belongs to the room, then, at the corners,
		// to the room of the nearest face.
		class painter {
		public:
			using mesh = pyxel::gfx::loaded_model::mesh;

			painter(blueprint const& project,
			        floor_layout const& layout,
			        pyxel::gfx::loaded_model& model,
			        pyxel::io::file_list& files,
			        picture_reader const& read,
			        std::vector<std::vector<hole>> const& holes)
			    : project_{project}
			    , layout_{layout}
			    , model_{model}
			    , files_{files}
			    , read_{read}
			    , room_of_cycle_(layout.cycles.size(), 0)
			    , territories_(layout.rooms.size())
			    , bands_(layout.rooms.size()) {
				meshes_.push_back({.material = 0});
				model.materials.push_back({.name = "unassigned", .base_color = magenta});
				meshes_.push_back({.material = model.materials.size() - 1});

				for (size_t room = 0; room < layout.rooms.size(); ++room) {
					for (auto const cycle : layout.rooms[room].cycles) {
						if (cycle < room_of_cycle_.size()) room_of_cycle_[cycle] = room;
					}
					if (layout.rooms[room].room_id != room_cycles::outside) map(room);
				}
				find_origins(holes);
			}

			// the mesh of the material of a face of the given kind in the
			// room, coming from the given wall, for a wall face; the one of
			// the deliberately distinct material for no room
			mesh& of(std::optional<size_t> room, face_kind kind, size_t wall = 0) {
				if (!room) return meshes_[unassigned];
				if (outside(*room)) return meshes_[outside_walls];

				std::optional<std::string> name{};
				if (auto const* selected = selected_by(*room); selected && kind == face_kind::wall) {
					auto const& wall_name = layout_.walls[wall].name;
					auto const it = selected->faces.find(wall_name);
					if (!wall_name.empty() && it != selected->faces.end()) name = it->second.material;
				}
				if (!name) name = material_name(*room, kind);
				return name ? named(*name) : meshes_[unassigned];
			}
			mesh& of_cycle(size_t cycle, size_t wall) { return of(room_of_cycle_[cycle], face_kind::wall, wall); }
			std::deque<mesh>& meshes() noexcept { return meshes_; }

			// the mesh of the material of the strip; the one of the
			// deliberately distinct material for a strip without one
			mesh& of(strip const& item) { return item.material ? named(*item.material) : meshes_[unassigned]; }

			// The strip of the given kind along a face of the wall in the
			// room: the one of the override of the wall in the room's
			// `faces`, then the room's own, then the default one; nothing,
			// where the first of them set is `none`, or none is set, and for
			// the outside.
			strip const* strip_of(size_t area, size_t wall, strip_kind kind) const {
				if (outside(area)) return nullptr;
				// true, when the override settles the strip
				auto const settles = [](strip_override const& value, strip const*& result) {
					switch (value.use) {
						case strip_override::mode::inherit:
							return false;
						case strip_override::mode::none:
							result = nullptr;
							return true;
						case strip_override::mode::own:
							break;
					}
					result = &value.own;
					return true;
				};

				strip const* result = nullptr;
				if (auto const* selected = selected_by(area)) {
					auto const& wall_name = layout_.walls[wall].name;
					if (auto const it = selected->faces.find(wall_name);
					    !wall_name.empty() && it != selected->faces.end()) {
						auto const& item = it->second;
						if (settles(kind == strip_kind::plinth ? item.plinth : item.molding, result)) return result;
					}
					if (settles(kind == strip_kind::plinth ? selected->plinth : selected->molding, result))
						return result;
				}
				auto const& fallback =
				    kind == strip_kind::plinth ? project_.settings.defaults.plinth : project_.settings.defaults.molding;
				return fallback ? &*fallback : nullptr;
			}

			// Where the tiles of a face of the given kind in the room start
			// (see Where the tiles start in plans-schema.md): the origin of
			// the room for a face of a wall, and the origin of its group for
			// a floor or a ceiling. The origin of the plan, for no room.
			vec2d tiles_from(std::optional<size_t> room, face_kind kind) const {
				if (!room) return {};
				switch (kind) {
					case face_kind::floor:
						return floor_origins_[*room];
					case face_kind::ceiling:
						return ceiling_origins_[*room];
					case face_kind::wall:
						break;
				}
				return origins_[*room];
			}
			vec2d tiles_from_cycle(size_t cycle) const { return tiles_from(room_of_cycle_[cycle], face_kind::wall); }

			// flat shapes at the given height, split between the rooms
			void lay_split(std::vector<polygon> const& shapes,
			               double height,
			               glm::vec3 const& normal,
			               face_kind kind,
			               size_t wall = 0) {
				if (shapes.empty()) return;
				auto rest = outlines_of(shapes);
				for (auto const* areas : {&territories_, &bands_}) {
					for (size_t room = 0; room < areas->size() && !rest.empty(); ++room) {
						auto const& area = (*areas)[room];
						if (area.empty()) continue;
						for (auto const& shape : polygons_of(rest, area, Clipper2Lib::ClipType::Intersection)) {
							lay(of(room, kind, wall), shape, height, normal, tiles_from(room, kind));
						}
						rest = Clipper2Lib::Difference(rest, area, Clipper2Lib::FillRule::NonZero, precision);
					}
				}
				for (auto const& shape : polygons_of(rest, {}, Clipper2Lib::ClipType::Union)) {
					auto const room = nearest(shape.front());
					lay(of(room, kind, wall), shape, height, normal, tiles_from(room, kind));
				}
			}

			// A face of a wall hidden from the floor up by a lower wall, in
			// parts: a cycle walks around the lower wall, so the face comes
			// in a chain of its own, which goes to the outside.
			//
			// A face across its wall, its end, is split along the line of the
			// wall, each part going to the room of the face of the wall on its
			// side. Any other face is split by the rooms of the faces nearest
			// to the space in front of it, which split it where the lower wall
			// between two rooms meets it, along the line of that wall.
			std::vector<std::pair<wall_face, std::optional<size_t>>> split_hidden(wall_face const& face) const {
				auto const A = as_vec(face.A);
				auto const AB = as_vec(face.B) - A;
				auto const length = std::hypot(AB.x, AB.y);
				if (length < touch_epsilon) return {{face, nearest(A)}};
				auto const dir = AB * (1 / length);

				auto const point_at = [&](double u) {
					auto const pt = A + u * dir;
					return point_2d{.x = as_cm(pt.x), .y = as_cm(pt.y)};
				};
				auto const& wall = layout_.walls[face.parent];
				if (std::abs(dot(dir, as_vec(glm::vec2{wall.dir}))) < 0.5) {
					auto const from = leftwards(wall, A);
					auto const to = leftwards(wall, as_vec(face.B));
					auto const line = from == to ? 0.0 : std::clamp(from / (from - to), 0.0, 1.0) * length;
					std::vector<std::pair<wall_face, std::optional<size_t>>> result{};
					for (auto const [low, high] : {std::pair{0.0, line}, std::pair{line, length}}) {
						if (high - low < touch_epsilon) continue;
						auto part = face;
						part.A = point_at(low);
						part.B = point_at(high);
						auto const middle = A + ((low + high) / 2) * dir;
						auto room = nearest(middle, face.parent);
						result.push_back({part, room ? room : nearest(middle)});
					}
					return result;
				}

				// half a millimeter in front of the face, which looks to the
				// left of A→B
				auto const front = vec2d{dir.y, -dir.x} * 0.05;
				auto const room_at = [&](double u) { return nearest(A + u * dir + front); };

				// a sample every half a centimeter, with the changes found
				// between them to a hundredth of a millimeter
				auto const steps = std::max(8.0, std::ceil(length / 0.5));
				auto const step = length / steps;
				std::vector<std::pair<double, std::optional<size_t>>> starts{{0.0, room_at(step / 2)}};
				for (auto index = 1.0, previous = step / 2; index < steps; ++index) {
					auto const u = (index + 0.5) * step;
					auto const room = room_at(u);
					if (room != starts.back().second) {
						auto low = previous;
						auto high = u;
						while (high - low > 1e-3) {
							auto const middle = (low + high) / 2;
							(room_at(middle) == starts.back().second ? low : high) = middle;
						}
						starts.push_back({(low + high) / 2, room});
					}
					previous = u;
				}

				std::vector<std::pair<wall_face, std::optional<size_t>>> result{};
				for (size_t index = 0; index < starts.size(); ++index) {
					auto part = face;
					part.A = point_at(starts[index].first);
					part.B = index + 1 < starts.size() ? point_at(starts[index + 1].first) : face.B;
					result.push_back({part, starts[index].second});
				}
				return result;
			}

			owners of(hole const& item) const {
				auto const& wall = layout_.walls[item.wall];
				std::vector<double> left(layout_.rooms.size());
				std::vector<double> right(layout_.rooms.size());
				for (size_t room = 0; room < layout_.rooms.size(); ++room) {
					for (auto const cycle : layout_.rooms[room].cycles) {
						if (cycle >= layout_.cycles.size()) continue;
						for (auto const& face : layout_.cycles[cycle]) {
							if (face.parent != item.wall) continue;
							auto const A = as_vec(face.A);
							auto const B = as_vec(face.B);
							auto const [low, high] = std::minmax({along(wall, A), along(wall, B)});
							auto const overlap = std::min(high, item.end) - std::max(low, item.start);
							if (overlap <= touch_epsilon) continue;
							(leftwards(wall, (A + B) * 0.5) > 0 ? left : right)[room] += overlap;
						}
					}
				}

				auto const best = [](std::vector<double> const& overlaps) -> std::optional<size_t> {
					auto const it = std::ranges::max_element(overlaps);
					if (it == overlaps.end() || *it <= 0.0) return std::nullopt;
					return static_cast<size_t>(it - overlaps.begin());
				};
				auto const on_left = best(left);
				auto const on_right = best(right);
				if (!on_left || !on_right) {
					auto const room = on_left ? on_left : on_right;
					return {room, room};
				}
				// a wall between a room and the outside belongs to the room, so
				// does the hole through it, with a model or without one
				if (outside(*on_left)) return {on_right, on_right};
				if (outside(*on_right)) return {on_left, on_left};
				if (item.has_model) {
					// a model set into the right side of the wall opens into the
					// room on its left
					auto const room = item.side == wall_side::right ? on_left : on_right;
					return {room, room};
				}
				return {on_left, on_right};
			}

			// flat faces of a hole, split along the line of its wall, when it
			// stands between the rooms
			void lay_hole(std::vector<polygon> const& shapes,
			              double height,
			              glm::vec3 const& normal,
			              hole const& item,
			              owners const& rooms,
			              face_kind kind) {
				if (rooms.left == rooms.right) {
					auto& target = of(rooms.left, kind, item.wall);
					auto const from = tiles_from(rooms.left, kind);
					for (auto const& shape : shapes) {
						lay(target, shape, height, normal, from);
					}
					return;
				}
				auto const outlines = outlines_of(shapes);
				auto const& wall = layout_.walls[item.wall];
				for (auto const left : {true, false}) {
					auto const& room = left ? rooms.left : rooms.right;
					auto& target = of(room, kind, item.wall);
					auto const from = tiles_from(room, kind);
					for (auto const& shape :
					     polygons_of(outlines, half_plane(wall, left), Clipper2Lib::ClipType::Intersection)) {
						lay(target, shape, height, normal, from);
					}
				}
			}

			// a side of a hole, as line_sides() places it
			void stand_hole(vec2d const& origin,
			                vec2d const& across,
			                rect const& cell,
			                hole const& item,
			                owners const& rooms) {
				if (rooms.left == rooms.right) {
					stand(of(rooms.left, face_kind::wall, item.wall), origin, across, cell,
					      tiles_from(rooms.left, face_kind::wall));
					return;
				}
				// 0 lies on the line of the wall
				auto const positive_is_left = dot(across, left_of(layout_.walls[item.wall])) > 0;
				auto const& positive = positive_is_left ? rooms.left : rooms.right;
				auto const& negative = positive_is_left ? rooms.right : rooms.left;
				stand(of(negative, face_kind::wall, item.wall), origin, across,
				      {.u0 = cell.u0, .u1 = std::min(cell.u1, 0.0), .z0 = cell.z0, .z1 = cell.z1},
				      tiles_from(negative, face_kind::wall));
				stand(of(positive, face_kind::wall, item.wall), origin, across,
				      {.u0 = std::max(cell.u0, 0.0), .u1 = cell.u1, .z0 = cell.z0, .z1 = cell.z1},
				      tiles_from(positive, face_kind::wall));
			}

		private:
			struct face_line {
				vec2d A;
				vec2d B;
				size_t room;
				size_t wall;
			};

			// the territory of the room, and the whole bands of the walls
			// behind its faces
			void map(size_t room) {
				Clipper2Lib::PathsD floor{};
				Clipper2Lib::PathsD halves{};
				Clipper2Lib::PathsD bands{};
				for (auto const cycle : layout_.rooms[room].cycles) {
					if (cycle >= layout_.cycles.size()) continue;
					auto area = 0.0;
					auto const outline = ring_of(layout_.cycles[cycle], area);
					if (!outline.empty()) floor.push_back(path_of(outline));

					for (auto const& face : layout_.cycles[cycle]) {
						auto const& wall = layout_.walls[face.parent];
						auto const A = as_vec(face.A);
						auto const B = as_vec(face.B);
						// the invisible walls split the rooms, too
						if (!face.hidden_below) faces_.push_back({.A = A, .B = B, .room = room, .wall = face.parent});
						if (wall.invisible || wall.width.count() <= touch_epsilon) continue;

						// a face across the wall, such as its end, has no band; the
						// braces keep the values, as minmax() of two arguments
						// refers to them, and they are gone after this line
						auto const [low, high] = std::minmax({along(wall, A), along(wall, B)});
						if (high - low < touch_epsilon) continue;
						auto const band = slice(wall, band_of(wall), low, high);
						if (band.size() < 3) continue;
						auto const side = leftwards(wall, (A + B) * 0.5) < 0 ? -1.0 : 1.0;
						auto const half =
						    cut_off(band, [&](point const& pt) { return side * leftwards(wall, vec_of(pt)); });
						if (half.size() >= 3) halves.push_back(counter_clockwise(path_of(half)));
						bands.push_back(counter_clockwise(path_of(band)));
					}
				}
				territories_[room] =
				    Clipper2Lib::Union(Clipper2Lib::Union(floor, Clipper2Lib::FillRule::EvenOdd, precision), halves,
				                       Clipper2Lib::FillRule::NonZero, precision);
				bands_[room] = union_of(bands);
			}

			bool outside(size_t room) const noexcept { return layout_.rooms[room].room_id == room_cycles::outside; }

			// the room of the project selecting the area; nothing for an area
			// selected by no room, which takes the defaults, and the outside
			plans::room const* selected_by(size_t area) const noexcept {
				auto const id = layout_.rooms[area].room_id;
				return id < project_.floor_plan.rooms.size() ? &project_.floor_plan.rooms[id] : nullptr;
			}

			// the name of the material of the faces of the given kind in the
			// room, but for the faces of the walls it names in its `faces`
			std::optional<std::string> material_name(size_t area, face_kind kind) const {
				auto const member = kind == face_kind::floor  ? &face_materials::floor
				                    : kind == face_kind::wall ? &face_materials::walls
				                                              : &face_materials::ceiling;
				std::optional<std::string> name{};
				if (auto const* selected = selected_by(area)) name = (selected->materials).*member;
				if (!name) name = (project_.settings.defaults.materials).*member;
				return name;
			}

			// The origins of the tiles of every room (see Where the tiles start
			// in plans-schema.md). A room starts its tiles at the smallest x
			// and y of the ends of its faces. The floors of the rooms joined by
			// an invisible wall or an opening from the floor up, giving the
			// same material, make one group, which starts its tiles at the
			// smallest origin of its rooms, and so do the ceilings, joined by
			// an invisible wall or an opening up to the top of its wall.
			void find_origins(std::vector<std::vector<hole>> const& holes) {
				auto const count = layout_.rooms.size();
				origins_.assign(count, vec2d{});
				for (size_t room = 0; room < count; ++room) {
					std::optional<vec2d> low{};
					for (auto const cycle : layout_.rooms[room].cycles) {
						if (cycle >= layout_.cycles.size()) continue;
						for (auto const& face : layout_.cycles[cycle]) {
							if (face.hidden_below) continue;
							for (auto const& end : {as_vec(face.A), as_vec(face.B)}) {
								low = low ? vec2d{std::min(low->x, end.x), std::min(low->y, end.y)} : end;
							}
						}
					}
					if (low) origins_[room] = *low;
				}

				// the stretches of every wall the faces of the rooms lie on,
				// with the side of the wall each of them looks from
				struct stretch {
					size_t room;
					double low;
					double high;
					bool left;
				};
				std::vector<std::vector<stretch>> stretches(layout_.walls.size());
				for (size_t room = 0; room < count; ++room) {
					if (outside(room)) continue;
					for (auto const cycle : layout_.rooms[room].cycles) {
						if (cycle >= layout_.cycles.size()) continue;
						for (auto const& face : layout_.cycles[cycle]) {
							if (face.hidden_below) continue;
							auto const& wall = layout_.walls[face.parent];
							auto const A = as_vec(face.A);
							auto const B = as_vec(face.B);
							auto const [low, high] = std::minmax({along(wall, A), along(wall, B)});
							if (high - low < touch_epsilon) continue;
							// the face looks to the left of A→B; an invisible
							// wall has its faces on its line, so its side is told
							// by the way the face looks, not by where it lies
							auto const AB = B - A;
							auto const looks = vec2d{AB.y, -AB.x};
							stretches[face.parent].push_back(
							    {.room = room, .low = low, .high = high, .left = dot(looks, left_of(wall)) > 0});
						}
					}
				}

				for (auto const kind : {face_kind::floor, face_kind::ceiling}) {
					std::vector<size_t> parent(count);
					for (size_t room = 0; room < count; ++room) {
						parent[room] = room;
					}
					auto const root = [&](size_t room) {
						while (parent[room] != room) {
							room = parent[room] = parent[parent[room]];
						}
						return room;
					};

					// the rooms on both sides of the wall, facing each other
					// between `start` and `end`, with the same material
					auto const join = [&](size_t wall, double start, double end) {
						auto const& items = stretches[wall];
						for (size_t first = 0; first < items.size(); ++first) {
							for (size_t second = first + 1; second < items.size(); ++second) {
								auto const& lhs = items[first];
								auto const& rhs = items[second];
								if (lhs.left == rhs.left || lhs.room == rhs.room) continue;
								auto const low = std::max({lhs.low, rhs.low, start});
								auto const high = std::min({lhs.high, rhs.high, end});
								if (high - low <= touch_epsilon) continue;
								if (material_name(lhs.room, kind) != material_name(rhs.room, kind)) continue;
								parent[root(lhs.room)] = root(rhs.room);
							}
						}
					};

					for (size_t wall = 0; wall < layout_.walls.size(); ++wall) {
						auto const& shape = layout_.walls[wall];
						if (shape.invisible) {
							static constexpr auto far = std::numeric_limits<double>::max() / 4;
							join(wall, -far, far);
							continue;
						}
						for (auto const& item : holes[wall]) {
							auto const opens = kind == face_kind::floor
							                       ? item.bottom <= touch_epsilon
							                       : item.top >= shape.height.count() - touch_epsilon;
							if (opens) join(wall, item.start, item.end);
						}
					}

					std::vector<std::optional<vec2d>> lows(count);
					for (size_t room = 0; room < count; ++room) {
						auto& low = lows[root(room)];
						auto const& origin = origins_[room];
						low = low ? vec2d{std::min(low->x, origin.x), std::min(low->y, origin.y)} : origin;
					}
					auto& result = kind == face_kind::floor ? floor_origins_ : ceiling_origins_;
					result.resize(count);
					for (size_t room = 0; room < count; ++room) {
						result[room] = *lows[root(room)];
					}
				}
			}

			// the room of the face nearest to the outline
			std::optional<size_t> nearest(ring const& outline) const {
				auto center = vec2d{};
				for (auto const& pt : outline) {
					center = center + vec_of(pt) * (1.0 / static_cast<double>(outline.size()));
				}
				return nearest(center);
			}

			// the room of the face nearest to the point, of the given wall
			// only, if there is one; nothing, with no room but the outside
			std::optional<size_t> nearest(vec2d const& center, std::optional<size_t> only = {}) const {
				std::optional<size_t> result{};
				auto best = std::numeric_limits<double>::max();
				for (auto const& [A, B, room, wall] : faces_) {
					if (only && wall != *only) continue;
					auto const length = distance(center, A, B);
					if (length >= best) continue;
					best = length;
					result = room;
				}
				return result;
			}

			// the mesh of the outside, in the material of the walls of the rough
			// model, and the one of the deliberately distinct material
			static constexpr size_t outside_walls = 0;
			static constexpr size_t unassigned = 1;

			// the mesh of the material of the project, which the first face
			// naming it adds to the model; the deliberately distinct one for a
			// name missing from the project
			mesh& named(std::string const& name) {
				if (auto const it = by_name_.find(name); it != by_name_.end()) return meshes_[it->second];

				material const* found = nullptr;
				if (auto const& library = project_.floor_plan.materials) {
					if (auto const it = library->find(name); it != library->end()) found = &it->second;
				}

				auto index = unassigned;
				if (found) {
					model_.materials.push_back(std::visit(
					    [&](auto const& look) {
						    if constexpr (std::is_same_v<std::remove_cvref_t<decltype(look)>, tiles>) {
							    // the picture, then the bump map, as they are listed
							    auto const base = picture(look.base.path);
							    return material_of(name, look, base, normals(look));
						    } else {
							    return material_of(name, look);
						    }
					    },
					    found->look));
					index = meshes_.size();
					meshes_.push_back({.material = model_.materials.size() - 1});
				}
				by_name_.emplace(name, index);
				return meshes_[index];
			}

			// the image of the picture in the model, read on its first use
			std::optional<size_t> picture(std::filesystem::path const& path) {
				if (auto const it = pictures_.find(path); it != pictures_.end()) return it->second;
				std::optional<size_t> result{};
				if (auto image = read(path)) result = add(std::move(*image));
				pictures_.emplace(path, result);
				return result;
			}

			// the image of the normals of the bump map of the tiles in the
			// model, made on the first use of the bump map with the size and
			// the depth of the tiles
			std::optional<size_t> normals(tiles const& look) {
				if (!look.bump_map || !look.max_depth) return std::nullopt;
				auto key = std::tuple{look.bump_map->path, look.size.width, look.size.height, *look.max_depth};
				if (auto const it = normals_.find(key); it != normals_.end()) return it->second;
				std::optional<size_t> result{};
				if (auto const image = read(look.bump_map->path)) {
					auto made = normals_of(*image, look.size, *look.max_depth);
					if (!made.pixels.empty()) result = add(std::move(made));
				}
				normals_.emplace(std::move(key), result);
				return result;
			}

			// a picture, with its file on the list
			std::optional<pyxel::gfx::loaded_model::image> read(std::filesystem::path const& path) {
				std::error_code ec{};
				files_.add(path, std::filesystem::exists(path, ec));
				return read_(path);
			}

			size_t add(pyxel::gfx::loaded_model::image&& image) {
				model_.images.push_back(std::move(image));
				return model_.images.size() - 1;
			}

			blueprint const& project_;
			floor_layout const& layout_;
			pyxel::gfx::loaded_model& model_;
			pyxel::io::file_list& files_;
			picture_reader const& read_;
			std::map<std::filesystem::path, std::optional<size_t>> pictures_{};
			std::map<std::tuple<std::filesystem::path, length, length, length>, std::optional<size_t>> normals_{};
			// kept in place, as the faces lay into them while new ones come
			std::deque<mesh> meshes_{};
			std::map<std::string, size_t, std::less<>> by_name_{};
			// the index into the rooms of the layout
			std::vector<size_t> room_of_cycle_{};
			std::vector<Clipper2Lib::PathsD> territories_{};
			std::vector<Clipper2Lib::PathsD> bands_{};
			std::vector<face_line> faces_{};
			// where the tiles start, by the index into the rooms of the layout
			std::vector<vec2d> origins_{};
			std::vector<vec2d> floor_origins_{};
			std::vector<vec2d> ceiling_origins_{};
		};

		// --- the plinths and the moldings ---

		// The end of the faces lying on each other, starting at `position`:
		// the faces in conflict follow each other in a cycle.
		size_t conflict_end(std::vector<wall_face> const& cycle, size_t position) {
			auto end = position + 1;
			while (end < cycle.size() && walks_again(cycle[end - 1], cycle[end])) {
				++end;
			}
			return end;
		}

		// Of the faces lying on each other, starting at `position`, the one
		// of the visible wall coming first in `walls`, as Materials in
		// plans-schema.md has the part where walls overlap come from it.
		size_t first_of_conflict(std::vector<wall_shape> const& walls,
		                         std::vector<wall_face> const& cycle,
		                         size_t position) {
			auto result = position;
			for (auto index = position + 1; index < conflict_end(cycle, position); ++index) {
				auto const& face = cycle[index];
				auto const& best = cycle[result];
				if (walls[face.parent].invisible) continue;
				if (walls[best.parent].invisible || face.parent < best.parent) result = index;
			}
			return result;
		}

		// Sweeps the plinths and the moldings of the rooms along their faces
		// (see Plinths and moldings in plans-schema.md).
		class strip_layer {
		public:
			strip_layer(painter& paints,
			            floor_layout const& layout,
			            std::vector<std::vector<hole>> const& holes,
			            double ceiling)
			    : paints_{paints}, layout_{layout}, holes_{holes}, ceiling_{ceiling} {}

			void lay() {
				for (size_t area = 0; area < layout_.rooms.size(); ++area) {
					if (layout_.rooms[area].room_id == room_cycles::outside) continue;
					for (auto const cycle : layout_.rooms[area].cycles) {
						if (cycle >= layout_.cycles.size()) continue;
						for (auto const kind : {strip_kind::plinth, strip_kind::molding}) {
							lay(area, layout_.cycles[cycle], kind);
						}
					}
				}
			}

		private:
			// a piece of a run, with the strip it carries
			struct segment {
				strips::piece piece{};
				strip const* item{};
			};

			void lay(size_t area, std::vector<wall_face> const& cycle, strip_kind kind) {
				std::vector<segment> segments{};
				for (size_t position = 0; position < cycle.size();) {
					auto const end = conflict_end(cycle, position);
					auto const& face = cycle[first_of_conflict(layout_.walls, cycle, position)];
					auto const* item = reaches(face, kind) ? resolve(area, cycle, position, end, kind) : nullptr;
					position = end;
					if (!item) continue;

					auto const A = as_vec(face.A);
					auto const AB = as_vec(face.B) - A;
					auto const length = std::hypot(AB.x, AB.y);
					if (length < touch_epsilon) continue;
					auto const dir = AB * (1 / length);
					for (auto const& [low, high] : stretches(face, kind)) {
						segments.push_back({.piece = {.A = A + low * dir, .B = A + high * dir}, .item = item});
					}
				}
				if (segments.empty()) return;

				// the segments are joined, where one ends where the next one
				// starts with the same strip; a cycle, which comes back to its
				// first segment, starts after a break, if it has one
				auto const joins = [](segment const& lhs, segment const& rhs) {
					return same_point(as_point(lhs.piece.B), as_point(rhs.piece.A)) && *lhs.item == *rhs.item;
				};
				auto const wraps = joins(segments.back(), segments.front());
				size_t first_break = 0;
				for (size_t index = 1; index < segments.size() && first_break == 0; ++index) {
					if (!joins(segments[index - 1], segments[index])) first_break = index;
				}
				if (wraps && first_break == 0) {
					sweep(segments, {.closed = true}, kind);
					return;
				}
				if (wraps) {
					std::ranges::rotate(segments, segments.begin() + static_cast<std::ptrdiff_t>(first_break));
				}

				std::vector<segment> current{};
				for (auto const& item : segments) {
					if (!current.empty() && !joins(current.back(), item)) {
						sweep(current, {}, kind);
						current.clear();
					}
					current.push_back(item);
				}
				sweep(current, {}, kind);
			}

			void sweep(std::vector<segment> const& segments, strips::run along, strip_kind kind) {
				if (segments.empty()) return;
				for (auto const& item : segments) {
					along.pieces.push_back(item.piece);
				}
				auto const& item = *segments.front().item;
				auto const plinth = kind == strip_kind::plinth;
				strips::sweep(paints_.of(item), along, item.profile, plinth ? 0.0 : ceiling_,
				              plinth ? strips::surface::floor : strips::surface::ceiling);
			}

			// A plinth runs along a face reaching the floor, which a face
			// hidden from the floor up by a lower wall does not, and a
			// molding along a face of a wall reaching the ceiling. No strip
			// runs along an invisible wall.
			bool reaches(wall_face const& face, strip_kind kind) const {
				auto const& wall = layout_.walls[face.parent];
				if (wall.invisible) return false;
				if (kind == strip_kind::plinth) return !face.hidden_below;
				return wall.height.count() >= ceiling_ - touch_epsilon;
			}

			// The strip of the faces lying on each other between `position`
			// and `end`: the one strip, where only one of them has it, or
			// they all have the same, and else the strips merged into one
			// solid, with the material of the largest profile, and of the
			// wall first in `walls`, of the profiles of the same size.
			strip const* resolve(size_t area,
			                     std::vector<wall_face> const& cycle,
			                     size_t position,
			                     size_t end,
			                     strip_kind kind) {
				struct candidate {
					strip const* item;
					size_t wall;
				};
				std::vector<candidate> found{};
				for (auto index = position; index < end; ++index) {
					auto const& face = cycle[index];
					if (!reaches(face, kind)) continue;
					auto const* item = paints_.strip_of(area, face.parent, kind);
					if (item && item->profile.size() >= 2) found.push_back({.item = item, .wall = face.parent});
				}
				if (found.empty()) return nullptr;
				std::ranges::sort(found, {}, &candidate::wall);

				auto const* result = found.front().item;
				auto const differs = [&](candidate const& other) { return *other.item != *result; };
				if (std::ranges::any_of(found, differs)) {
					strip merged{.profile = result->profile, .material = result->material};
					auto largest = strips::area_of(result->profile);
					for (auto const& other : found | std::views::drop(1)) {
						merged.profile = strips::union_of(merged.profile, other.item->profile);
						if (auto const size = strips::area_of(other.item->profile); size > largest + touch_epsilon) {
							largest = size;
							merged.material = other.item->material;
						}
					}
					result = &merged_.emplace_back(std::move(merged));
				}
				return result;
			}

			// The stretches of the face, from its point A, where a strip of the
			// given kind runs along it: but where a hole of its wall reaches
			// the floor, for a plinth, or the top of the wall, for a molding,
			// as long as the face does not lie in another wall there, which
			// stays whole, as raise() has it.
			std::vector<std::pair<double, double>> stretches(wall_face const& face, strip_kind kind) const {
				auto const& wall = layout_.walls[face.parent];
				auto const A = as_vec(face.A);
				auto const AB = as_vec(face.B) - A;
				auto const length = std::hypot(AB.x, AB.y);
				auto const dir = AB * (1 / length);
				auto const from = along(wall, A);
				auto const step = dot(dir, as_vec(glm::vec2{wall.dir}));

				std::vector<std::pair<double, double>> cuts{};
				for (auto const& item : holes_[face.parent]) {
					auto const opens = kind == strip_kind::plinth ? item.bottom <= touch_epsilon
					                                              : item.top >= wall.height.count() - touch_epsilon;
					if (!opens) continue;
					if (std::abs(step) < 1e-9) {
						// across the wall, at its end
						if (from < item.start - touch_epsilon || from > item.end + touch_epsilon) continue;
						cuts.push_back({0.0, length});
						continue;
					}
					auto const first = (item.start - from) / step;
					auto const second = (item.end - from) / step;
					auto const low = std::max(0.0, std::min(first, second));
					auto const high = std::min(length, std::max(first, second));
					if (high - low >= touch_epsilon) cuts.push_back({low, high});
				}

				std::vector<std::pair<double, double>> kept{};
				for (size_t index = 0; !cuts.empty() && index < layout_.walls.size(); ++index) {
					auto const& other = layout_.walls[index];
					if (index == face.parent || other.invisible || other.width.count() <= touch_epsilon) continue;
					if (kind == strip_kind::molding && other.height.count() < ceiling_ - touch_epsilon) continue;
					if (auto const part = inside(band_of(other), A, dir, 0, length, true)) kept.push_back(*part);
				}

				std::vector<double> breaks{0.0, length};
				for (auto const& [low, high] : std::array{std::span{cuts}, std::span{kept}} | std::views::join) {
					breaks.push_back(low);
					breaks.push_back(high);
				}
				std::ranges::sort(breaks);
				auto const covers = [](std::vector<std::pair<double, double>> const& list, double at) {
					return std::ranges::any_of(
					    list, [at](auto const& part) { return part.first <= at && at <= part.second; });
				};

				std::vector<std::pair<double, double>> result{};
				for (size_t index = 0; index + 1 < breaks.size(); ++index) {
					auto const low = breaks[index];
					auto const high = breaks[index + 1];
					if (high - low < touch_epsilon) continue;
					auto const middle = (low + high) / 2;
					if (covers(cuts, middle) && !covers(kept, middle)) continue;
					if (!result.empty() && result.back().second >= low - touch_epsilon) {
						result.back().second = high;
					} else {
						result.push_back({low, high});
					}
				}
				return result;
			}

			painter& paints_;
			floor_layout const& layout_;
			std::vector<std::vector<hole>> const& holes_;
			// the height of the ceiling, in centimeters
			double ceiling_{};
			// the strips merged from the faces lying on each other, kept in
			// place for the segments pointing to them
			std::deque<strip> merged_{};
		};

		// the project, for a finished model, with the files of its pictures
		// and their reader
		struct painting {
			blueprint const& project;
			pyxel::io::file_list& files;
			picture_reader const& read;
		};

		pyxel::gfx::loaded_model build_model(floor_layout const& layout, painting const* colors) {
			pyxel::gfx::loaded_model result{};
			result.nodes.push_back({.name = "walls"});
			result.materials.push_back({.name = "walls", .base_color = {0.8f, 0.8f, 0.8f, 1.0f}});
			result.materials.push_back({.name = "plugs", .base_color = {0.0f, 0.0f, 0.0f, 1.0f}});
			result.materials.push_back({.name = "rooms", .base_color = {1.0f, 1.0f, 1.0f, 1.0f}});

			auto const holes = holes_of(layout.walls);

			// the faces of a rough model go into the meshes of the walls and of
			// the rooms; the ones of a finished model, into the meshes of their
			// materials, which come after the rest
			pyxel::gfx::loaded_model::mesh walls{.material = 0};
			std::optional<painter> paints{};
			if (colors) paints.emplace(colors->project, layout, result, colors->files, colors->read, holes);

			std::vector<std::vector<owners>> hole_owners(holes.size());
			if (paints) {
				for (size_t index = 0; index < holes.size(); ++index) {
					for (auto const& item : holes[index]) {
						hole_owners[index].push_back(paints->of(item));
					}
				}
			}
			auto const owners_of = [&](hole const& item) -> owners const& {
				auto const& cuts = holes[item.wall];
				return hole_owners[item.wall][static_cast<size_t>(&item - cuts.data())];
			};

			for (size_t index = 0; index < layout.cycles.size(); ++index) {
				wall_face const* previous = nullptr;
				auto const& cycle = layout.cycles[index];
				for (size_t position = 0; position < cycle.size(); ++position) {
					auto const& face = cycle[position];
					auto const& wall = layout.walls[face.parent];
					if (wall.invisible) continue;
					auto& target = paints ? paints->of_cycle(index, face.parent) : walls;
					auto const& cuts = holes[face.parent];
					if (face.hidden_below) {
						auto const bottom = face.hidden_below->count();
						if (!paints) {
							raise(target, layout.walls, face, cuts, bottom, wall.height.count());
							continue;
						}
						for (auto const& [part, room] : paints->split_hidden(face)) {
							raise(paints->of(room, face_kind::wall, face.parent), layout.walls, part, cuts, bottom,
							      wall.height.count(), paints->tiles_from(room, face_kind::wall));
						}
						continue;
					}

					if (previous && walks_again(*previous, face)) continue;
					previous = &face;
					// of the faces lying on each other, the one of the wall
					// first in `walls` is raised
					auto const& raised = cycle[first_of_conflict(layout.walls, cycle, position)];
					auto const& raised_wall = layout.walls[raised.parent];
					raise(paints ? paints->of_cycle(index, raised.parent) : walls, layout.walls, raised,
					      holes[raised.parent], 0.0, raised_wall.height.count(),
					      paints ? paints->tiles_from_cycle(index) : vec2d{});
				}
			}
			for (auto const& cuts : holes) {
				for (auto const& item : cuts) {
					line_sides(layout.walls, cuts, item,
					           [&](vec2d const& origin, vec2d const& across, rect const& cell) {
						           if (paints) {
							           paints->stand_hole(origin, across, cell, item, owners_of(item));
						           } else {
							           stand(walls, origin, across, cell);
						           }
					           });
				}
			}

			// a hole opening the floor or the ceiling into it, with the part of
			// the floor or the ceiling it opens
			struct opened {
				hole const* item;
				Clipper2Lib::PathsD part;
			};

			std::vector<wall_shape> visible{};
			std::vector<size_t> visible_index{};
			std::optional<double> tallest{};
			for (size_t index = 0; index < layout.walls.size(); ++index) {
				auto const& wall = layout.walls[index];
				if (wall.invisible) continue;
				visible.push_back(wall);
				visible_index.push_back(index);
				auto const height = wall.height.count();
				if (!tallest || *tallest < height) tallest = height;
			}

			pyxel::gfx::loaded_model::mesh plugs{.material = 1};
			pyxel::gfx::loaded_model::mesh rooms{.material = 2};
			if (tallest) {
				// a hole from the floor up opens the floor of the room into it,
				// and one up to the ceiling, the ceiling; both are taken away
				// from the plugs and the tops of the lower walls, but where
				// another wall stands in the hole
				std::vector<opened> floor_parts{};
				std::vector<opened> ceiling_parts{};
				Clipper2Lib::PathsD floor_cuts{};
				Clipper2Lib::PathsD ceiling_cuts{};
				std::vector<wall_shape> full_height{};
				std::vector<size_t> full_height_index{};
				for (size_t index = 0; index < visible.size(); ++index) {
					if (visible[index].height.count() < *tallest - touch_epsilon) continue;
					full_height.push_back(visible[index]);
					full_height_index.push_back(visible_index[index]);
				}

				auto const position = [](std::vector<size_t> const& indices, size_t wall) -> std::optional<size_t> {
					auto const it = std::ranges::find(indices, wall);
					if (it == indices.end()) return std::nullopt;
					return static_cast<size_t>(it - indices.begin());
				};

				for (auto const& cuts : holes) {
					for (auto const& item : cuts) {
						auto const height = layout.walls[item.wall].height.count();
						if (item.bottom <= touch_epsilon) {
							auto part = outside_of(item.cut, visible, position(visible_index, item.wall));
							floor_cuts.insert(floor_cuts.end(), part.begin(), part.end());
							floor_parts.push_back({.item = &item, .part = std::move(part)});
						}
						if (item.top >= height - touch_epsilon) {
							if (auto const self = position(full_height_index, item.wall)) {
								auto part = outside_of(item.cut, full_height, self);
								ceiling_cuts.insert(ceiling_cuts.end(), part.begin(), part.end());
								ceiling_parts.push_back({.item = &item, .part = std::move(part)});
							}
						}
					}
				}
				floor_cuts = union_of(floor_cuts);
				ceiling_cuts = union_of(ceiling_cuts);

				// a lower wall ends with a top of its own, which shows; any part
				// of it inside a taller wall stays hidden in there
				for (size_t index = 0; index < visible.size(); ++index) {
					auto const& wall = visible[index];
					auto const height = wall.height.count();
					if (height >= *tallest - touch_epsilon || wall.width.count() <= touch_epsilon) continue;

					Clipper2Lib::PathsD cuts{};
					for (auto const& item : holes[visible_index[index]]) {
						if (item.top >= height - touch_epsilon) cuts.push_back(path_of(item.cut));
					}
					auto const lids = combine({lid_of(wall)}, union_of(cuts), Clipper2Lib::ClipType::Difference);
					if (paints) {
						paints->lay_split(lids, height, up, face_kind::wall, visible_index[index]);
						continue;
					}
					for (auto const& shape : lids) {
						lay(walls, shape, height, up);
					}
				}

				// the floor or the ceiling of the rooms, split between them, and
				// the parts the holes open, each going where its hole goes
				auto const paint_rooms = [&](std::vector<polygon> const& shapes, std::vector<opened> const& parts,
				                             double height, glm::vec3 const& normal, face_kind kind) {
					paints->lay_split(shapes, height, normal, kind);
					auto laid = outlines_of(shapes);
					for (auto const& [item, part] : parts) {
						auto const left = polygons_of(part, laid, Clipper2Lib::ClipType::Difference);
						paints->lay_hole(left, height, normal, *item, owners_of(*item), kind);
						laid = Clipper2Lib::Union(laid, part, Clipper2Lib::FillRule::NonZero, precision);
					}
				};

				// the walls up to the ceiling are cut there, and at the floor; a
				// room gets a ceiling only where the walls around it reach it
				auto const top = shapes_of(full_height);
				for (auto const& shape : combine(top.footprint, ceiling_cuts, Clipper2Lib::ClipType::Difference)) {
					lay(plugs, shape, *tallest, up);
				}
				if (paints) {
					paint_rooms(top.rooms, ceiling_parts, *tallest, down, face_kind::ceiling);
				} else {
					for (auto const& shape : combine(top.rooms, ceiling_cuts, Clipper2Lib::ClipType::Union)) {
						lay(rooms, shape, *tallest, down);
					}
				}

				auto const bottom = shapes_of(visible);
				for (auto const& shape : combine(bottom.footprint, floor_cuts, Clipper2Lib::ClipType::Difference)) {
					lay(plugs, shape, 0.0, down);
				}
				if (paints) {
					paint_rooms(bottom.rooms, floor_parts, 0.0, up, face_kind::floor);
				} else {
					for (auto const& shape : combine(bottom.rooms, floor_cuts, Clipper2Lib::ClipType::Union)) {
						lay(rooms, shape, 0.0, up);
					}
				}
			}

			// the sills and the heads come after every side of the walls, each
			// of which is a rectangle of its own
			for (auto const& cuts : holes) {
				for (auto const& item : cuts) {
					auto const height = layout.walls[item.wall].height.count();
					for (auto const sill : {true, false}) {
						if (sill ? item.bottom <= touch_epsilon : item.top >= height - touch_epsilon) continue;
						auto const level = sill ? item.bottom : item.top;
						auto const shapes = close_hole(layout.walls, cuts, item, sill);
						if (paints) {
							paints->lay_hole(shapes, level, sill ? up : down, item, owners_of(item), face_kind::wall);
							continue;
						}
						for (auto const& shape : shapes) {
							lay(walls, shape, level, sill ? up : down);
						}
					}
				}
			}

			// the plinths and the moldings come last, so their materials
			// follow the ones of the faces
			if (paints && tallest) strip_layer{*paints, layout, holes, *tallest}.lay();

			std::vector<pyxel::gfx::loaded_model::mesh*> order{&walls, &plugs, &rooms};
			if (paints) {
				for (auto& mesh : paints->meshes()) {
					order.push_back(&mesh);
				}
			}
			for (auto* mesh : order) {
				if (mesh->indices.empty()) continue;
				result.nodes.front().meshes.push_back(result.meshes.size());
				result.meshes.push_back(std::move(*mesh));
			}
			return result;
		}
	}  // namespace

	pyxel::gfx::loaded_model rough_model(floor_layout const& layout) { return build_model(layout, nullptr); }

	pyxel::gfx::loaded_model finished_model(blueprint const& project,
	                                        floor_layout const& layout,
	                                        pyxel::io::file_list& files,
	                                        picture_reader const& read) {
		painting const colors{.project = project, .files = files, .read = read};
		return build_model(layout, &colors);
	}
}  // namespace plans
