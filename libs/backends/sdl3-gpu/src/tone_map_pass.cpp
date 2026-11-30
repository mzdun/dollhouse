// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <cmath>
#include <pyxel/sdl3/gpu/tone_map_pass.hpp>
#include <scene_shaders.hpp>

#include "shader.hpp"
#include "tone_map_uniforms.hpp"

namespace pyxel::sdl3::gpu {
	namespace {
		float srgb_to_linear(float value) noexcept {
			return value <= 0.04045f ? value / 12.92f : std::pow((value + 0.055f) / 1.055f, 2.4f);
		}
	}  // namespace

	tone_map_pass::tone_map_pass(renderer const& target)
	    : renderer_{&target}
	    , pipeline_{create_fullscreen_pipeline(target.device(),
	                                           target.swapchain_format(),
	                                           shaders::tone_map_frag,
	                                           tone::fragment_uniforms,
	                                           tone::fragment_samplers)}  // the texels of the scene are read one to one
	    , sampler_{create_screen_sampler(target.device(), SDL_GPU_FILTER_NEAREST)} {}

	tone_map_pass::~tone_map_pass() = default;

	void tone_map_pass::record(SDL_GPUCommandBuffer* commands, SDL_GPURenderPass* target) {
		auto* const resolved = source_ ? source_->resolved() : nullptr;
		auto* const scene = resolved ? resolved : renderer_->scene_texture();
		if (!scene) return;

		auto const& clear = renderer_->clear_color;
		tone::tone_map_uniforms const uniforms{
		    .background = {srgb_to_linear(clear.r), srgb_to_linear(clear.g), srgb_to_linear(clear.b)},
		    .tone_map = static_cast<std::uint32_t>(mode_),
		};
		SDL_PushGPUFragmentUniformData(commands, tone::uniforms_slot, &uniforms, sizeof(uniforms));

		SDL_BindGPUGraphicsPipeline(target, pipeline_.get());
		SDL_GPUTextureSamplerBinding const binding{.texture = scene, .sampler = sampler_.get()};
		SDL_BindGPUFragmentSamplers(target, 0, &binding, 1);
		SDL_DrawGPUPrimitives(target, 3, 1, 0, 0);
	}
}  // namespace pyxel::sdl3::gpu
