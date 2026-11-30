// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <array>

// The tables of the linearly transformed cosines (Heitz, Dupuy, Hill and
// Neubelt, "Real-Time Polygonal-Light Shading with Linearly Transformed
// Cosines", SIGGRAPH 2016), fitted to the GGX lobe of the scene shader;
// see ltc_tables.cpp for where they come from, and their license.
//
// Both are `size` by `size` texels, the roughness growing to the right,
// from 0 to 1, and sqrt(1 - N·V) growing down, from 0 to 1.
namespace pyxel::sdl3::gpu::ltc {
	inline constexpr unsigned size = 64;

	// the inverse of the transformation of the cosine lobe into the GGX
	// one, in the tangent space with the view in the x-z plane: the
	// elements (0, 0), (0, 2), (2, 0) and (2, 2), as (column, row), of a
	// matrix with 1 at (1, 1) and 0 elsewhere, so the matrix turns
	// (x, y, z) into (m.x·x + m.z·z, y, m.y·x + m.w·z)
	extern std::array<float, size * size * 4> const matrix;
	// the share of the light the lobe reflects, and its part due to the
	// Fresnel of a surface reflecting nothing straight on: the reflection
	// of a surface is f0 · x + (1 - f0) · y
	extern std::array<float, size * size * 2> const scale;
}  // namespace pyxel::sdl3::gpu::ltc
