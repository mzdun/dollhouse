// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <algorithm>
#include <cmath>
#include <pyxel/sdl3/gpu/tone_map_pass.hpp>
#include <scene_shaders.hpp>

#include "shader.hpp"
#include "tone_map_uniforms.hpp"

namespace pyxel::sdl3::gpu {
	// GCOV_EXCL_START -- nothing in here runs without an SDL_GPUDevice, and the
	// tests have none: the CI runners have no GPU to make one with
	namespace {
		float srgb_to_linear(float value) noexcept {
			return value <= 0.04045f ? value / 12.92f : std::pow((value + 0.055f) / 1.055f, 2.4f);
		}

		graphics_pipeline_ptr create_pipeline(SDL_GPUDevice* device, SDL_GPUTextureFormat format) {
			return create_fullscreen_pipeline(device, format, shaders::tone_map_frag, tone::fragment_uniforms,
			                                  tone::fragment_samplers);
		}

		// What the curves of tone_map.hlsli make of the middle grey.
		constexpr float middle_grey = 0.18f;

		// The fit of ACES by Krzysztof Narkowicz, as in tone_map.hlsli: y (a y
		// + b) / (y (c y + d) + e).
		constexpr float aces_a = 2.51f;
		constexpr float aces_b = 0.03f;
		constexpr float aces_c = 2.43f;
		constexpr float aces_d = 0.59f;
		constexpr float aces_e = 0.14f;

		float aces(float y) noexcept { return y * (aces_a * y + aces_b) / (y * (aces_c * y + aces_d) + aces_e); }

		// where the curve gives `value`: the root of (a - v c) y² + (b - v d) y
		// - v e = 0, for a `value` under a / c
		float inverse_aces(float value) noexcept {
			auto const qa = aces_a - value * aces_c;
			auto const qb = aces_b - value * aces_d;
			auto const qc = -value * aces_e;
			return (-qb + std::sqrt(qb * qb - 4.0f * qa * qc)) / (2.0f * qa);
		}

		// The scale of the luminance, for apply_tone_map() of tone_map.hlsli
		// to keep the middle grey where the curve puts it in SDR, with the
		// curve stretched over `headroom`: headroom · f(scale · 0.18 /
		// headroom) = f(0.18). The neutral curve keeps the middle grey on
		// its own.
		float input_scale(tone_map mode, float headroom) noexcept {
			if (headroom <= 1.0f) return 1.0f;
			float stretched{};
			switch (mode) {
				case tone_map::aces:
					stretched = inverse_aces(aces(middle_grey) / headroom);
					break;
				case tone_map::reinhard: {
					// c / (1 + c) = t, for c = t / (1 - t)
					auto const target = middle_grey / (1.0f + middle_grey) / headroom;
					stretched = target / (1.0f - target);
					break;
				}
				default:
					return 1.0f;
			}
			return stretched * headroom / middle_grey;
		}
	}  // namespace

	// the texels of the scene are read one to one
	tone_map_pass::tone_map_pass(renderer const& target)
	    : renderer_{&target}
	    , format_{target.swapchain_format()}
	    , pipeline_{create_pipeline(target.device(), format_)}
	    , sampler_{create_screen_sampler(target.device(), SDL_GPU_FILTER_NEAREST)} {}

	tone_map_pass::~tone_map_pass() = default;

	void tone_map_pass::prepare(SDL_GPUCommandBuffer*) {
		auto const format = renderer_->swapchain_format();
		if (format == format_) return;
		// the old one is released once the GPU is done with it
		pipeline_ = create_pipeline(renderer_->device(), format);
		format_ = format;
	}

	void tone_map_pass::record(SDL_GPUCommandBuffer* commands, SDL_GPURenderPass* target) {
		auto* const resolved = source_ ? source_->resolved() : nullptr;
		auto* const scene = resolved ? resolved : renderer_->scene_texture();
		if (!scene) return;

		auto const& clear = renderer_->clear_color;
		auto const output = renderer_->current_output();
		auto const levels = renderer_->levels();
		auto const headroom = output == app::output_mode::sdr ? 1.0f : levels.peak / levels.paper_white;
		tone::tone_map_uniforms const uniforms{
		    .background = {srgb_to_linear(clear.r), srgb_to_linear(clear.g), srgb_to_linear(clear.b)},
		    .tone_map = static_cast<std::uint32_t>(mode_),
		    .output_mode = static_cast<std::uint32_t>(output),
		    .paper_white = levels.paper_white,
		    .headroom = headroom,
		    .input_scale = input_scale(mode_, headroom),
		};
		SDL_PushGPUFragmentUniformData(commands, tone::uniforms_slot, &uniforms, sizeof(uniforms));

		SDL_BindGPUGraphicsPipeline(target, pipeline_.get());
		SDL_GPUTextureSamplerBinding const binding{.texture = scene, .sampler = sampler_.get()};
		SDL_BindGPUFragmentSamplers(target, 0, &binding, 1);
		SDL_DrawGPUPrimitives(target, 3, 1, 0, 0);
	}
	// GCOV_EXCL_STOP
}  // namespace pyxel::sdl3::gpu
