// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include "shader.hpp"

#include <pyxel/sdl3/handles.hpp>
#include <scene_shaders.hpp>
#include <stdexcept>

namespace pyxel::sdl3::gpu {
	// GCOV_EXCL_START -- nothing in here runs without an SDL_GPUDevice, and the
	// tests have none: the CI runners have no GPU to make one with
	shader_ptr create_shader(SDL_GPUDevice* device,
	                         compiled_shader const& shader,
	                         SDL_GPUShaderStage stage,
	                         Uint32 uniform_buffers,
	                         Uint32 samplers) {
		auto const code = shader.code_for(SDL_GetGPUShaderFormats(device));
		if (code.format == SDL_GPU_SHADERFORMAT_INVALID)
			throw std::runtime_error{"the GPU takes neither SPIR-V nor DXIL shaders"};

		SDL_GPUShaderCreateInfo info{};
		info.code_size = code.bytes.size();
		info.code = code.bytes.data();
		info.entrypoint = "main";
		info.format = code.format;
		info.stage = stage;
		info.num_uniform_buffers = uniform_buffers;
		info.num_samplers = samplers;

		shader_ptr result{device, SDL_CreateGPUShader(device, &info)};
		if (!result) throw_error("SDL_CreateGPUShader");
		return result;
	}

	graphics_pipeline_ptr create_fullscreen_pipeline(SDL_GPUDevice* device,
	                                                 SDL_GPUTextureFormat format,
	                                                 compiled_shader const& fragment,
	                                                 Uint32 uniform_buffers,
	                                                 Uint32 samplers,
	                                                 bool premultiplied) {
		auto const vertex_shader = create_shader(device, shaders::fullscreen_vert, SDL_GPU_SHADERSTAGE_VERTEX, 0, 0);
		auto const fragment_shader =
		    create_shader(device, fragment, SDL_GPU_SHADERSTAGE_FRAGMENT, uniform_buffers, samplers);

		SDL_GPUColorTargetDescription color{};
		color.format = format;
		color.blend_state.enable_color_write_mask = true;
		color.blend_state.color_write_mask =
		    SDL_GPU_COLORCOMPONENT_R | SDL_GPU_COLORCOMPONENT_G | SDL_GPU_COLORCOMPONENT_B;
		if (premultiplied) {
			color.blend_state.enable_blend = true;
			color.blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
			color.blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
			color.blend_state.color_blend_op = SDL_GPU_BLENDOP_ADD;
			// not written, but the blend state wants them valid
			color.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
			color.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
			color.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
		}

		SDL_GPUGraphicsPipelineCreateInfo info{};
		info.vertex_shader = vertex_shader.get();
		info.fragment_shader = fragment_shader.get();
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

	sampler_ptr create_screen_sampler(SDL_GPUDevice* device, SDL_GPUFilter filter) {
		SDL_GPUSamplerCreateInfo info{};
		info.min_filter = filter;
		info.mag_filter = filter;
		info.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
		info.address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
		info.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
		info.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;

		sampler_ptr result{device, SDL_CreateGPUSampler(device, &info)};
		if (!result) throw_error("SDL_CreateGPUSampler");
		return result;
	}
	// GCOV_EXCL_STOP
}  // namespace pyxel::sdl3::gpu
