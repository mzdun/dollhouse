// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <cmath>
#include <pyxel/sdl3/gpu/tone_map_pass.hpp>
#include <scene_shaders.hpp>

#include "shader.hpp"
#include "tone_map_uniforms.hpp"

namespace pyxel::sdl3::gpu {
	namespace {
		// One triangle covering the screen, made up by the vertex shader;
		// writes the color only, as the scene pipelines do, so the window
		// stays opaque.
		graphics_pipeline_ptr create_pipeline(renderer const& target) {
			auto* const device = target.device();
			auto const vertex = create_shader(device, shaders::tone_map_vert, SDL_GPU_SHADERSTAGE_VERTEX, 0, 0);
			auto const fragment = create_shader(device, shaders::tone_map_frag, SDL_GPU_SHADERSTAGE_FRAGMENT,
			                                    tone::fragment_uniforms, tone::fragment_samplers);

			SDL_GPUColorTargetDescription color{};
			color.format = target.swapchain_format();
			color.blend_state.enable_color_write_mask = true;
			color.blend_state.color_write_mask =
			    SDL_GPU_COLORCOMPONENT_R | SDL_GPU_COLORCOMPONENT_G | SDL_GPU_COLORCOMPONENT_B;

			SDL_GPUGraphicsPipelineCreateInfo info{};
			info.vertex_shader = vertex.get();
			info.fragment_shader = fragment.get();
			info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
			info.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
			info.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
			info.target_info.color_target_descriptions = &color;
			info.target_info.num_color_targets = 1;

			// the pipeline keeps what it needs; the shaders go
			graphics_pipeline_ptr result{device, SDL_CreateGPUGraphicsPipeline(device, &info)};
			if (!result) throw_error("SDL_CreateGPUGraphicsPipeline");
			return result;
		}

		// the texels of the scene are read one to one
		sampler_ptr create_sampler(SDL_GPUDevice* device) {
			SDL_GPUSamplerCreateInfo info{};
			info.min_filter = SDL_GPU_FILTER_NEAREST;
			info.mag_filter = SDL_GPU_FILTER_NEAREST;
			info.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
			info.address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
			info.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
			info.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;

			sampler_ptr result{device, SDL_CreateGPUSampler(device, &info)};
			if (!result) throw_error("SDL_CreateGPUSampler");
			return result;
		}

		float srgb_to_linear(float value) noexcept {
			return value <= 0.04045f ? value / 12.92f : std::pow((value + 0.055f) / 1.055f, 2.4f);
		}
	}  // namespace

	tone_map_pass::tone_map_pass(renderer const& target)
	    : renderer_{&target}, pipeline_{create_pipeline(target)}, sampler_{create_sampler(target.device())} {}

	tone_map_pass::~tone_map_pass() = default;

	void tone_map_pass::record(SDL_GPUCommandBuffer* commands, SDL_GPURenderPass* target) {
		auto* const scene = renderer_->scene_texture();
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
