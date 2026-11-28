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

	// fragment slot 0, for every draw
	struct material_uniforms {
		glm::vec4 base_color{1.0f};
		float metallic{};
		float roughness{1.0f};
		float pad0{};
		float pad1{};
	};

	// fragment slot 1, once a frame
	struct light_uniforms {
		glm::vec3 towards_sun{0.0f, 1.0f, 0.0f};
		float exposure{1.0f};
		glm::vec3 sun_illuminance{1.0f};
		// the values of pyxel::tone_map
		std::uint32_t tone_map{};
		glm::vec3 ambient_illuminance{};
		float pad1{};
		glm::vec3 camera_position{};
		float pad2{};
	};

	inline constexpr unsigned draw_slot = 0;      // vertex
	inline constexpr unsigned material_slot = 0;  // fragment
	inline constexpr unsigned light_slot = 1;     // fragment

	static_assert(sizeof(glm::vec3) == 12 && sizeof(glm::vec4) == 16 && sizeof(glm::mat4) == 64);

	static_assert(sizeof(draw_uniforms) == 192);
	static_assert(offsetof(draw_uniforms, normal_from_model) == 64);
	static_assert(offsetof(draw_uniforms, world_from_model) == 128);

	static_assert(sizeof(material_uniforms) == 32);
	static_assert(offsetof(material_uniforms, metallic) == 16);
	static_assert(offsetof(material_uniforms, roughness) == 20);

	static_assert(sizeof(light_uniforms) == 64);
	static_assert(offsetof(light_uniforms, exposure) == 12);
	static_assert(offsetof(light_uniforms, sun_illuminance) == 16);
	static_assert(offsetof(light_uniforms, tone_map) == 28);
	static_assert(offsetof(light_uniforms, ambient_illuminance) == 32);
	static_assert(offsetof(light_uniforms, camera_position) == 48);

	// the vertex buffer: positions and normals, interleaved, at the locations
	// of vertex_input
	struct vertex {
		glm::vec3 position{};
		glm::vec3 normal{};
	};
	static_assert(sizeof(vertex) == 24);
	static_assert(offsetof(vertex, normal) == 12);
}  // namespace pyxel::sdl3::gpu::scene
