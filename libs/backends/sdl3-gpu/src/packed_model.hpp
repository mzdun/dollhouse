// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <cstdint>
#include <optional>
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
		// multiplied by base_color; its image is in packed_model::images,
		// and an empty one reads as white
		std::optional<gfx::loaded_model::texture> base_color_texture{};
		// the middle of the box around the vertices, in the space of the
		// model; where the semi-transparent meshes are sorted by
		glm::vec3 center{};

		gfx::loaded_model::alpha_mode alpha{gfx::loaded_model::alpha_mode::opaque};
		// for the mask: an alpha under it is cut away
		float alpha_cutoff{0.5f};
		// linear, as loaded_model::material has them; an empty one reads
		// as white
		std::optional<gfx::loaded_model::texture> metallic_roughness_texture{};
		std::optional<gfx::loaded_model::texture> occlusion_texture{};
		float occlusion_strength{1.0f};
		// linear RGB, with the strength in it
		glm::vec3 emissive{0.0f};
		// sRGB, multiplied by emissive
		std::optional<gfx::loaded_model::texture> emissive_texture{};
		// linear, as loaded_model::material has it, with its scale; the
		// vertices of the mesh have the tangents it is read along
		std::optional<gfx::loaded_model::texture> normal_texture{};
		float normal_scale{1.0f};
		// the base color texture laid as tiles, as loaded_model::material
		// has them
		std::optional<gfx::loaded_model::tiling> tiles{};

		// drawn after the opaque meshes, blended over them
		bool transparent() const noexcept { return alpha == gfx::loaded_model::alpha_mode::blend; }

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
		// loaded_model::images, which the textures of the meshes point into
		std::vector<gfx::loaded_model::image> images{};
	};

	// Where the texture is read, as the material uniforms take it; with no
	// texture, the first set of texture coordinates, as it is.
	scene::texture_coords coords_of(std::optional<gfx::loaded_model::texture> const& texture) noexcept;

	// Packs the meshes of the model. A vertex with no normal gets a zero one,
	// a vertex with no texture coordinates in a set gets (0, 0) in it, a
	// vertex with no tangent gets a zero one, which leaves the normal texture
	// out, a texture of an image the model does not have is left out,
	// a triangle pointing at a vertex the mesh does not have is left out,
	// and so is an unfinished triangle at the end; a mesh with no material in
	// the model is white, rough and not metallic. Throws std::length_error for a model too big for
	// 32-bit indices.
	packed_model pack(gfx::loaded_model const& model);
}  // namespace pyxel::sdl3::gpu
