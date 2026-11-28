// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <cstdint>
#include <pyxel/gfx/loaded_model.hpp>
#include <pyxel/math/glm.hpp>
#include <vector>

#include "scene_uniforms.hpp"

namespace pyxel::sdl3::gpu {
	// where a mesh is in the buffers of a packed_model, with its material
	struct mesh_range {
		std::uint32_t first_index{};
		std::uint32_t index_count{};
		// added to every index of the mesh
		std::int32_t vertex_offset{};
		// linear RGB, with the opacity as alpha
		glm::vec4 base_color{1.0f};
		// metallic/roughness, as in glTF 2
		float metallic{};
		float roughness{1.0f};
		// the middle of the box around the vertices, in the space of the
		// model; where the semi-transparent meshes are sorted by
		glm::vec3 center{};

		// drawn after the opaque meshes, blended over them
		bool transparent() const noexcept { return base_color.a < 1.0f; }

		bool operator==(mesh_range const&) const = default;
	};

	// Every mesh of a model in one vertex and one index buffer, as the scene
	// pass uploads them. Each mesh keeps its own indices, counted from its
	// first vertex, which vertex_offset points at.
	struct packed_model {
		std::vector<scene::vertex> vertices{};
		std::vector<std::uint32_t> indices{};
		// one per loaded_model::meshes
		std::vector<mesh_range> meshes{};
	};

	// Packs the meshes of the model. A vertex with no normal gets a zero one,
	// a triangle pointing at a vertex the mesh does not have is left out,
	// and so is an unfinished triangle at the end; a mesh with no material in
	// the model is white, rough and not metallic. Throws std::length_error for a model too big for
	// 32-bit indices.
	packed_model pack(gfx::loaded_model const& model);
}  // namespace pyxel::sdl3::gpu
