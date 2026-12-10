// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <plans/floor_layout.hpp>

namespace plans {
	floor_layout lay_out(blueprint const& blueprint) {
		floor_layout result{.walls = place_walls(blueprint)};
		result.cycles = outlines(result.walls);
		result.rooms = room_faces(result.cycles, result.walls, blueprint.floor_plan.rooms);
		return result;
	}
}  // namespace plans
