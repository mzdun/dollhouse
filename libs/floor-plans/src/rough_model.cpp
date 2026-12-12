// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <plans/rough_model.hpp>

#include <clipper2/clipper.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <mapbox/earcut.hpp>
#include <optional>
#include <plans/geometry.hpp>
#include <ranges>
#include <span>
#include <utility>
#include <vector>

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

		// Two triangles, counter-clockwise seen from the side the rectangle
		// looks at, as glTF 2 has the front faces. The rectangle stands on
		// the line from `origin` along `along`, a unit vector, and looks to
		// the left of it: (dy, -dx) on the plan.
		void stand(pyxel::gfx::loaded_model::mesh& mesh, vec2d const& origin, vec2d const& along, rect const& r) {
			if (r.u1 - r.u0 < touch_epsilon || r.z1 - r.z0 < touch_epsilon) return;

			auto const A = origin + r.u0 * along;
			auto const B = origin + r.u1 * along;
			auto const normal = glm::vec3{static_cast<float>(along.y), 0.0f, static_cast<float>(-along.x)};
			auto const first = static_cast<unsigned>(mesh.positions.size());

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
		// face looks to the left.
		void raise(pyxel::gfx::loaded_model::mesh& mesh,
		           std::vector<wall_shape> const& walls,
		           wall_face const& face,
		           std::span<hole const> holes,
		           double bottom,
		           double top) {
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
				stand(mesh, A, dir, cell);
			}
		}

		// Lays a flat polygon at the given height, looking up or down. Each
		// triangle is wound counter-clockwise, seen from where it looks: the
		// lids and the plugs from the top spin one way, the plugs from the
		// bottom the other.
		void lay(pyxel::gfx::loaded_model::mesh& mesh, polygon const& shape, double height, glm::vec3 const& normal) {
			auto const triangles = mapbox::earcut<unsigned>(shape);
			if (triangles.empty()) return;

			auto const first = static_cast<unsigned>(mesh.positions.size());
			for (auto const& outline : shape) {
				for (auto const& [x, y] : outline) {
					mesh.positions.push_back({meters(x), meters(height), meters(y)});
				}
			}
			mesh.normals.resize(mesh.positions.size(), normal);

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
		// which the hole does not cut, is left out.
		void line_sides(pyxel::gfx::loaded_model::mesh& mesh,
		                std::vector<wall_shape> const& walls,
		                std::span<hole const> holes,
		                hole const& item) {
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
					stand(mesh, origin, across, cell);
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
		void close_hole(pyxel::gfx::loaded_model::mesh& mesh,
		                std::vector<wall_shape> const& walls,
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

			auto const shapes = combine({polygon{item.footprint}}, union_of(cuts), Clipper2Lib::ClipType::Difference);
			for (auto const& shape : shapes) {
				lay(mesh, shape, height, sill ? up : down);
			}
		}
	}  // namespace

	pyxel::gfx::loaded_model rough_model(floor_layout const& layout) {
		pyxel::gfx::loaded_model result{};
		result.nodes.push_back({.name = "walls"});
		result.materials.push_back({.name = "walls", .base_color = {0.8f, 0.8f, 0.8f, 1.0f}});
		result.materials.push_back({.name = "plugs", .base_color = {0.0f, 0.0f, 0.0f, 1.0f}});
		result.materials.push_back({.name = "rooms", .base_color = {1.0f, 1.0f, 1.0f, 1.0f}});

		auto const holes = holes_of(layout.walls);

		pyxel::gfx::loaded_model::mesh walls{.material = 0};
		for (auto const& cycle : layout.cycles) {
			wall_face const* previous = nullptr;
			for (auto const& face : cycle) {
				auto const& wall = layout.walls[face.parent];
				if (wall.invisible) continue;
				auto const& cuts = holes[face.parent];
				if (face.hidden_below) {
					raise(walls, layout.walls, face, cuts, face.hidden_below->count(), wall.height.count());
					continue;
				}

				if (previous && walks_again(*previous, face)) continue;
				previous = &face;
				raise(walls, layout.walls, face, cuts, 0.0, wall.height.count());
			}
		}
		for (auto const& cuts : holes) {
			for (auto const& item : cuts) {
				line_sides(walls, layout.walls, cuts, item);
			}
		}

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
						auto const part = outside_of(item.cut, visible, position(visible_index, item.wall));
						floor_cuts.insert(floor_cuts.end(), part.begin(), part.end());
					}
					if (item.top >= height - touch_epsilon) {
						if (auto const self = position(full_height_index, item.wall)) {
							auto const part = outside_of(item.cut, full_height, self);
							ceiling_cuts.insert(ceiling_cuts.end(), part.begin(), part.end());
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
				for (auto const& shape : combine({lid_of(wall)}, union_of(cuts), Clipper2Lib::ClipType::Difference)) {
					lay(walls, shape, height, up);
				}
			}

			// the walls up to the ceiling are cut there, and at the floor; a
			// room gets a ceiling only where the walls around it reach it
			auto const top = shapes_of(full_height);
			for (auto const& shape : combine(top.footprint, ceiling_cuts, Clipper2Lib::ClipType::Difference)) {
				lay(plugs, shape, *tallest, up);
			}
			for (auto const& shape : combine(top.rooms, ceiling_cuts, Clipper2Lib::ClipType::Union)) {
				lay(rooms, shape, *tallest, down);
			}

			auto const bottom = shapes_of(visible);
			for (auto const& shape : combine(bottom.footprint, floor_cuts, Clipper2Lib::ClipType::Difference)) {
				lay(plugs, shape, 0.0, down);
			}
			for (auto const& shape : combine(bottom.rooms, floor_cuts, Clipper2Lib::ClipType::Union)) {
				lay(rooms, shape, 0.0, up);
			}
		}

		// the sills and the heads come after every side of the walls, each
		// of which is a rectangle of its own
		for (auto const& cuts : holes) {
			for (auto const& item : cuts) {
				auto const height = layout.walls[item.wall].height.count();
				if (item.bottom > touch_epsilon) close_hole(walls, layout.walls, cuts, item, true);
				if (item.top < height - touch_epsilon) close_hole(walls, layout.walls, cuts, item, false);
			}
		}

		for (auto* mesh : {&walls, &plugs, &rooms}) {
			if (mesh->indices.empty()) continue;
			result.nodes.front().meshes.push_back(result.meshes.size());
			result.meshes.push_back(std::move(*mesh));
		}
		return result;
	}
}  // namespace plans
