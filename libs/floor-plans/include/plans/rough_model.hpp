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
	// second, black material.
	//
	// Every room gets a floor and, where the walls around it are as tall as
	// the tallest ones, a ceiling at their top, in a third, white material,
	// the same for every room. The structures standing free in a room cut
	// holes in its floor, and in its ceiling, when they reach it. There are
	// no materials of the rooms yet.
	//
	// Each opening cuts a hole through its wall, where the two overlap: out
	// of the faces of the wall, but where they lie in another wall, or
	// along it, as the other wall stays whole. The sides of the hole, its
	// sill and its head close it, in the material of the walls, but where
	// they open into another hole, or lie in another wall. A hole from the
	// floor up is taken away from the plug below the wall, and opens the
	// floor into it; a hole up to the top of its wall is taken away from the
	// plug or the top of the wall above it, and opens the ceiling into it,
	// when the wall reaches the ceiling. The faces of the other walls buried
	// in the wall stay hidden, also where they show through the hole.
	//
	// The walls come in the first mesh, the plugs in the second one, the
	// floors and ceilings in the third; a mesh with nothing in it is left
	// out.
	//
	// As glTF 2 has it, the model is in meters, with +Y up: X and Z of the
	// model are X and Y of the plan, so the plan is seen from above with +X
	// to the right and +Z down. The faces of the walls look out of them.
	pyxel::gfx::loaded_model rough_model(floor_layout const& layout);
}  // namespace plans
