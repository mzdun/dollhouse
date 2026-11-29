// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <cstddef>
#include <pyxel/gfx/loaded_model.hpp>
#include <pyxel/math/glm.hpp>
#include <vector>

namespace pyxel::io::tangents {
	// The tangents of a mesh with no tangents in its file, for a normal
	// texture read with the set of texture coordinates `uv_set`, as
	// loaded_model::mesh has them. Each vertex sums the directions of +U
	// and of +V over the triangles around it; the tangent is that +U, at
	// right angles to the normal, and the bitangent points against that +V,
	// up the image. A vertex with no direction to follow gets one at right
	// angles to its normal, and a bitangent of cross(normal, tangent).
	// Empty, if the mesh has no normals or no texture coordinates in the
	// set.
	std::vector<glm::vec4> generate(gfx::loaded_model::mesh const& mesh, size_t uv_set);

	// The w of a tangent, from the bitangent an importer keeps next to it:
	// -1 if it points against cross(normal, tangent), 1 otherwise.
	float handedness(glm::vec3 const& normal, glm::vec3 const& tangent, glm::vec3 const& bitangent) noexcept;
}  // namespace pyxel::io::tangents
