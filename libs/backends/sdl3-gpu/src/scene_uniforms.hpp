// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <cstddef>
#include <cstdint>
#include <pyxel/math/glm.hpp>

// The uniform blocks of src/shaders/scene.hlsli, as the C++ side pushes them
// with SDL_PushGPU{Vertex,Fragment}UniformData; a change here needs a change
// there. The cbuffer packing never lets a field cross a 16-byte boundary, so
// every float3 here is followed by a 4-byte field, which fills its slot.
namespace pyxel::sdl3::gpu::scene {
	// vertex slot 0, for every draw
	struct draw_uniforms {
		// the camera's view-projection times the matrix of the node
		glm::mat4 clip_from_model{1.0f};
		// inverse transpose of the matrix of the node, in the upper 3x3
		glm::mat4 normal_from_model{1.0f};
		// the matrix of the node
		glm::mat4 world_from_model{1.0f};
	};

	// Where a texture is read: its KHR_texture_transform, as the rows of a
	// 2x3 matrix, u' = dot(u_row.xyz, (u, v, 1)) and v' with v_row, of the
	// set of texture coordinates in u_row.w (0 or 1); v_row.w is not used.
	struct texture_coords {
		glm::vec4 u_row{1.0f, 0.0f, 0.0f, 0.0f};
		glm::vec4 v_row{0.0f, 1.0f, 0.0f, 0.0f};
	};

	// fragment slot 0, for every draw
	struct material_uniforms {
		glm::vec4 base_color{1.0f};
		float metallic{};
		float roughness{1.0f};
		// a pixel with its alpha under it is discarded: the cutoff of a
		// mask, 0 for the other modes, which discards nothing
		float alpha_cutoff{};
		// how much of the occlusion there is: 0 is none, 1 all of it
		float occlusion_strength{1.0f};
		texture_coords base_color_coords{};
		texture_coords metallic_roughness_coords{};
		texture_coords occlusion_coords{};
		// linear RGB, with the strength in it
		glm::vec3 emissive{0.0f};
		// multiplies the red and green of the normal texture; 0 leaves the
		// normal of the vertices as it is
		float normal_scale{};
		texture_coords emissive_coords{};
		texture_coords normal_coords{};
		// the tiles of loaded_model::tiling, read at the coordinates of
		// the base color texture: the size of a tile in xy, the offset of
		// the rows in z and of the columns in w; no tiles for a size of 0
		glm::vec4 tile{};
		// linear RGB of the grout, with its width in w
		glm::vec4 grout{};
		// how far the grout is sunk below the faces of the tiles
		float grout_depth{};
		float pad_material[3]{};
	};

	// fragment slot 1, once a frame
	struct light_uniforms {
		glm::vec3 towards_sun{0.0f, 1.0f, 0.0f};
		float exposure{1.0f};
		glm::vec3 sun_illuminance{1.0f};
		float pad1{};
		glm::vec3 ambient_illuminance{};
		// the luminance of an emissive 1
		float emissive_luminance{};
		glm::vec3 camera_position{};
		float pad2{};
	};

	// one light of the model, in the world (see pyxel::punctual_light)
	struct punctual_light {
		glm::vec3 position{};
		// 0 for no range
		float range{};
		// the direction the light shines along; normalized
		glm::vec3 direction{0.0f, 0.0f, -1.0f};
		float cone_scale{0.0f};
		// linear RGB times candela, or lux for a directional light
		glm::vec3 intensity{};
		float cone_offset{1.0f};
		// 1 for a directional light, 0 for the others
		std::uint32_t directional{};
		std::uint32_t pad[3]{};
	};

	// one area light of the model, in the world (see pyxel::area_light)
	struct area_light {
		glm::vec3 center{};
		// 0 for no range
		float range{};
		// the local x of the light, times half of the width
		glm::vec3 half_width{};
		// the cosine of half of the spread; 0 for the whole front
		float cos_half_spread{};
		// the local y of the light, times half of the height
		glm::vec3 half_height{};
		// 1 for an ellipse, 0 for a rectangle
		std::uint32_t ellipse{};
		// the side the light shines to; normalized
		glm::vec3 direction{0.0f, 0.0f, -1.0f};
		float pad4{};
		// linear RGB times cd/m²
		glm::vec3 radiance{};
		float pad5{};
	};

	// as many lights as the shader takes; MAX_LIGHTS and MAX_AREA_LIGHTS in
	// scene.hlsli
	inline constexpr unsigned max_lights = 32;
	inline constexpr unsigned max_area_lights = 8;

	// fragment slot 2, once a frame
	struct lights_uniforms {
		// how many of the lights are used
		std::uint32_t count{};
		std::uint32_t area_count{};
		std::uint32_t pad[2]{};
		punctual_light lights[max_lights]{};
		area_light area_lights[max_area_lights]{};
	};

	inline constexpr unsigned draw_slot = 0;      // vertex
	inline constexpr unsigned material_slot = 0;  // fragment
	inline constexpr unsigned light_slot = 1;     // fragment
	inline constexpr unsigned lights_slot = 2;    // fragment
	inline constexpr unsigned sky_slot = 3;       // fragment
	inline constexpr unsigned fragment_uniforms = 4;

	// the samplers of the fragment shader, in the order of their slots: the
	// ones of the material, then the tables of the area lights and the sky
	enum class sampler_slot : unsigned {
		base_color,
		metallic_roughness,
		occlusion,
		emissive,
		normal,
		ltc_matrix,
		ltc_scale,
		sky
	};
	inline constexpr unsigned material_samplers = 5;
	inline constexpr unsigned fragment_samplers = 8;

	// fragment slot 3, once a frame
	struct sky_uniforms {
		// pyxel::sky_map::irradiance, in RGB, with a 0
		glm::vec4 irradiance[9]{};
		// the last mip level of the sky
		float max_level{};
		// the cosine and the sine of lighting::sky_yaw
		float yaw_cos{1.0f};
		float yaw_sin{};
		float pad{};
	};

	// fragment slot 0 of src/shaders/sky.frag.hlsl, once a frame
	struct background_uniforms {
		// the inverse of the camera's projection times its view
		glm::mat4 world_from_clip{1.0f};
		// where the camera is, in the world
		glm::vec3 eye{};
		// the cosine and the sine of lighting::sky_yaw
		float yaw_cos{1.0f};
		// the radiance shown for a sky of 1, times the exposure
		glm::vec3 scale{};
		float yaw_sin{};
	};

	static_assert(sizeof(glm::vec3) == 12 && sizeof(glm::vec4) == 16 && sizeof(glm::mat4) == 64);

	static_assert(sizeof(draw_uniforms) == 192);
	static_assert(offsetof(draw_uniforms, normal_from_model) == 64);
	static_assert(offsetof(draw_uniforms, world_from_model) == 128);

	static_assert(sizeof(texture_coords) == 32);
	static_assert(offsetof(texture_coords, v_row) == 16);

	static_assert(sizeof(material_uniforms) == 256);
	static_assert(offsetof(material_uniforms, grout_depth) == 240);
	static_assert(offsetof(material_uniforms, tile) == 208);
	static_assert(offsetof(material_uniforms, grout) == 224);
	static_assert(offsetof(material_uniforms, emissive) == 128);
	static_assert(offsetof(material_uniforms, normal_scale) == 140);
	static_assert(offsetof(material_uniforms, emissive_coords) == 144);
	static_assert(offsetof(material_uniforms, normal_coords) == 176);
	static_assert(offsetof(material_uniforms, metallic) == 16);
	static_assert(offsetof(material_uniforms, roughness) == 20);
	static_assert(offsetof(material_uniforms, alpha_cutoff) == 24);
	static_assert(offsetof(material_uniforms, occlusion_strength) == 28);
	static_assert(offsetof(material_uniforms, base_color_coords) == 32);
	static_assert(offsetof(material_uniforms, metallic_roughness_coords) == 64);
	static_assert(offsetof(material_uniforms, occlusion_coords) == 96);

	static_assert(sizeof(light_uniforms) == 64);
	static_assert(offsetof(light_uniforms, exposure) == 12);
	static_assert(offsetof(light_uniforms, sun_illuminance) == 16);
	static_assert(offsetof(light_uniforms, pad1) == 28);
	static_assert(offsetof(light_uniforms, ambient_illuminance) == 32);
	static_assert(offsetof(light_uniforms, emissive_luminance) == 44);
	static_assert(offsetof(light_uniforms, camera_position) == 48);

	static_assert(sizeof(punctual_light) == 64);
	static_assert(offsetof(punctual_light, range) == 12);
	static_assert(offsetof(punctual_light, direction) == 16);
	static_assert(offsetof(punctual_light, cone_scale) == 28);
	static_assert(offsetof(punctual_light, intensity) == 32);
	static_assert(offsetof(punctual_light, cone_offset) == 44);
	static_assert(offsetof(punctual_light, directional) == 48);

	static_assert(sizeof(area_light) == 80);
	static_assert(offsetof(area_light, range) == 12);
	static_assert(offsetof(area_light, half_width) == 16);
	static_assert(offsetof(area_light, cos_half_spread) == 28);
	static_assert(offsetof(area_light, half_height) == 32);
	static_assert(offsetof(area_light, ellipse) == 44);
	static_assert(offsetof(area_light, direction) == 48);
	static_assert(offsetof(area_light, radiance) == 64);

	static_assert(sizeof(sky_uniforms) == 160);
	static_assert(offsetof(sky_uniforms, max_level) == 144);
	static_assert(offsetof(sky_uniforms, yaw_cos) == 148);
	static_assert(offsetof(sky_uniforms, yaw_sin) == 152);

	static_assert(sizeof(background_uniforms) == 96);
	static_assert(offsetof(background_uniforms, eye) == 64);
	static_assert(offsetof(background_uniforms, yaw_cos) == 76);
	static_assert(offsetof(background_uniforms, scale) == 80);
	static_assert(offsetof(background_uniforms, yaw_sin) == 92);

	static_assert(sizeof(lights_uniforms) == 16 + 64 * max_lights + 80 * max_area_lights);
	static_assert(offsetof(lights_uniforms, area_count) == 4);
	static_assert(offsetof(lights_uniforms, lights) == 16);
	static_assert(offsetof(lights_uniforms, area_lights) == 16 + 64 * max_lights);

	// the vertex buffer: positions, normals, both sets of texture
	// coordinates and tangents, interleaved, at the locations of
	// vertex_input
	struct vertex {
		glm::vec3 position{};
		glm::vec3 normal{};
		glm::vec2 uv0{};
		glm::vec2 uv1{};
		// as loaded_model::mesh has it; zero for a mesh with no tangents
		glm::vec4 tangent{};
	};
	static_assert(sizeof(vertex) == 56);
	static_assert(offsetof(vertex, normal) == 12);
	static_assert(offsetof(vertex, uv0) == 24);
	static_assert(offsetof(vertex, uv1) == 32);
	static_assert(offsetof(vertex, tangent) == 40);
}  // namespace pyxel::sdl3::gpu::scene
