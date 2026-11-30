// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <cstddef>
#include <cstdint>
#include <pyxel/math/glm.hpp>

// The uniform block of src/shaders/taa.frag.hlsl; a change here needs a
// change there.
namespace pyxel::sdl3::gpu::temporal {
	// fragment slot 0, once a frame
	struct temporal_uniforms {
		// from the clip space of this frame, as jittered, into the clip space
		// of the last one, without its jitter
		glm::mat4 previous_from_current{1.0f};
		// the jitter of this frame, in the normalized device coordinates
		glm::vec2 jitter{};
		// the share of this frame in the result
		float current_weight{};
		// non-zero: no history to blend with
		std::uint32_t reset{};
	};

	inline constexpr unsigned uniforms_slot = 0;
	inline constexpr unsigned fragment_uniforms = 1;
	// the scene target, its depth buffer and the history
	inline constexpr unsigned fragment_samplers = 3;

	static_assert(sizeof(temporal_uniforms) == 80);
	static_assert(offsetof(temporal_uniforms, jitter) == 64);
	static_assert(offsetof(temporal_uniforms, current_weight) == 72);
	static_assert(offsetof(temporal_uniforms, reset) == 76);
}  // namespace pyxel::sdl3::gpu::temporal
