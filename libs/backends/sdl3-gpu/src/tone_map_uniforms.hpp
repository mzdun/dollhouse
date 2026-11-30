// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <cstddef>
#include <cstdint>
#include <pyxel/math/glm.hpp>

// The uniform block of src/shaders/tone_map.frag.hlsl; a change here needs a
// change there.
namespace pyxel::sdl3::gpu::tone {
	// fragment slot 0, once a frame
	struct tone_map_uniforms {
		// linear, on the screen: the clear color of the renderer, decoded
		// from sRGB
		glm::vec3 background{};
		// the values of pyxel::tone_map
		std::uint32_t tone_map{};
	};

	inline constexpr unsigned uniforms_slot = 0;
	inline constexpr unsigned fragment_uniforms = 1;
	// the scene target
	inline constexpr unsigned fragment_samplers = 1;

	static_assert(sizeof(tone_map_uniforms) == 16);
	static_assert(offsetof(tone_map_uniforms, tone_map) == 12);
}  // namespace pyxel::sdl3::gpu::tone
