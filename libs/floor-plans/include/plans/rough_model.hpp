// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <filesystem>
#include <functional>
#include <optional>
#include <plans/floor_layout.hpp>
#include <pyxel/gfx/loaded_model.hpp>
#include <pyxel/io/picture.hpp>
#include <pyxel/io/source_file.hpp>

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
	//
	// The texture coordinates are in centimeters, with u to the right of
	// someone looking at the face and v down, as glTF 2 has the pictures;
	// the tangents run along u, with the bitangents up. They are measured
	// from the origin of the plan: a flat face takes (x, y) of the plan, and
	// a face standing on a line, such as a face of a wall or a side of a
	// hole, has v at 0 on the floor and u from the plan, along the line.
	pyxel::gfx::loaded_model rough_model(floor_layout const& layout);

	// Reads a picture of a material; empty, if it cannot be read.
	using picture_reader = std::function<std::optional<pyxel::gfx::loaded_model::image>(std::filesystem::path const&)>;

	// The rough model of the house, in the materials of the project: every
	// face but the plugs takes the material of its room, as Materials in
	// plans-schema.md selects it by the kind of the face. A paint gives its
	// color, alpha, roughness and metallic. Tiles give their roughness and
	// metallic, which the maps do not replace yet, with the picture of the
	// tile, its size, offsets and grout as gfx::loaded_model::tiling; a
	// picture which cannot be read leaves the tiles magenta, as the
	// deliberately distinct material is. A bump map gives the normal
	// texture, as normals_of in plans/relief.hpp makes it for the size and
	// the max depth of the tiles; one which cannot be read leaves the tiles
	// flat. Each picture goes to `files` before `read` reads it, and is
	// read once for each image it makes.
	//
	// A face of a wall takes the room of its cycle, as left by the openings
	// and the lower walls in front of it. Where a lower wall hides the
	// bottom of a face, the part above it is split along the line of the
	// lower wall between the rooms on both sides of it, or, for the end of a
	// wall, along the line of that wall. The floors, the ceilings and the
	// tops of the lower walls are split between the rooms: each room takes
	// its floor, with the half of each wall between its faces and the line
	// of the wall, or the whole wall, when the outside lies on the other
	// side. The new faces of a hole follow Openings, doors and windows in
	// plans-schema.md: all of them go to the room, when its wall stands
	// between a room and the outside; otherwise, a hole with a model gives
	// them to the room on the left of the wall, if the model is set into
	// its right side, or to the room on the right, and a hole without one
	// is split along the line of the wall. The sides of a wall are its own,
	// looking along it, also for a wall starting from another one.
	//
	// The texture coordinates are those of the rough model, measured from
	// where the tiles start, as Where the tiles start in plans-schema.md
	// has it, instead of the origin of the plan. A face of the walls of a
	// room, including the tops of the lower walls and the sides, sills and
	// heads of the holes it takes, starts at the origin of the room: the
	// smallest x and y of the ends of its faces. The floors of the rooms
	// joined by an invisible wall, or by a hole from the floor up, giving
	// the same material, make one group, starting at the smallest origin of
	// its rooms; so do the ceilings, joined by an invisible wall, or by a
	// hole up to the top of its wall.
	//
	// Where two walls with the same face overlap, the overlapping part of
	// the face comes from the wall first in the walls of the layout.
	//
	// The plinths and the moldings of Plinths and moldings in
	// plans-schema.md go around the rooms last: a strip runs along each face
	// of a room reaching the floor, for a plinth, or the ceiling, for a
	// molding, as the face, the room or the defaults select it, stopped by
	// the openings at its level. Strips of the overlapping parts of walls
	// merge into one profile, taking the material of the larger one; a
	// strip without a material is magenta, as the deliberately distinct
	// material is.
	//
	// The faces of the outside, which the project gives no material, take
	// the material of the walls of the rough model. The deliberately
	// distinct material, "unassigned", follows the three materials of the
	// rough model, and the materials of the project come after it, in the
	// order the faces first use them, each with a mesh of its own. The
	// meshes of the rough model keep only the plugs.
	pyxel::gfx::loaded_model finished_model(blueprint const& project,
	                                        floor_layout const& layout,
	                                        pyxel::io::file_list& files,
	                                        picture_reader const& read = pyxel::io::read_image);
}  // namespace plans
