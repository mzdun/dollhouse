// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <pyxel/sdl3/gpu/antialias_pass.hpp>
#include <scene_shaders.hpp>

#include "shader.hpp"

namespace pyxel::sdl3::gpu {
	antialias_pass::antialias_pass(renderer const& target)
	    : renderer_{&target}
	    , fxaa_{create_fullscreen_pipeline(target.device(), target.swapchain_format(), shaders::fxaa_frag, 0, 1)}
	    // FXAA reads between the texels, so the filter does the blending
	    , sampler_{create_screen_sampler(target.device(), SDL_GPU_FILTER_LINEAR)} {}

	antialias_pass::~antialias_pass() = default;

	void antialias_pass::record(SDL_GPUCommandBuffer*, SDL_GPURenderPass* target) {
		if (mode_ != pyxel::antialiasing::fxaa) return;
		auto* const display = renderer_->display_texture();
		if (!display) return;

		SDL_BindGPUGraphicsPipeline(target, fxaa_.get());
		SDL_GPUTextureSamplerBinding const binding{.texture = display, .sampler = sampler_.get()};
		SDL_BindGPUFragmentSamplers(target, 0, &binding, 1);
		SDL_DrawGPUPrimitives(target, 3, 1, 0, 0);
	}
}  // namespace pyxel::sdl3::gpu
