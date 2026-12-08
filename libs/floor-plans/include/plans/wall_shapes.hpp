// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <glm/glm.hpp>
#include <plans/blueprint.hpp>
#include <plans/floor_plan.hpp>
#include <plans/values.hpp>
#include <string>
#include <vector>

namespace plans {
	struct dir_vec : glm::vec2 {
		using glm::vec2::vec2;

		bool operator==(dir_vec const&) const noexcept = default;

		static dir_vec from_angle(angle direction) {
			auto const sine = static_cast<float>(sin(direction));
			auto const cosine = static_cast<float>(cos(direction));
			return {cosine, sine};
		}

		dir_vec operator-() const noexcept { return {-x, -y}; }

		dir_vec normal_for(wall_side side) const noexcept { return normal_for_(side == wall_side::left); }
		// calling with measurement_line::inner is an error
		dir_vec normal_for(measurement_line line) const noexcept { return normal_for_(line == measurement_line::left); }

	private:
		dir_vec normal_for_(bool left_side) const noexcept { return left_side ? dir_vec{y, -x} : dir_vec{-y, x}; }
	};

	inline point_2d operator*(length length, dir_vec const& dir) {
		return point_2d{.x = length * dir.x, .y = length * dir.y};
	}

	struct wall_shape;

	struct endpoint {
		point_2d origin{};
		dir_vec dir_from_parent{};
		length width{};
		point_2d exposed_left{};
		point_2d exposed_right{};

		dir_vec normal(wall_side side) const { return dir_from_parent.normal_for(side); }
		point_2d to_side(wall_side side) const { return origin + (width / 2) * normal(side); }
		void reset_exposed_origins() {
			exposed_left = to_side(wall_side::left);
			exposed_right = to_side(wall_side::right);
		}

		// pushes each exposed origin along `dir` out of the footprint of the
		// given wall, if it starts inside; true, if any of them moved
		bool move_origins(wall_shape const&, dir_vec const& dir);

		point_2d const& exposed_side(wall_side side) const noexcept {
			return side == wall_side::left ? exposed_left : exposed_right;
		}

		bool operator==(endpoint const&) const noexcept = default;

		friend endpoint operator+(endpoint const& lhs, point_2d const& offset) {
			// the exposed origins are not part of the movement, as each new endpoint
			// needs to reset exposed origins anyway
			return {
			    .origin = lhs.origin + offset,
			    .dir_from_parent = lhs.dir_from_parent,
			    .width = lhs.width,
			};
		}
	};

	struct wall_shape {
		std::string name{};
		endpoint A{};
		endpoint B{};
		angle direction{};
		dir_vec dir{};
		// 0 for an invisible wall, like the width
		length width{};
		length height{};
		length elevation{};
		bool invisible{};
		// as the wall declares them
		std::vector<opening> openings{};

		bool operator==(wall_shape const&) const noexcept = default;
	};

	std::vector<wall_shape> place_walls(blueprint const& blueprint);
}  // namespace plans
