// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <pyxel/sdl3/gpu/antialias_pass.hpp>
#include <scene_shaders.hpp>

#include "output_uniforms.hpp"
#include "shader.hpp"

namespace pyxel::sdl3::gpu {
	// GCOV_EXCL_START -- nothing in here runs without an SDL_GPUDevice, and the
	// tests have none: the CI runners have no GPU to make one with
	namespace {
		graphics_pipeline_ptr create_fxaa(SDL_GPUDevice* device, SDL_GPUTextureFormat format) {
			return create_fullscreen_pipeline(device, format, shaders::fxaa_frag, output::fragment_uniforms,
			                                  output::fragment_samplers);
		}
	}  // namespace

	antialias_pass::antialias_pass(renderer const& target)
	    : renderer_{&target}
	    , format_{target.swapchain_format()}
	    , fxaa_{create_fxaa(target.device(), format_)}
	    // FXAA reads between the texels, so the filter does the blending
	    , sampler_{create_screen_sampler(target.device(), SDL_GPU_FILTER_LINEAR)} {}

	antialias_pass::~antialias_pass() = default;

	void antialias_pass::prepare(SDL_GPUCommandBuffer*) {
		auto const format = renderer_->swapchain_format();
		if (format == format_) return;
		// the old one is released once the GPU is done with it
		fxaa_ = create_fxaa(renderer_->device(), format);
		format_ = format;
	}

	void antialias_pass::record(SDL_GPUCommandBuffer* commands, SDL_GPURenderPass* target) {
		if (mode_ != pyxel::antialiasing::fxaa) return;
		auto* const display = renderer_->display_texture();
		if (!display) return;

		output::output_uniforms const uniforms{
		    .output_mode = static_cast<std::uint32_t>(renderer_->current_output()),
		    .paper_white = renderer_->levels().paper_white,
		};
		SDL_PushGPUFragmentUniformData(commands, output::uniforms_slot, &uniforms, sizeof(uniforms));

		SDL_BindGPUGraphicsPipeline(target, fxaa_.get());
		SDL_GPUTextureSamplerBinding const binding{.texture = display, .sampler = sampler_.get()};
		SDL_BindGPUFragmentSamplers(target, 0, &binding, 1);
		SDL_DrawGPUPrimitives(target, 3, 1, 0, 0);
	}
	// GCOV_EXCL_STOP
}  // namespace pyxel::sdl3::gpu
