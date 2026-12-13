// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <pyxel/sdl3/gpu/ui_overlay_pass.hpp>
#include <scene_shaders.hpp>

#include "output_uniforms.hpp"
#include "shader.hpp"

namespace pyxel::sdl3::gpu {
	// GCOV_EXCL_START -- nothing in here runs without an SDL_GPUDevice, and the
	// tests have none: the CI runners have no GPU to make one with
	namespace {
		graphics_pipeline_ptr create_pipeline(SDL_GPUDevice* device, SDL_GPUTextureFormat format) {
			return create_fullscreen_pipeline(device, format, shaders::ui_overlay_frag, output::fragment_uniforms,
			                                  output::fragment_samplers, true);
		}
	}  // namespace

	// the layer is the size of the screen, read one to one
	ui_overlay_pass::ui_overlay_pass(renderer const& target)
	    : renderer_{&target}
	    , format_{target.swapchain_format()}
	    , pipeline_{create_pipeline(target.device(), format_)}
	    , sampler_{create_screen_sampler(target.device(), SDL_GPU_FILTER_NEAREST)} {}

	ui_overlay_pass::~ui_overlay_pass() = default;

	void ui_overlay_pass::prepare(SDL_GPUCommandBuffer*) {
		auto const format = renderer_->swapchain_format();
		if (format == format_) return;
		// the old one is released once the GPU is done with it
		pipeline_ = create_pipeline(renderer_->device(), format);
		format_ = format;
	}

	void ui_overlay_pass::record(SDL_GPUCommandBuffer* commands, SDL_GPURenderPass* target) {
		auto* const ui = renderer_->ui_texture();
		if (!ui) return;

		output::output_uniforms const uniforms{
		    .output_mode = static_cast<std::uint32_t>(renderer_->current_output()),
		    .paper_white = renderer_->levels().paper_white,
		};
		SDL_PushGPUFragmentUniformData(commands, output::uniforms_slot, &uniforms, sizeof(uniforms));

		SDL_BindGPUGraphicsPipeline(target, pipeline_.get());
		SDL_GPUTextureSamplerBinding const binding{.texture = ui, .sampler = sampler_.get()};
		SDL_BindGPUFragmentSamplers(target, 0, &binding, 1);
		SDL_DrawGPUPrimitives(target, 3, 1, 0, 0);
	}
	// GCOV_EXCL_STOP
}  // namespace pyxel::sdl3::gpu
