// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <pyxel/sdl3/gpu/renderer.hpp>
#include <pyxel/sdl3/gpu/resource.hpp>

namespace pyxel::sdl3::gpu {
	// GCOV_EXCL_START -- nothing in here runs without an SDL_GPUDevice, and the
	// tests have none: the CI runners have no GPU to make one with
	// Blends the UI layer of the renderer over the screen, for an HDR
	// output: the sRGB of the UI, decoded, with its white at the paper white
	// (see renderer::levels()), encoded for the screen. Draws nothing in a
	// frame with no UI layer, as with the SDR output, where the UI is drawn
	// on the screen itself (see imgui_pass). Add it after the passes drawing
	// into the UI layer. Create it after the renderer and destroy it before,
	// with the GPU idle.
	class ui_overlay_pass : public pass {
	public:
		explicit ui_overlay_pass(renderer const& target);  // throws
		~ui_overlay_pass() override;

		ui_overlay_pass(ui_overlay_pass const&) = delete;
		ui_overlay_pass& operator=(ui_overlay_pass const&) = delete;

		// makes the pipeline again, when the swapchain format changes
		void prepare(SDL_GPUCommandBuffer* commands) override;
		void record(SDL_GPUCommandBuffer* commands, SDL_GPURenderPass* target) override;

	private:
		renderer const* renderer_;
		SDL_GPUTextureFormat format_;
		graphics_pipeline_ptr pipeline_;
		sampler_ptr sampler_;
	};
	// GCOV_EXCL_STOP
}  // namespace pyxel::sdl3::gpu
