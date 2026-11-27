// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <SDL3/SDL_gpu.h>
#include <cstdint>
#include <span>

namespace pyxel::sdl3::gpu {
	// A shader built into the library by add_shaders() (see
	// .flow/cmake/shaders.cmake), in every format it was compiled to.
	struct compiled_shader {
		std::span<std::uint8_t const> spirv{};
		std::span<std::uint8_t const> dxil{};

		struct code_t {
			SDL_GPUShaderFormat format{SDL_GPU_SHADERFORMAT_INVALID};
			std::span<std::uint8_t const> bytes{};
		};

		// The code in the first of SPIR-V and DXIL the device takes, given
		// SDL_GetGPUShaderFormats(); an INVALID format and no bytes, if it
		// takes neither.
		code_t code_for(SDL_GPUShaderFormat formats) const noexcept {
			if ((formats & SDL_GPU_SHADERFORMAT_SPIRV) != 0 && !spirv.empty())
				return {.format = SDL_GPU_SHADERFORMAT_SPIRV, .bytes = spirv};
			if ((formats & SDL_GPU_SHADERFORMAT_DXIL) != 0 && !dxil.empty())
				return {.format = SDL_GPU_SHADERFORMAT_DXIL, .bytes = dxil};
			return {};
		}
	};
}  // namespace pyxel::sdl3::gpu
