// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <plans/room_faces.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <format>
#include <limits>
#include <numbers>
#include <optional>
#include <plans/geometry.hpp>
#include <queue>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace std::literals;

namespace plans {
	namespace {
		constexpr size_t named_walls = 3;

		// "W1", "W1 and W3" or "W1, W3 and W7"
		std::string list_of(std::vector<std::string> const& names, size_t count) {
			std::string result{};
			for (size_t index = 0; index < count; ++index) {
				if (index > 0) result += index + 1 == count ? " and " : ", ";
				result += names[index];
			}
			return result;
		}

		// "an area enclosed by walls W1, W3, partition and others was selected by more than one room"
		std::string ambiguous_message(std::vector<std::string> const& walls) {
			std::string enclosed{};
			if (!walls.empty()) {
				auto const shown = std::min(walls.size(), named_walls);
				enclosed = walls.size() == 1 ? " enclosed by wall " : " enclosed by walls ";
				if (walls.size() > shown) {
					for (size_t index = 0; index < shown; ++index) {
						if (index > 0) enclosed += ", ";
						enclosed += walls[index];
					}
					enclosed += " and others";
				} else {
					enclosed += list_of(walls, shown);
				}
			}

			return std::format("an area{} was selected by more than one room", enclosed);
		}
	}  // namespace

	ambiguous_area::ambiguous_area(std::vector<std::string> walls, std::vector<claim> claims)
	    : std::runtime_error{ambiguous_message(walls)}, walls_{std::move(walls)}, claims_{std::move(claims)} {}

	plans::diagnostics ambiguous_area::diagnostics() const {
		plans::diagnostics result{};
		result.reserve(claims_.size() + 1);

		if (walls_.size() > named_walls) {
			result.push_back(
			    {.message = std::format("the area is enclosed by walls {}", list_of(walls_, walls_.size()))});
		}

		for (auto const& claim : claims_) {
			result.push_back({
			    .where = claim.where,
			    .message = claim.room.empty() ? "a room without a name selects the area"s
			                                  : std::format("room `{}` selects the area", claim.room),
			});
		}

		return result;
	}

	namespace {
		bool same_point(point_2d const& lhs, point_2d const& rhs) {
			auto const diff = as_vec(lhs) - as_vec(rhs);
			return std::hypot(diff.x, diff.y) <= touch_epsilon;
		}

		// the faces in conflict follow each other in a cycle, and all but the
		// first of them walk the same edge again
		bool walks_again(wall_face const& previous, wall_face const& face) {
			return previous.conflicts_with && face.conflicts_with && same_point(previous.A, face.A) &&
			       same_point(previous.B, face.B);
		}

		struct cycle_shape {
			// the corners, each edge once
			std::vector<vec2d> polygon{};
			// positive, when the cycle runs clockwise on the screen, as the
			// plan's Y grows downwards
			double area{};
			// a point on the cycle, to tell which other cycles it lies in
			vec2d probe{};
			bool closed{};

			// around an area of the plan, instead of around the walls
			bool around_area() const noexcept { return closed && area < -touch_epsilon; }
			bool can_contain() const noexcept { return closed && std::abs(area) > touch_epsilon; }

			// even-odd rule; the probe of another cycle never lies on this one,
			// as two cycles never share a point
			bool contains(vec2d const& pt) const noexcept {
				auto inside = false;
				auto const size = polygon.size();
				for (size_t index = 0, prev = size - 1; index < size; prev = index++) {
					auto const& lhs = polygon[index];
					auto const& rhs = polygon[prev];
					if ((lhs.y > pt.y) == (rhs.y > pt.y)) continue;
					auto const x = lhs.x + (pt.y - lhs.y) * (rhs.x - lhs.x) / (rhs.y - lhs.y);
					if (pt.x < x) inside = !inside;
				}
				return inside;
			}
		};

		cycle_shape shape_of(std::vector<wall_face> const& cycle) {
			cycle_shape result{};
			if (cycle.empty()) return result;

			// the faces hidden behind a lower wall are not a part of the outline
			wall_face const* last = nullptr;
			for (size_t index = 0; index < cycle.size(); ++index) {
				auto const& face = cycle[index];
				if (face.hidden_below) continue;
				if (last && walks_again(*last, face)) continue;
				result.polygon.push_back(as_vec(face.A));
				last = &face;
			}
			if (!last) return result;

			auto const size = result.polygon.size();
			for (size_t index = 0; index < size; ++index) {
				result.area += cross(result.polygon[index], result.polygon[(index + 1) % size]);
			}
			result.area /= 2;

			auto const& first = cycle.front();
			result.probe = 0.5 * (as_vec(first.A) + as_vec(first.B));
			result.closed = same_point(last->B, first.A);
			return result;
		}

		// the smallest of the cycles the given one lies in
		std::optional<size_t> parent_of(std::vector<cycle_shape> const& shapes, size_t child) {
			auto const& shape = shapes[child];
			if (!shape.closed) return std::nullopt;

			std::optional<size_t> result{};
			for (size_t index = 0; index < shapes.size(); ++index) {
				auto const& candidate = shapes[index];
				if (index == child || !candidate.can_contain()) continue;
				if (std::abs(candidate.area) <= std::abs(shape.area)) continue;
				if (result && std::abs(candidate.area) >= std::abs(shapes[*result].area)) continue;
				if (candidate.contains(shape.probe)) result = index;
			}
			return result;
		}

		// an area of the plan, with the structures standing free inside it
		struct area {
			std::vector<size_t> cycles{};
			// by index, in the order of the walls
			std::set<size_t> parents{};
			std::set<std::string_view> walls{};
			size_t room{room_cycles::defaults};
		};

		bool selects(room const& room, std::set<std::string_view> const& walls) {
			auto const has = [&walls](std::string const& name) { return walls.contains(name); };
			return std::ranges::all_of(room.touches, has) && std::ranges::none_of(room.avoids, has);
		}
	}  // namespace

	std::vector<room_cycles> room_faces(std::span<std::vector<wall_face> const> const& cycles,
	                                    std::span<wall_shape const> const& placed_walls,
	                                    std::span<room const> const& rooms) {
		std::vector<cycle_shape> shapes{};
		shapes.reserve(cycles.size());
		for (auto const& cycle : cycles) {
			shapes.push_back(shape_of(cycle));
		}

		std::vector<room_cycles> result{{}};
		auto& outside = result.front();

		// each cycle around an area starts one, and the cycles around the
		// walls standing in the area join it; every other cycle is outside
		std::vector<area> areas{};
		std::vector<std::optional<size_t>> area_of(cycles.size());
		for (size_t index = 0; index < cycles.size(); ++index) {
			if (!shapes[index].around_area()) continue;
			area_of[index] = areas.size();
			areas.push_back({.cycles = {index}});
		}
		for (size_t index = 0; index < cycles.size(); ++index) {
			if (shapes[index].around_area()) continue;
			auto const parent = parent_of(shapes, index);
			if (parent && area_of[*parent]) {
				areas[*area_of[*parent]].cycles.push_back(index);
			} else {
				outside.cycles.push_back(index);
			}
		}

		for (auto& area : areas) {
			for (auto const cycle : area.cycles) {
				for (auto const& face : cycles[cycle]) {
					auto const& name = placed_walls[face.parent].name;
					if (name.empty()) continue;
					area.parents.insert(face.parent);
					area.walls.insert(name);
				}
			}

			std::vector<size_t> selected_by{};
			for (size_t room_id = 0; room_id < rooms.size(); ++room_id) {
				if (selects(rooms[room_id], area.walls)) selected_by.push_back(room_id);
			}

			if (selected_by.size() > 1) {
				std::vector<std::string> walls{};
				walls.reserve(area.parents.size());
				for (auto const parent : area.parents) {
					walls.push_back(placed_walls[parent].name);
				}

				std::vector<ambiguous_area::claim> claims{};
				claims.reserve(selected_by.size());
				for (auto const room_id : selected_by) {
					claims.push_back({.room = rooms[room_id].name, .where = rooms[room_id].where});
				}

				throw ambiguous_area{std::move(walls), std::move(claims)};
			}

			area.room = selected_by.empty() ? room_cycles::defaults : selected_by.front();
		}

		for (size_t room_id = 0; room_id < rooms.size(); ++room_id) {
			for (auto& area : areas) {
				if (area.room != room_id) continue;
				result.push_back({.room_id = room_id, .cycles = std::move(area.cycles)});
			}
		}

		for (auto& area : areas) {
			if (area.room != room_cycles::defaults) continue;
			result.push_back({.room_id = room_cycles::defaults, .cycles = std::move(area.cycles)});
		}

		return result;
	}
}  // namespace plans

namespace plans {
	namespace {
		// even-odd over every ring, so a point inside a pillar standing in the
		// room is not on its floor
		bool on_floor(std::vector<cycle_shape> const& rings, vec2d const& pt) {
			auto inside = false;
			for (auto const& ring : rings) {
				if (ring.contains(pt)) inside = !inside;
			}
			return inside;
		}

		double distance_to_segment(vec2d const& pt, vec2d const& A, vec2d const& B) {
			auto const AB = B - A;
			auto const length = dot(AB, AB);
			auto const t = length > 0 ? std::clamp(dot(pt - A, AB) / length, 0.0, 1.0) : 0.0;
			auto const diff = pt - (A + t * AB);
			return std::hypot(diff.x, diff.y);
		}

		// positive on the floor, negative off it
		double signed_distance(std::vector<cycle_shape> const& rings, vec2d const& pt) {
			auto result = std::numeric_limits<double>::infinity();
			for (auto const& ring : rings) {
				auto const size = ring.polygon.size();
				for (size_t index = 0, prev = size - 1; index < size; prev = index++) {
					result = std::min(result, distance_to_segment(pt, ring.polygon[prev], ring.polygon[index]));
				}
			}
			return on_floor(rings, pt) ? result : -result;
		}

		struct cell {
			vec2d center;
			// half of the side
			double half;
			// from the center to the nearest wall
			double distance;
			// the farthest any point of the cell can be from the walls
			double potential;

			cell(vec2d const& center, double half, std::vector<cycle_shape> const& rings)
			    : center{center}
			    , half{half}
			    , distance{signed_distance(rings, center)}
			    , potential{distance + half * std::numbers::sqrt2} {}

			bool operator<(cell const& rhs) const noexcept { return potential < rhs.potential; }
		};

		vec2d centroid(cycle_shape const& ring) {
			vec2d sum{};
			auto const size = ring.polygon.size();
			for (size_t index = 0; index < size; ++index) {
				auto const& lhs = ring.polygon[index];
				auto const& rhs = ring.polygon[(index + 1) % size];
				sum = sum + cross(lhs, rhs) * (lhs + rhs);
			}
			return (1.0 / (6.0 * ring.area)) * sum;
		}
	}  // namespace

	std::optional<point_2d> pole_of_inaccessibility(std::span<std::vector<wall_face> const> const& cycles,
	                                                room_cycles const& room,
	                                                double precision) {
		if (room.room_id == room_cycles::outside || room.cycles.empty()) return std::nullopt;

		std::vector<cycle_shape> rings{};
		rings.reserve(room.cycles.size());
		for (auto const id : room.cycles) {
			rings.push_back(shape_of(cycles[id]));
		}

		auto const& floor = rings.front();
		if (!floor.around_area() || floor.polygon.empty()) return std::nullopt;

		auto min = floor.polygon.front();
		auto max = min;
		for (auto const& pt : floor.polygon) {
			min = {std::min(min.x, pt.x), std::min(min.y, pt.y)};
			max = {std::max(max.x, pt.x), std::max(max.y, pt.y)};
		}

		auto const size = max - min;
		auto const side = std::min(size.x, size.y);
		if (side <= touch_epsilon) return as_point(min);

		// the whole bounding box in square cells, with the centroid and the
		// middle of the box as the first guesses
		std::priority_queue<cell> queue{};
		auto const half = side / 2;
		for (auto x = min.x; x < max.x; x += side) {
			for (auto y = min.y; y < max.y; y += side) {
				queue.emplace(vec2d{x + half, y + half}, half, rings);
			}
		}

		auto best = cell{centroid(floor), 0, rings};
		if (cell const middle{min + 0.5 * size, 0, rings}; middle.distance > best.distance) best = middle;

		// splits every cell which may still hold a point better than the best
		// one by more than the precision
		while (!queue.empty()) {
			auto const current = queue.top();
			queue.pop();

			if (current.distance > best.distance) best = current;
			if (current.potential - best.distance <= precision) continue;

			auto const quarter = current.half / 2;
			for (auto const dx : {-quarter, quarter}) {
				for (auto const dy : {-quarter, quarter}) {
					queue.emplace(current.center + vec2d{dx, dy}, quarter, rings);
				}
			}
		}

		return as_point(best.center);
	}
}  // namespace plans
