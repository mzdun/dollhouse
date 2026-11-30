// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <pyxel/sdl3/gpu/resource.hpp>

#include "compiled_shader.hpp"

namespace pyxel::sdl3::gpu {
	// The shader in the first format the device takes (see
	// compiled_shader::code_for), with `main` as its entry point; throws,
	// if the device takes none of them, or cannot create it.
	shader_ptr create_shader(SDL_GPUDevice* device,
	                         compiled_shader const& shader,
	                         SDL_GPUShaderStage stage,
	                         Uint32 uniform_buffers,
	                         Uint32 samplers);
}  // namespace pyxel::sdl3::gpu
