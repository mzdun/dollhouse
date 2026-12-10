// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <plans/blueprint.hpp>
#include <plans/room_faces.hpp>
#include <plans/wall_faces.hpp>
#include <plans/wall_shapes.hpp>
#include <vector>

namespace plans {
	// The floor plan cut into faces and split between the rooms.
	struct floor_layout {
		// the result of place_walls(); the parent of every face is an index
		// in this list, the same as in the walls of the blueprint
		std::vector<wall_shape> walls{};
		// the result of outlines()
		std::vector<std::vector<wall_face>> cycles{};
		// the result of room_faces(), with the outside first; the room ids
		// are indices in the rooms of the blueprint
		std::vector<room_cycles> rooms{};
	};

	// Places the walls of the blueprint, cuts them into faces and splits
	// them between the rooms. Throws ambiguous_area, when more than one
	// room selects the same area.
	floor_layout lay_out(blueprint const& blueprint);
}  // namespace plans
