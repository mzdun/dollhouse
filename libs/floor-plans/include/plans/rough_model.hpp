// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <plans/floor_layout.hpp>
#include <pyxel/gfx/loaded_model.hpp>

namespace plans {
	// A rough model of the house, for a first look at it: every face of a
	// visible wall raised as a rectangle from the floor up to the height of
	// its wall, with one plain material. A face partly hidden behind a lower
	// wall starts at the top of that wall, and a wall lower than the tallest
	// ones gets a top of its own, in the same material.
	//
	// The walls are cut at the floor and, where they are as tall as the
	// tallest ones, at the top: the outlines of the outside with the floors
	// of the rooms taken away close them from below and from above, in a
	// second, black material. There are no floors, ceilings, openings or
	// materials yet.
	//
	// The walls come in the first mesh, the plugs in the second one; a mesh
	// with nothing in it is left out.
	//
	// As glTF 2 has it, the model is in meters, with +Y up: X and Z of the
	// model are X and Y of the plan, so the plan is seen from above with +X
	// to the right and +Z down. The faces of the walls look out of them.
	pyxel::gfx::loaded_model rough_model(floor_layout const& layout);
}  // namespace plans
