// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include "shader.hpp"

#include <pyxel/sdl3/handles.hpp>
#include <stdexcept>

namespace pyxel::sdl3::gpu {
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
}  // namespace pyxel::sdl3::gpu
