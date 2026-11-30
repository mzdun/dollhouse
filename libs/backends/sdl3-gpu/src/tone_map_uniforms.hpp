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
		// the values of pyxel::app::output_mode
		std::uint32_t output_mode{};
		// in nits; what 1 is on the screen
		float paper_white{80.0f};
		// the peak of the screen over the paper white; 1 for the SDR output
		float headroom{1.0f};
		// for the curves with no peak of their own: keeps the middle grey
		// where the curve puts it in SDR (see tone_map.hlsli)
		float input_scale{1.0f};
	};

	inline constexpr unsigned uniforms_slot = 0;
	inline constexpr unsigned fragment_uniforms = 1;
	// the scene target
	inline constexpr unsigned fragment_samplers = 1;

	static_assert(sizeof(tone_map_uniforms) == 32);
	static_assert(offsetof(tone_map_uniforms, tone_map) == 12);
	static_assert(offsetof(tone_map_uniforms, output_mode) == 16);
	static_assert(offsetof(tone_map_uniforms, paper_white) == 20);
	static_assert(offsetof(tone_map_uniforms, headroom) == 24);
	static_assert(offsetof(tone_map_uniforms, input_scale) == 28);
}  // namespace pyxel::sdl3::gpu::tone
