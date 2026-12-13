// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <cmath>
#include <numbers>
#include <plans/placements.hpp>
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
				});
			}
		}
		return result;
	}
}  // namespace plans
