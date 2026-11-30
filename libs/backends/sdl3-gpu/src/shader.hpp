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

	// One triangle covering the whole target (fullscreen.vert.hlsl), with
	// the fragment shader given, into a color target of `format` and no
	// depth; writes the color only, so the window stays opaque. With
	// `premultiplied`, the color is blended over the target, as
	// ONE, ONE_MINUS_SRC_ALPHA; without it, it replaces the target.
	graphics_pipeline_ptr create_fullscreen_pipeline(SDL_GPUDevice* device,
	                                                 SDL_GPUTextureFormat format,
	                                                 compiled_shader const& fragment,
	                                                 Uint32 uniform_buffers,
	                                                 Uint32 samplers,
	                                                 bool premultiplied = false);

	// A sampler of the full-screen passes: one level, clamped to the edges;
	// NEAREST reads the texels one to one, LINEAR blends between them.
	sampler_ptr create_screen_sampler(SDL_GPUDevice* device, SDL_GPUFilter filter);
}  // namespace pyxel::sdl3::gpu
