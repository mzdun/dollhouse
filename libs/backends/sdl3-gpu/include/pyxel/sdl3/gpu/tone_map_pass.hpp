// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <pyxel/scene.hpp>
#include <pyxel/sdl3/gpu/renderer.hpp>
#include <pyxel/sdl3/gpu/resource.hpp>
#include <pyxel/sdl3/gpu/temporal_pass.hpp>

namespace pyxel::sdl3::gpu {
	// GCOV_EXCL_START -- nothing in here runs without an SDL_GPUDevice, and the
	// tests have none: the CI runners have no GPU to make one with
	// Brings the scene target of the renderer to the screen, or to the
	// display target for an antialias_pass to finish: the luminance, after
	// the exposure, through the tone map, with the clear color of the
	// renderer wherever the background still shows (by the alpha of the
	// target), then encoded for the output of the renderer: into sRGB, or,
	// for an HDR output, with the white at the paper white and the
	// highlights fitted under the peak (see renderer::levels()). Draws
	// nothing in a frame with no scene target. Create it after the renderer
	// and destroy it before, with the GPU idle.
	class tone_map_pass : public pass {
	public:
		explicit tone_map_pass(renderer const& target);  // throws
		~tone_map_pass() override;

		tone_map_pass(tone_map_pass const&) = delete;
		tone_map_pass& operator=(tone_map_pass const&) = delete;

		void set_tone_map(tone_map mode) noexcept { mode_ = mode; }
		// pass_target::screen (the default) or pass_target::display
		void set_output(pass_target output) noexcept { output_ = output; }
		// reads temporal_pass::resolved() of the pass given in place of the
		// scene target, in the frames it has one; null: the scene target
		// always
		void set_source(temporal_pass const* source) noexcept { source_ = source; }

		// makes the pipeline again, when the swapchain format changes
		void prepare(SDL_GPUCommandBuffer* commands) override;
		void record(SDL_GPUCommandBuffer* commands, SDL_GPURenderPass* target) override;
		pass_target draws_into() const noexcept override { return output_; }

	private:
		renderer const* renderer_;
		SDL_GPUTextureFormat format_;
		graphics_pipeline_ptr pipeline_;
		sampler_ptr sampler_;
		tone_map mode_{tone_map::neutral};
		pass_target output_{pass_target::screen};
		temporal_pass const* source_{nullptr};
	};
	// GCOV_EXCL_STOP
}  // namespace pyxel::sdl3::gpu
