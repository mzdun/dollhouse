// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <pyxel/gfx/loaded_model.hpp>
#include <pyxel/gfx/materials.hpp>
#include <pyxel/math/glm.hpp>
#include <pyxel/sun.hpp>
#include <span>
#include <vector>

// What a scene pass draws, as data with no GPU calls: the meshes of a model
// placed by their nodes, and the light they are lit with.
namespace pyxel {
	// one mesh of a node of the model, placed in the world
	struct draw_item {
		// into loaded_model::meshes
		size_t mesh{};
		glm::mat4 world_from_model{1.0f};
		// inverse transpose of world_from_model, in the upper 3x3, for the
		// normals; the rest is the identity
		glm::mat4 normal_from_model{1.0f};
		// multiplies the emissive of the mesh (see
		// loaded_model::glow_factors)
		float glow{1.0f};
		// the node placing the mesh, into loaded_model::nodes
		size_t node{};
		// the id of the model the mesh is in, as the scene pass has the
		// models; 0 for a scene of one model
		size_t model{};

		bool operator==(draw_item const&) const = default;
	};

	// Every mesh of every node, in the order of the nodes and then of their
	// meshes, placed by loaded_model::world_matrices(moves). Meshes not in
	// the model are left out. Each mesh glows with the factor of its node
	// from `glows`, one per node; a node past the end of `glows` glows with
	// 1.
	std::vector<draw_item> draw_list(gfx::loaded_model const& model,
	                                 std::span<glm::mat4 const> moves = {},
	                                 std::span<float const> glows = {});

	// The draws of a model placed in the world by `placement`, the matrix of
	// a node placing the model, as the model `model` of the scene pass: the
	// placement comes before the matrices of the draws, and the normal
	// matrices are made again from what comes out.
	void place_draws(std::span<draw_item> draws, glm::mat4 const& placement, size_t model) noexcept;

	// the inverse transpose of the upper 3x3 of `world`, as a 4x4; the
	// matrix itself, when it has no inverse (a scale of zero)
	glm::mat4 normal_matrix(glm::mat4 const& world) noexcept;

	// How the luminance, after the exposure, is brought into the [0, 1] of
	// the screen. The values are the ones the scene shaders take.
	enum class tone_map : std::uint32_t {
		// cut at 1; the highlights burn out into flat white
		none = 0,
		// Khronos PBR Neutral: the colors stay as they are, but for a small
		// toe in the darks, up to about 0.76; brighter ones fade into white
		neutral = 1,
		// the fit of the ACES film curve by Krzysztof Narkowicz: more
		// contrast and saturation, darker in the middle
		aces = 2,
		// c / (1 + c): never reaches white, and flattens everything
		reinhard = 3,
	};

	// How the edges of the tone-mapped image are smoothed, before the UI is
	// drawn over it.
	enum class antialiasing : std::uint32_t {
		// the edges stay as rasterized
		off = 0,
		// a pass over the finished image, looking for the edges by the
		// contrast of the luma and blending across them (Fast Approximate
		// Anti-Aliasing); softens the textures a little, too
		fxaa = 1,
		// the camera moved by a fraction of a pixel each frame, and the frames
		// blended over time (Temporal Anti-Aliasing); the smoothest edges,
		// but a little blur, and a short trail behind what moves on its own
		taa = 2,
	};

	// The light of the scene, in the units the scene shaders take: linear
	// RGB times lux.
	struct lighting {
		// towards the sun, in the world; normalized
		glm::vec3 towards_sun{0.0f, 1.0f, 0.0f};
		// on a surface facing the sun
		glm::vec3 sun_illuminance{1.0f};
		// on every surface, from every direction at once
		glm::vec3 ambient_illuminance{};
		// multiplies the luminance before it is written out
		float exposure{1.0f};
		// applied after the exposure
		tone_map tone{tone_map::neutral};
		// How bright the sky behind the scene is, in stops: at 0, its median
		// (see sky_map::median) is as bright as a grey card of 18% facing
		// the sun. The exposure applies to it, as to the scene.
		float background_stops{};
		// How the sky is turned about +Y, in radians: from +Z towards +X,
		// counter-clockwise seen from above, as the yaw of the sun (see
		// sun::direction()). It turns the light of the sky, too.
		float sky_yaw{};
		// The luminance of an emissive 1 (see loaded_model::material). glTF 2
		// gives the emissive no unit; the viewers show an emissive 1 about
		// as bright as a white surface lit head-on by a light of intensity
		// 1. With the sun at 1 lux, that is 1 / π, a placeholder until the
		// sun and the exposure have units of their own.
		float emissive_luminance{std::numbers::inv_pi_v<float>};

		bool operator==(lighting const&) const = default;
	};

	// the sRGB color, as linear RGB; the alpha is not used
	glm::vec3 linear_rgb(gfx::color const& color) noexcept;

	// the sun's color times its intensity, with sun::ambient of it coming
	// from every direction
	lighting lighting_of(sun const& source, float exposure = 1.0f) noexcept;

	// A light of the model, placed in the world, as KHR_lights_punctual has
	// it: a directional, a point or a spot light.
	struct punctual_light {
		// directional lights have no position
		bool directional{false};
		// where the light is, in the world
		glm::vec3 position{};
		// the direction the light shines along, in the world; normalized
		glm::vec3 direction{0.0f, 0.0f, -1.0f};
		// linear RGB times the intensity: candela, or lux for a directional
		// light (see gfx::light::intensity)
		glm::vec3 intensity{1.0f};
		// where the light reaches zero; none is infinite
		std::optional<float> range{};
		// The cone of a spot light, as the cosine of the angle off its
		// direction is mapped to the light reaching there, before it is
		// squared: `saturate(cos · cone_scale + cone_offset)²` (see
		// gfx::light::cone_t::at). 0 and 1 for the other lights, which shine
		// everywhere.
		float cone_scale{0.0f};
		float cone_offset{1.0f};

		bool operator==(punctual_light const&) const = default;
	};

	// The directional, point and spot lights of the model, with the nodes
	// placed by loaded_model::world_matrices(moves). Each light described by
	// a light source shines with the intensity factor of that source, from
	// `light_factors`, one per object (see loaded_model::glow_factors); the
	// lights switched off, with a factor of 0, are left out, and so are the
	// area lights, which are not punctual.
	std::vector<punctual_light> punctual_lights(gfx::loaded_model const& model,
	                                            std::span<glm::mat4 const> moves = {},
	                                            std::span<double const> light_factors = {});

	// An area light, in the world: a rectangle or an ellipse around
	// `center`, spanned by the two half axes, glowing evenly towards
	// `direction` (see gfx::light::area_t).
	struct area_light {
		glm::vec3 center{};
		// the local x of the light, times half of the width
		glm::vec3 half_width{0.5f, 0.0f, 0.0f};
		// the local y of the light, times half of the height
		glm::vec3 half_height{0.0f, 0.5f, 0.0f};
		// the side the light shines to, the local -z; normalized
		glm::vec3 direction{0.0f, 0.0f, -1.0f};
		// an ellipse fitting in the rectangle of the half axes, instead
		bool ellipse{false};
		// linear RGB times the luminance of the surface, in cd/m²: the
		// intensity spread over the surface, as a flat surface glowing
		// evenly has the intensity of its luminance times its area
		// straight ahead
		glm::vec3 radiance{};
		// where the light reaches zero; none is infinite
		std::optional<float> range{};
		// the cosine of half of the spread, the largest angle off the
		// direction the light reaches; 0 for the whole front half-space
		float cos_half_spread{0.0f};

		bool operator==(area_light const&) const = default;
	};

	// The area lights of the model, placed, switched and left out as in
	// punctual_lights(); a light with no surface left in the world, e.g.
	// scaled down to nothing, is left out as well.
	std::vector<area_light> area_lights(gfx::loaded_model const& model,
	                                    std::span<glm::mat4 const> moves = {},
	                                    std::span<double const> light_factors = {});

	// The lights of a model placed in the world by `placement`, the matrix
	// of a node placing the model, as place_draws() places its draws: the
	// placement comes before the matrices of the nodes. A light keeps its
	// intensity and its range, as it does under the matrices of its nodes;
	// an area light spreads it over the surface left after the placement.
	// A light with no direction left, or an area light with no surface, is
	// left out, as punctual_lights() and area_lights() leave them out.
	std::vector<punctual_light> place_lights(std::vector<punctual_light> lights, glm::mat4 const& placement);
	std::vector<area_light> place_lights(std::vector<area_light> lights, glm::mat4 const& placement);

	// The intensity factor of every light source in `storage`, one per
	// object of the model, for punctual_lights(), area_lights() and
	// loaded_model::glow_factors(); an object with no light, or past the
	// end of `storage`, gets 1, which those leave unused, or fully on.
	std::vector<double> light_factors(gfx::loaded_model const& model,
	                                  std::span<gfx::interactions::storage const> storage);

	// A model in the poses of its active objects: the draws and the lights
	// of draw_list(), punctual_lights() and area_lights(), with the moves
	// of loaded_model::moves(storage) and the glows and the lights of
	// light_factors(model, storage). With no storage, every object stays
	// where the model has it, and every light is on.
	struct posed_model {
		std::vector<draw_item> draws{};
		std::vector<punctual_light> lights{};
		std::vector<area_light> area_lights{};

		bool operator==(posed_model const&) const = default;
	};
	posed_model pose(gfx::loaded_model const& model, std::span<gfx::interactions::storage const> storage = {});

	// A model placed in the world, by the matrix of a node, as
	// place_draws() and place_lights() take it, with the storage of its
	// active objects, one per object.
	struct placed_model {
		gfx::loaded_model const* model{};
		glm::mat4 placement{1.0f};
		std::span<gfx::interactions::storage const> storage{};
	};

	// The active object a ray in the world aims at, of the model placed
	// `placement`th: the object, the node of its mesh and the t of the
	// point along the ray (see loaded_model::aim).
	struct placed_aim {
		size_t placement{};
		size_t object{};
		size_t node{};
		double t{};

		bool operator==(placed_aim const&) const = default;
	};

	// The active object the ray, in the world, aims at, among the models
	// placed in it: the nearest surface of every model along the ray, as
	// loaded_model::hit() finds it, if it is one of an object. A surface
	// of no object, of any model, hides what is behind it, so nothing is
	// aimed at through a wall of the house, or through another model.
	// Models flattened by their placement, or with none, are skipped.
	std::optional<placed_aim> aim(std::span<placed_model const> models, math::ray const& ray);
}  // namespace pyxel
