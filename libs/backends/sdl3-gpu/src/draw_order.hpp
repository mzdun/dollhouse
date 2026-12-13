// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <cstddef>
#include <pyxel/math/glm.hpp>
#include <pyxel/scene.hpp>
#include <span>
#include <vector>

#include "packed_model.hpp"

namespace pyxel::sdl3::gpu {
	// the draws of a frame, as indices into the draw list, split by the
	// pipeline drawing them
	struct draw_order {
		// in the order of the draw list; the depth test sorts them out
		std::vector<size_t> opaque{};
		// from the farthest to the nearest, so each one is blended over
		// whatever is behind it
		std::vector<size_t> transparent{};

		bool operator==(draw_order const&) const = default;
	};

	// The matrix turns the model inside out, as a mirror does: its
	// triangles go the other way around on the screen, so the front faces
	// of its meshes are the clockwise ones.
	bool mirrored(glm::mat4 const& world_from_model) noexcept;

	// Splits the draws by mesh_range::transparent() and sorts the
	// semi-transparent ones by the depth of their mesh_range::center, as
	// the camera sees it; the ones equally far stay in the order of the
	// draw list. The draws of meshes not in `meshes`, or with no triangles,
	// are left out.
	draw_order order_draws(std::span<draw_item const> draws,
	                       std::span<mesh_range const> meshes,
	                       glm::mat4 const& clip_from_world);

	// The same for the draws of several models: the meshes of each draw are
	// the ones of its draw_item::model in `models`, by the id of the model.
	// The draws of a model not in `models` are left out, too.
	draw_order order_draws(std::span<draw_item const> draws,
	                       std::span<std::span<mesh_range const> const> models,
	                       glm::mat4 const& clip_from_world);
}  // namespace pyxel::sdl3::gpu
