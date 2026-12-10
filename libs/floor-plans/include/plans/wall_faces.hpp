// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <cstddef>
#include <optional>
#include <plans/values.hpp>
#include <plans/wall_shapes.hpp>
#include <span>
#include <vector>

namespace plans {
	struct wall_face {
		point_2d A;
		point_2d B;
		// the index of the wall in the list of walls, the same in the blueprint and in the result of
		// place_walls(); it gives the wall's name, used by the face overrides, and tells whether the
		// face belongs to an invisible wall
		size_t parent;
		// true for an edge running along the wall, false for one across it, such as the end of a
		// wall; when one of two coinciding lines has to go, the strong one stays, and from two lines
		// of the same strength, they are kept until wall overrides are taken into account
		bool strong;
		// index to the next conflicting wall face, if multiple faces have the same strength
		struct conflict {
			size_t cycle{};
			size_t index{};
		};
		std::optional<conflict> conflicts_with{};
		// the height, up to which a lower wall standing against this face hides it, like an
		// installation frame in front of a full wall; only the part above it can be seen. Such a
		// face lies behind the outline of the lower wall, which the cycle walks around, so it does
		// not take part in the walk: it follows the face of the cycle ending where it starts
		std::optional<length> hidden_below{};
	};

	std::vector<std::vector<wall_face>> outlines(std::span<wall_shape const> const& placed_walls);
}  // namespace plans
