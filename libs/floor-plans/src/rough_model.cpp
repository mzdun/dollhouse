// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <plans/rough_model.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <mapbox/earcut.hpp>
#include <optional>
#include <plans/geometry.hpp>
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

		// Two triangles, counter-clockwise seen from the side the face looks
		// at, as glTF 2 has the front faces. The face runs clockwise around
		// its wall on the plan, so its wall lies to the right of A→B, and the
		// face looks to the left: (dy, -dx) on the plan.
		void raise(pyxel::gfx::loaded_model::mesh& mesh, wall_face const& face, double bottom, double top) {
			auto const A = as_vec(face.A);
			auto const B = as_vec(face.B);
			auto const AB = B - A;
			auto const length = std::hypot(AB.x, AB.y);
			if (length < touch_epsilon || top - bottom < touch_epsilon) return;

			auto const normal = glm::vec3{static_cast<float>(AB.y / length), 0.0f, static_cast<float>(-AB.x / length)};
			auto const first = static_cast<unsigned>(mesh.positions.size());

			mesh.positions.insert(mesh.positions.end(), {
			                                                {meters(A.x), meters(bottom), meters(A.y)},
			                                                {meters(A.x), meters(top), meters(A.y)},
			                                                {meters(B.x), meters(bottom), meters(B.y)},
			                                                {meters(B.x), meters(top), meters(B.y)},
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

		using point = std::array<double, 2>;
		using ring = std::vector<point>;
		// the outline first, the holes in it after it, as earcut takes them
		using polygon = std::vector<ring>;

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

			auto const size = result.size();
			for (size_t index = 0; index < size; ++index) {
				auto const& [ax, ay] = result[index];
				auto const& [bx, by] = result[(index + 1) % size];
				area += ax * by - ay * bx;
			}
			area /= 2;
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

		// the footprint of a wall, from above
		polygon lid_of(wall_shape const& wall) {
			auto const corner = [](point_2d const& pt) {
				auto const vec = as_vec(pt);
				return point{vec.x, vec.y};
			};
			return {{
			    corner(wall.A.to_side(wall_side::left)),
			    corner(wall.B.to_side(wall_side::left)),
			    corner(wall.B.to_side(wall_side::right)),
			    corner(wall.A.to_side(wall_side::right)),
			}};
		}
	}  // namespace

	pyxel::gfx::loaded_model rough_model(floor_layout const& layout) {
		pyxel::gfx::loaded_model result{};
		result.nodes.push_back({.name = "walls"});
		result.materials.push_back({.name = "walls", .base_color = {0.8f, 0.8f, 0.8f, 1.0f}});
		result.materials.push_back({.name = "plugs", .base_color = {0.0f, 0.0f, 0.0f, 1.0f}});
		result.materials.push_back({.name = "rooms", .base_color = {1.0f, 1.0f, 1.0f, 1.0f}});

		pyxel::gfx::loaded_model::mesh walls{.material = 0};
		for (auto const& cycle : layout.cycles) {
			wall_face const* previous = nullptr;
			for (auto const& face : cycle) {
				auto const& wall = layout.walls[face.parent];
				if (wall.invisible) continue;
				if (face.hidden_below) {
					raise(walls, face, face.hidden_below->count(), wall.height.count());
					continue;
				}

				if (previous && walks_again(*previous, face)) continue;
				previous = &face;
				raise(walls, face, 0.0, wall.height.count());
			}
		}

		std::vector<wall_shape> visible{};
		std::optional<double> tallest{};
		for (auto const& wall : layout.walls) {
			if (wall.invisible) continue;
			visible.push_back(wall);
			auto const height = wall.height.count();
			if (!tallest || *tallest < height) tallest = height;
		}

		pyxel::gfx::loaded_model::mesh plugs{.material = 1};
		pyxel::gfx::loaded_model::mesh rooms{.material = 2};
		if (tallest) {
			// a lower wall ends with a top of its own, which shows; any part
			// of it inside a taller wall stays hidden in there
			std::vector<wall_shape> full_height{};
			for (auto const& wall : visible) {
				auto const height = wall.height.count();
				if (height >= *tallest - touch_epsilon) {
					full_height.push_back(wall);
				} else if (wall.width.count() > touch_epsilon) {
					lay(walls, lid_of(wall), height, up);
				}
			}

			// the walls up to the ceiling are cut there, and at the floor; a
			// room gets a ceiling only where the walls around it reach it
			auto const top = shapes_of(full_height);
			for (auto const& shape : top.footprint) {
				lay(plugs, shape, *tallest, up);
			}
			for (auto const& shape : top.rooms) {
				lay(rooms, shape, *tallest, down);
			}

			auto const bottom = shapes_of(visible);
			for (auto const& shape : bottom.footprint) {
				lay(plugs, shape, 0.0, down);
			}
			for (auto const& shape : bottom.rooms) {
				lay(rooms, shape, 0.0, up);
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
