// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <pyxel/scene.hpp>
#include <pyxel/sdl3/gpu/renderer.hpp>
#include <pyxel/sdl3/gpu/resource.hpp>

namespace pyxel::sdl3::gpu {
	// GCOV_EXCL_START -- nothing in here runs without an SDL_GPUDevice, and the
	// tests have none: the CI runners have no GPU to make one with
	// Brings the display target of the renderer to the screen, with its
	// edges smoothed by the mode set. Draws nothing in a mode other than
	// fxaa, nor in a frame with no display target; the pass before it then
	// draws on the screen itself (see scene_pass::set_antialiasing). Create
	// it after the renderer and destroy it before, with the GPU idle.
	class antialias_pass : public pass {
	public:
		explicit antialias_pass(renderer const& target);  // throws
		~antialias_pass() override;

		antialias_pass(antialias_pass const&) = delete;
		antialias_pass& operator=(antialias_pass const&) = delete;

		pyxel::antialiasing mode() const noexcept { return mode_; }
		void set_mode(pyxel::antialiasing mode) noexcept { mode_ = mode; }

		// makes the pipeline again, when the swapchain format changes
		void prepare(SDL_GPUCommandBuffer* commands) override;
		void record(SDL_GPUCommandBuffer* commands, SDL_GPURenderPass* target) override;

	private:
		renderer const* renderer_;
		SDL_GPUTextureFormat format_;
		graphics_pipeline_ptr fxaa_;
		sampler_ptr sampler_;
		pyxel::antialiasing mode_{pyxel::antialiasing::off};
	};
	// GCOV_EXCL_STOP
}  // namespace pyxel::sdl3::gpu
