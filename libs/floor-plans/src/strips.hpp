// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <plans/geometry.hpp>
#include <plans/values.hpp>
#include <pyxel/gfx/loaded_model.hpp>
#include <span>
#include <vector>

// The plinths and the moldings, swept along the faces of a room (see
// Plinths and moldings in plans-schema.md).
namespace plans::strips {
	// A stretch of the faces, which a strip runs along: from A to B on the
	// plan, in centimeters, looking to the left of A→B, as the faces do.
	struct piece {
		vec2d A{};
		vec2d B{};
	};

	// Pieces in a row, each starting where the one before it ends. Where
	// two of them meet, the strip is mitred; a closed run has the last
	// piece end where the first one starts, and is mitred there, too. The
	// ends of an open run are cut square and closed with a flat cap, and
	// so is a joint too sharp to be mitred, as the mitre would reach far
	// past the faces.
	struct run {
		std::vector<piece> pieces{};
		bool closed{};
	};

	// Where the strip rests: on the floor, its profile going up from
	// `level`, or under the ceiling, going down from it.
	enum class surface { floor, ceiling };

	// Sweeps the profile along the run into the mesh, at `level`
	// centimeters above the floor. The profile starts on the surface and
	// ends on the wall, as read_blueprint() leaves it; the edges along the
	// surface and the wall, back to the corner between them, are hidden
	// and left out. The texture coordinates are in centimeters, u along
	// the run, v along the profile, from the surface on; a cap takes the
	// depth for u and the height, down, for v.
	void sweep(pyxel::gfx::loaded_model::mesh& mesh,
	           run const& along,
	           std::span<profile_point const> profile,
	           double level,
	           surface rests_on);

	// The area of the profile, closed through the corner between the
	// surface and the wall, in square centimeters.
	double area_of(std::span<profile_point const> profile);

	// The profile of two strips merged into one solid: the union of both,
	// starting on the surface and ending on the wall, as they do.
	std::vector<profile_point> union_of(std::span<profile_point const> lhs, std::span<profile_point const> rhs);
}  // namespace plans::strips
