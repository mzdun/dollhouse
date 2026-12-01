// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <cstddef>
#include <cstdint>
#include <pyxel/math/glm.hpp>

// The uniform blocks of src/shaders/mask.vert.hlsl and
// src/shaders/outline.frag.hlsl; a change here needs a change there.
namespace pyxel::sdl3::gpu::highlight {
	// vertex slot 0, for every draw of the mask
	struct mask_uniforms {
		// the camera's view-projection, with no jitter, times the matrix of
		// the node
		glm::mat4 clip_from_model{1.0f};
	};

	// fragment slot 0, once a frame
	struct outline_uniforms {
		// sRGB, with straight alpha
		glm::vec4 color{1.0f};
		// the values of pyxel::app::output_mode
		std::uint32_t output_mode{};
		// in nits; the white of the UI
		float paper_white{80.0f};
		// in pixels
		float width{2.0f};
		float padding{};
	};

	inline constexpr unsigned uniforms_slot = 0;
	inline constexpr unsigned mask_vertex_uniforms = 1;
	inline constexpr unsigned outline_fragment_uniforms = 1;
	// the mask
	inline constexpr unsigned outline_fragment_samplers = 1;

	static_assert(sizeof(mask_uniforms) == 64);
	static_assert(sizeof(outline_uniforms) == 32);
	static_assert(offsetof(outline_uniforms, color) == 0);
	static_assert(offsetof(outline_uniforms, output_mode) == 16);
	static_assert(offsetof(outline_uniforms, paper_white) == 20);
	static_assert(offsetof(outline_uniforms, width) == 24);
}  // namespace pyxel::sdl3::gpu::highlight
