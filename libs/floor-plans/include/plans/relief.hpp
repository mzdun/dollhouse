// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <plans/values.hpp>
#include <pyxel/gfx/loaded_model.hpp>

namespace plans {
	// The normal texture of a tile, from its `bump map` (see Tiles in
	// plans-schema.md): the bump map is stretched to the size of the tile,
	// white is the face of the tile and black lies `max_depth` below it.
	// The gray of a pixel is the mean of its red, green and blue, read as
	// linear values. The slopes are measured between the neighbors of each
	// pixel, and at the edges of the picture between the pixel and its one
	// neighbor, as the picture does not go on past them.
	//
	// The texture is as gfx::loaded_model::material::normal_texture has it:
	// red along +U, green up the image, blue along the normal, each turned
	// from [-1, 1] to [0, 255], with an opaque alpha. Named after the bump
	// map, with "#normals" appended.
	pyxel::gfx::loaded_model::image normals_of(pyxel::gfx::loaded_model::image const& bump_map,
	                                           size_2d const& tile,
	                                           length max_depth);
}  // namespace plans
