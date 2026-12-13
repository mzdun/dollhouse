// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <pyxel/gfx/light.hpp>
#include <pyxel/gfx/loaded_object.hpp>
#include <pyxel/math/aabb.hpp>
#include <pyxel/math/glm.hpp>
#include <pyxel/math/ray.hpp>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// A model as a viewer holds it once it is read from a file: a tree of nodes
// kept in flat lists, which refer to each other by index, with the meshes,
// materials and lights of the model, and its active objects resolved
// against the nodes and lights.
//
// The loaded model is shared by every placement of the model and never
// changes; a placement keeps what changes in lists of its own, indexed as
// the lists here are (see One storage per placement in
// docs/model-interactions.md).
//
// Every length is in meters and every angle in radians: glTF 2 is in meters
// by definition, and an importer of another format converts it on loading.
// The data is kept in floats, as the files and the GPUs keep it.
namespace pyxel::gfx {
	struct loaded_model {
		struct node {
			// empty for the root only; a parent comes before its children
			std::optional<size_t> parent{};
			std::string name{};
			// relative to the parent node
			glm::mat4 local{1.0f};
			// indices into `meshes` and `lights`
			std::vector<size_t> meshes{};
			std::vector<size_t> lights{};

			bool operator==(node const&) const = default;
		};

		// the texture coordinates of a mesh: glTF 2 has TEXCOORD_0 and
		// TEXCOORD_1
		static constexpr size_t uv_sets = 2;

		// Triangles, with a normal for every vertex, and up to two sets of
		// texture coordinates, as glTF 2 has them: (0, 0) is the top left
		// corner of an image, (1, 1) the bottom right one.
		struct mesh {
			std::vector<glm::vec3> positions{};
			std::vector<glm::vec3> normals{};
			// Empty, or one per vertex, for the normal texture of the
			// material, as glTF 2 has them: xyz along +U of the texture,
			// w (1 or -1) the sign of the bitangent, cross(normal, xyz) · w,
			// which points up the image, where the green channel of the
			// texture points.
			std::vector<glm::vec4> tangents{};
			// each one empty, or one per vertex
			std::array<std::vector<glm::vec2>, uv_sets> uvs{};
			std::vector<unsigned> indices{};  // three per triangle
			size_t material{};                // into `materials`

			bool operator==(mesh const&) const = default;
		};

		// how a texture is read past its edges
		enum class wrap { repeat, clamp_to_edge, mirrored_repeat };
		// how a texture is read between its pixels
		enum class filter { nearest, linear };

		// The samplers of glTF 2. With no sampler, or no filters in it, a
		// texture is read with the trilinear filtering.
		struct sampler {
			wrap wrap_u{wrap::repeat};
			wrap wrap_v{wrap::repeat};
			// for a texture larger on the screen than in its image
			filter mag{filter::linear};
			// for a texture smaller on the screen than in its image
			filter min{filter::linear};
			// between the mipmaps; empty, if the image is read without them
			std::optional<filter> mip{filter::linear};

			bool operator==(sampler const&) const = default;
		};

		// Decoded pixels: RGBA, 8 bits a channel, row after row from the
		// top. The color channels are as the file has them: the color
		// textures are in sRGB, the others are linear.
		struct image {
			// the file, or the name of the image embedded in the model
			std::string name{};
			unsigned width{};
			unsigned height{};
			std::vector<std::uint8_t> pixels{};  // width · height · 4

			bool operator==(image const&) const = default;
		};

		// KHR_texture_transform: the texture coordinates of a mesh, as they
		// are read for a texture, are
		//
		//     uv' = offset + R(rotation) · (scale · uv)
		//
		// with R(r) = [cos r, sin r; -sin r, cos r]; a positive rotation
		// turns the image counter-clockwise on the surface.
		struct uv_transform {
			glm::vec2 offset{};
			float rotation{};  // radians
			glm::vec2 scale{1.0f};

			bool operator==(uv_transform const&) const = default;
		};

		// an image of the model on a material
		struct texture {
			size_t image{};   // into `images`
			size_t uv_set{};  // into mesh::uvs
			sampler sampling{};
			uv_transform transform{};

			bool operator==(texture const&) const = default;
		};

		// What the alpha of a material, its base color times its texture,
		// does: glTF 2 has the three modes.
		enum class alpha_mode {
			// nothing: the material is opaque, whatever its alpha
			opaque,
			// cuts the material where the alpha is under the cutoff, and
			// leaves it opaque everywhere else
			mask,
			// blends the material over what is behind it
			blend,
		};

		// Not in glTF 2: the tiles of a floor plan (see Tiles in
		// plans-schema.md). The base color texture holds the picture of a
		// single tile, which the grid of the tiles repeats over the texture
		// coordinates, with the grout between the tiles. Each period of the
		// grid starts with the grout, before the tile and above it, so on a
		// wall, with v running down from the floor at 0, the lowest row
		// rests on the floor. The grout is a rough dielectric: roughness 1,
		// metallic 0. The normal texture, if any, holds the relief of the
		// same single tile, and is read where the base color texture is; the
		// grout, sunk below the faces of the tiles, lies in a groove with a
		// flat bottom and rounded sides.
		struct tiling {
			// of a single tile, without the grout, in the units of the
			// texture coordinates
			glm::vec2 size{};
			// x: every row shifted along the row by it from the row above;
			// y: every column shifted along the column from the column to
			// its left
			glm::vec2 offset{};
			// 0 for the tiles laid edge to edge
			float grout_width{};
			// linear RGB
			glm::vec3 grout_color{};
			// how far the grout is sunk below the faces of the tiles, in the
			// units of the texture coordinates
			float grout_depth{};

			bool operator==(tiling const&) const = default;
		};

		// metallic/roughness, as in glTF 2
		struct material {
			std::string name{};
			// linear RGB, with the alpha as the file has it, which only some
			// of the alpha modes use
			glm::vec4 base_color{1.0f};
			float metallic{};
			float roughness{1.0f};
			// multiplied by base_color; empty for a texture which cannot be
			// read, too
			std::optional<texture> base_color_texture{};
			alpha_mode alpha{alpha_mode::opaque};
			// for the mask: an alpha under it is cut away
			float alpha_cutoff{0.5f};
			// linear; the blue channel multiplies `metallic`, the green one
			// `roughness`
			std::optional<texture> metallic_roughness_texture{};
			// linear; the red channel is the share of the ambient light
			// reaching the surface
			std::optional<texture> occlusion_texture{};
			// how much of the occlusion there is: 0 is none, 1 all of it
			float occlusion_strength{1.0f};
			// The light of the surface itself, linear RGB; the viewer gives it
			// a luminance (see pyxel::lighting::emissive_luminance). glTF 2
			// keeps it in [0, 1], with the strength of
			// KHR_materials_emissive_strength multiplying it.
			glm::vec3 emissive{0.0f};
			float emissive_strength{1.0f};
			// sRGB, multiplied by emissive
			std::optional<texture> emissive_texture{};
			// linear: the normal in the tangent space of the mesh, as glTF 2
			// has it, with red along the tangent, green along the bitangent
			// and blue along the normal, each one from -1 at 0 to 1 at 255
			std::optional<texture> normal_texture{};
			// multiplies the red and green of the normal texture
			float normal_scale{1.0f};
			// the base color texture laid as tiles, not stretched over the
			// texture coordinates
			std::optional<tiling> tiles{};

			bool operator==(material const&) const = default;
		};

		// A light shines along -z of its node (see gfx::light).
		struct light {
			// the name of its node, which is the name of the light
			std::string name{};
			size_t node{};  // into `nodes`
			light_type type{light_type::point};
			// linear RGB, with the intensity folded in, as Assimp gives it
			glm::vec3 color{1.0f};
			std::optional<float> range{};
			// spot lights only; from the light's direction to the edge
			float inner_cone{};
			float outer_cone{};
			// area lights only; the height is the width for squares and disks
			area_shape shape{area_shape::square};
			float width{};
			float height{};
			float spread{};

			bool operator==(light const&) const = default;
		};

		// An active object, with the nodes and the light it works on.
		struct active_object {
			interactions::loaded_object object{};
			// one per object.groups: the node of the group, empty if the
			// model has no node of that name
			std::vector<std::optional<size_t>> nodes{};
			// the light a light source describes, into `lights`
			std::optional<size_t> light{};
			// one per object.glows: the node of the glowing group, empty if
			// the model has no node of that name
			std::vector<std::optional<size_t>> glowing{};

			bool operator==(active_object const&) const = default;
		};

		// the name to show for the model: the name of its scene, unless it
		// is the default "Scene", or else the name of the root node, unless
		// it is the "ROOT" Assimp gives a root of its own; empty if neither
		std::string title{};
		// in depth-first order, each parent before its children; nodes[0]
		// is the root
		std::vector<node> nodes{};
		std::vector<mesh> meshes{};
		std::vector<material> materials{};
		// each one once, however many textures use it
		std::vector<image> images{};
		std::vector<light> lights{};
		std::vector<active_object> objects{};

		bool operator==(loaded_model const&) const = default;

		// The first node of the name, in the order of `nodes`.
		std::optional<size_t> find_node(std::string_view name) const noexcept;

		// The matrix of every node in the space of the model. With `moves`,
		// one per node, the local matrix of each node is followed by its
		// move: `local' = local · M` (see Model space in the specification),
		// for drawing a placement; with no moves, every M is the identity.
		std::vector<glm::mat4> world_matrices(std::span<glm::mat4 const> moves = {}) const;

		// The box around the vertices of every mesh, in the space of the
		// model, with the nodes placed by `world_matrices(moves)`.
		AABB bounds(std::span<glm::mat4 const> moves = {}) const;
		// The same, around the meshes of the nodes in `only` alone, in any
		// order, such as the ones of `highlighted_nodes()`; the indices out
		// of range are skipped.
		AABB bounds(std::span<glm::mat4 const> moves, std::span<size_t const> only) const;

		// The move of every node, with each active object settled in its
		// state from `states`, one per object, as indices into its states:
		// the values of the channels of each group the state sets,
		// composed with move_of(). The moves of several objects moving the
		// same node are composed in the order the objects are declared,
		// `M = M1 · M2 · ...`. An object with an empty state, past the end
		// of `states`, or with a state it does not have, moves nothing; so
		// do the light sources.
		std::vector<glm::dmat4> moves(std::span<std::optional<size_t> const> states) const;

		// The move of every node, as in moves() above, with the values of
		// the group channels of each active object taken from `storage`,
		// one per object, wherever its transition got to. An object past
		// the end of `storage` moves nothing; so do the light sources.
		std::vector<glm::dmat4> moves(std::span<interactions::storage const> storage) const;

		// What a ray hit: an active object, the node of the mesh and the t
		// of the point along the ray.
		struct aimed {
			size_t object{};  // into `objects`
			size_t node{};    // into `nodes`
			double t{};

			bool operator==(aimed const&) const = default;
		};

		// The active object the ray, in the space of the model, aims at:
		// the nearest surface of any mesh along the ray, moved as in
		// moves(storage), if it is in or below a group in the highlights of
		// the current state of an object (see Actions in the specification).
		// Every other surface hides what is behind it, so nothing is aimed
		// at through a wall. A node in or below groups of several objects
		// goes to the group nearest to it in the tree, and, for the same
		// group, to the first object declared. Light sources have no
		// highlights, so they are never aimed at.
		std::optional<aimed> aim(math::ray const& ray, std::span<interactions::storage const> storage) const;

		// The nodes in or below the groups in the highlights of the current
		// state of the object (see Actions in the specification), in the
		// order of `nodes`; none for an object with no current state, or
		// past the end of `objects`, and for a light source.
		std::vector<size_t> highlighted_nodes(size_t object, interactions::storage const& storage) const;

		// The states every object starts in, for moves().
		std::vector<std::optional<size_t>> start_states() const;

		// The glow factor of every node, multiplying the emissive of its
		// meshes (see Glowing groups in the specification), with the
		// intensity factor of each light source from `light_factors`, one
		// per object: a node in or below a group glowing with a light source
		// takes the largest factor of the light sources reaching it, and
		// every other node 1. A light source past the end of `light_factors`
		// is fully on; the entries of the geometry-based objects are not
		// used.
		std::vector<float> glow_factors(std::span<double const> light_factors = {}) const;

		// Fills `objects` from the loaded objects, finding their groups among
		// the nodes and their lights among the lights, by name.
		void resolve(interactions::loaded_objects loaded);

		// Where the parts of another model, added by add_parts(), start in
		// this one.
		struct parts {
			size_t meshes{};
			size_t materials{};
			size_t images{};

			bool operator==(parts const&) const = default;
		};

		// Adds the meshes, materials and images of `other`, once for every
		// copy of it place() puts into this model, with their indices moved
		// past the ones of this model.
		parts add_parts(loaded_model const& other);

		// Places a copy of the nodes of `other`, whose parts add_parts() put
		// at `at`, under a new child of the root, with `local` and `name`,
		// added after every node of this model, so the nodes stay in
		// depth-first order. The lights and the active objects of `other`
		// are copied with the nodes, as each copy moves and shines on its
		// own. A model with no nodes gets an empty root first. Returns the
		// new child of the root.
		size_t place(loaded_model const& other, parts const& at, glm::mat4 const& local, std::string name);
	};

	// The move of a group with the values of its channels, composed in the
	// order given: `M = M1 · M2 · ...`, so each one moves the axes already
	// moved by the ones before it (see Channels and Model space in
	// docs/model-interactions.md). In doubles, for the callers writing the
	// result back to a file.
	glm::dmat4 move_of(std::span<interactions::group_transformation const> values);
}  // namespace pyxel::gfx
