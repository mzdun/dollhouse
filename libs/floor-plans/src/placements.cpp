// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <algorithm>
#include <cmath>
#include <numbers>
#include <optional>
#include <plans/placements.hpp>
#include <string>
#include <type_traits>
#include <variant>
#include <vector>

namespace plans {
	namespace {
		// centimeters of the plan in meters of the model space
		constexpr float meters(length value) noexcept { return static_cast<float>(value.count() / 100.0); }

		// A rotation around one axis of the model space, by `degrees`
		// clockwise on the plan, which is the negative of the right-hand
		// rule: `first` and `second` are the axes, which a positive angle
		// of the right-hand rule turns the first towards the second.
		glm::mat4 turned(double degrees, int first, int second) {
			auto const radians = -degrees * std::numbers::pi / 180.0;
			auto const cosine = static_cast<float>(std::cos(radians));
			auto const sine = static_cast<float>(std::sin(radians));
			glm::mat4 result{1.0f};
			result[first][first] = cosine;
			result[first][second] = sine;
			result[second][first] = -sine;
			result[second][second] = cosine;
			return result;
		}

		constexpr int X = 0;
		constexpr int Y = 1;
		constexpr int Z = 2;

		glm::mat4 matrix_of(translation const& step) {
			glm::mat4 result{1.0f};
			result[3] = glm::vec4{meters(step.x.value_or(length{})), meters(step.vert.value_or(length{})),
			                      meters(step.y.value_or(length{})), 1.0f};
			return result;
		}

		glm::mat4 matrix_of(rotation const& step) {
			glm::mat4 result{1.0f};
			// right-hand rule: X turns Y towards Z, Y turns Z towards X,
			// and Z turns X towards Y
			if (step.x) result *= turned(step.x->count(), Y, Z);
			if (step.y) result *= turned(step.y->count(), X, Y);
			if (step.vert) result *= turned(step.vert->count(), Z, X);
			return result;
		}

		glm::mat4 matrix_of(scaling const& step) {
			glm::mat4 result{1.0f};
			result[X][X] = static_cast<float>(step.x.value_or(1.0));
			result[Y][Y] = static_cast<float>(step.vert.value_or(1.0));
			result[Z][Z] = static_cast<float>(step.y.value_or(1.0));
			return result;
		}

		// the bounding rectangle of the floor of a room, around the ends of
		// its faces, as the ones above a lower wall do not touch the floor;
		// in every area the room selects
		struct rectangle {
			glm::dvec2 min{};
			glm::dvec2 max{};
		};

		std::optional<rectangle> floor_of(floor_layout const& layout, size_t room) {
			std::optional<rectangle> result{};
			for (auto const& area : layout.rooms) {
				if (area.room_id != room) continue;
				for (auto const cycle : area.cycles) {
					if (cycle >= layout.cycles.size()) continue;
					for (auto const& face : layout.cycles[cycle]) {
						if (face.hidden_below) continue;
						for (auto const& end : {face.A, face.B}) {
							glm::dvec2 const point{end.x.count(), end.y.count()};
							if (!result) {
								result = rectangle{point, point};
								continue;
							}
							result->min = glm::min(result->min, point);
							result->max = glm::max(result->max, point);
						}
					}
				}
			}
			return result;
		}

		// the corner of the floor a top-level node starts from: the turns
		// clockwise move it from the top-left one to the top-right one,
		// then the bottom-right one and the bottom-left one
		glm::dvec2 corner_of(rectangle const& floor, transform_list const& steps) {
			auto degrees = 0.0;
			for (auto const& step : steps) {
				if (auto const* turn = std::get_if<rotation>(&step); turn && turn->vert) degrees += turn->vert->count();
			}
			auto const quarters = static_cast<long long>(std::llround(degrees / 90.0));
			switch (((quarters % 4) + 4) % 4) {
				case 1:
					return {floor.max.x, floor.min.y};
				case 2:
					return floor.max;
				case 3:
					return {floor.min.x, floor.max.y};
				default:
					break;
			}
			return floor.min;
		}

		// the node and its children, under the matrix of its parent
		void place(blueprint const& project,
		           node const& item,
		           std::string const& room,
		           glm::mat4 const& parent,
		           std::vector<placement>& result) {
			auto const matrix = parent * matrix_of(item.transform);
			if (item.model) {
				auto const& models = project.floor_plan.models;
				if (auto const model = models.find(*item.model); model != models.end()) {
					result.push_back({
					    .name = item.name,
					    .room = room,
					    .where = item.where,
					    .model = *item.model,
					    .matrix = matrix * matrix_of(model->second.setup),
					    .wires = item.wires,
					});
				}
			}
			for (auto const& child : item.children)
				place(project, child, room, matrix, result);
		}
	}  // namespace

	glm::mat4 matrix_of(transform_list const& steps) {
		glm::mat4 result{1.0f};
		for (auto const& step : steps) {
			result *= std::visit([](auto const& item) { return matrix_of(item); }, step);
		}
		return result;
	}

	std::vector<placement> opening_placements(blueprint const& project, floor_layout const& layout) {
		std::vector<placement> result{};
		auto const& models = project.floor_plan.models;
		for (auto const& wall : layout.walls) {
			// along the wall, and the right side of it, on the plan
			auto const along = glm::dvec2{wall.dir.x, wall.dir.y};
			auto const origin = glm::dvec2{wall.A.origin.x.count(), wall.A.origin.y.count()};

			for (auto const& opening : wall.openings) {
				if (!opening.model) continue;
				auto const model = models.find(*opening.model);
				if (model == models.end()) continue;

				// where the hole starts, as the faces of the walls cut it
				auto const side = opening.measured_side.value_or(wall_side::right);
				auto const& reference = wall.A.exposed_side(side);
				auto const start = glm::dot(glm::dvec2{reference.x.count(), reference.y.count()} - origin, along) +
				                   opening.offset.count();
				auto const middle = origin + along * (start + opening.width.count() / 2.0);

				// X of the model along the wall, Z to its right side, which
				// is (-y, x) of the direction on the plan
				glm::mat4 matrix{1.0f};
				matrix[X] = glm::vec4{static_cast<float>(along.x), 0.0f, static_cast<float>(along.y), 0.0f};
				matrix[Z] = glm::vec4{static_cast<float>(-along.y), 0.0f, static_cast<float>(along.x), 0.0f};
				matrix[3] = glm::vec4{static_cast<float>(middle.x / 100.0), meters(opening.elevation),
				                      static_cast<float>(middle.y / 100.0), 1.0f};
				if (opening.side == wall_side::left) matrix *= turned(180.0, Z, X);
				if (opening.opens == plans::opening::direction::to_right) matrix *= matrix_of(scaling{.x = -1.0});

				result.push_back({
				    .name = opening.name,
				    .where = opening.where,
				    .model = *opening.model,
				    .matrix = matrix * matrix_of(model->second.setup),
				    .wires = opening.wires,
				});
			}
		}
		return result;
	}

	std::vector<placement> node_placements(blueprint const& project, floor_layout const& layout) {
		std::vector<placement> result{};
		auto const& rooms = project.floor_plan.rooms;
		for (auto const& top : project.floor_plan.nodes) {
			if (!top.room) continue;
			auto const room = std::ranges::find(rooms, *top.room, &plans::room::name);
			if (room == rooms.end()) continue;
			auto const floor = floor_of(layout, static_cast<size_t>(room - rooms.begin()));
			if (!floor) continue;

			auto const corner = corner_of(*floor, top.transform);
			glm::mat4 origin{1.0f};
			origin[3] =
			    glm::vec4{static_cast<float>(corner.x / 100.0), 0.0f, static_cast<float>(corner.y / 100.0), 1.0f};
			place(project, top, *top.room, origin, result);
		}
		return result;
	}
}  // namespace plans
