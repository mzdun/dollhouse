// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <cstddef>
#include <cstdint>

// The uniform block of src/shaders/fxaa.frag.hlsl and
// src/shaders/ui_overlay.frag.hlsl; a change here needs a change there.
namespace pyxel::sdl3::gpu::output {
	// fragment slot 0, once a frame
	struct output_uniforms {
		// the values of pyxel::app::output_mode
		std::uint32_t output_mode{};
		// in nits; what 1 is on the screen
		float paper_white{80.0f};
		// the cbuffer is padded to 16 bytes
		float padding[2]{};
	};

	inline constexpr unsigned uniforms_slot = 0;
	inline constexpr unsigned fragment_uniforms = 1;
	// the display target, or the UI layer
	inline constexpr unsigned fragment_samplers = 1;

	static_assert(sizeof(output_uniforms) == 16);
	static_assert(offsetof(output_uniforms, output_mode) == 0);
	static_assert(offsetof(output_uniforms, paper_white) == 4);
}  // namespace pyxel::sdl3::gpu::output
