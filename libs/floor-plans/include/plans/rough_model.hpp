// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <plans/floor_layout.hpp>
#include <pyxel/gfx/loaded_model.hpp>

namespace plans {
	// A rough model of the house, for a first look at it: every face of a
	// visible wall raised as a rectangle from the floor up to the height of
	// its wall, with one plain material. A face partly hidden behind a lower
	// wall starts at the top of that wall. There are no floors, ceilings,
	// openings or materials yet, and nothing closes a wall lower than the
	// ceiling from above.
	//
	// As glTF 2 has it, the model is in meters, with +Y up: X and Z of the
	// model are X and Y of the plan, so the plan is seen from above with +X
	// to the right and +Z down. The faces of the walls look out of them.
	pyxel::gfx::loaded_model rough_model(floor_layout const& layout);
}  // namespace plans
