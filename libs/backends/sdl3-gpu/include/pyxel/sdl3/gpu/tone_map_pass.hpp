// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <pyxel/scene.hpp>
#include <pyxel/sdl3/gpu/renderer.hpp>
#include <pyxel/sdl3/gpu/resource.hpp>

namespace pyxel::sdl3::gpu {
	// Brings the scene target of the renderer to the screen: the luminance,
	// after the exposure, through the tone map, with the clear color of the
	// renderer wherever the background still shows (by the alpha of the
	// target), then into sRGB. Draws nothing in a frame with no scene
	// target. Create it after the renderer and destroy it before, with the
	// GPU idle.
	class tone_map_pass : public pass {
	public:
		explicit tone_map_pass(renderer const& target);  // throws
		~tone_map_pass() override;

		tone_map_pass(tone_map_pass const&) = delete;
		tone_map_pass& operator=(tone_map_pass const&) = delete;

		void set_tone_map(tone_map mode) noexcept { mode_ = mode; }

		void record(SDL_GPUCommandBuffer* commands, SDL_GPURenderPass* target) override;

	private:
		renderer const* renderer_;
		graphics_pipeline_ptr pipeline_;
		sampler_ptr sampler_;
		tone_map mode_{tone_map::neutral};
	};
}  // namespace pyxel::sdl3::gpu
