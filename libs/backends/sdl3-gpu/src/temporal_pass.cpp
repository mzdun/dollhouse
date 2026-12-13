// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <glm/gtc/matrix_transform.hpp>
#include <pyxel/sdl3/gpu/temporal_pass.hpp>
#include <scene_shaders.hpp>

#include "shader.hpp"
#include "temporal_uniforms.hpp"

namespace pyxel::sdl3::gpu {
	// GCOV_EXCL_START -- nothing in here runs without an SDL_GPUDevice, and the
	// tests have none: the CI runners have no GPU to make one with
	namespace {
		// the share of each new frame in the history: about the last ten
		// frames show in it, enough for the eight offsets of the jitter
		constexpr float current_weight = 0.1f;
		constexpr unsigned jitter_offsets = 8;

		// the radical inverse of `index` in `base`: 1/2, 1/4, 3/4, 1/8... for
		// 2; spread evenly over [0, 1) however many are taken
		float halton(unsigned index, unsigned base) noexcept {
			float result = 0.0f;
			float fraction = 1.0f;
			while (index > 0) {
				fraction /= static_cast<float>(base);
				result += fraction * static_cast<float>(index % base);
				index /= base;
			}
			return result;
		}
	}  // namespace

	temporal_pass::temporal_pass(renderer const& target)
	    : renderer_{&target}
	    , pipeline_{create_fullscreen_pipeline(target.device(),
	                                           target.scene_format(),
	                                           shaders::taa_frag,
	                                           temporal::fragment_uniforms,
	                                           temporal::fragment_samplers)}
	    , nearest_{create_screen_sampler(target.device(), SDL_GPU_FILTER_NEAREST)}
	    , linear_{create_screen_sampler(target.device(), SDL_GPU_FILTER_LINEAR)} {}

	temporal_pass::~temporal_pass() = default;

	void temporal_pass::set_enabled(bool on) noexcept {
		if (on && !enabled_) history_valid_ = false;
		enabled_ = on;
		if (!on) resolved_ = nullptr;
	}

	glm::vec2 temporal_pass::next_jitter(Uint32 width, Uint32 height) noexcept {
		if (!enabled_ || width == 0 || height == 0) return {};
		// from 1, as the 0th point of the sequence is (0, 0) in each base
		auto const index = frame_ % jitter_offsets + 1;
		++frame_;
		// in [-0.5, 0.5) of a pixel, then into [-1, 1] of the whole frame
		glm::vec2 const pixels{halton(index, 2) - 0.5f, halton(index, 3) - 0.5f};
		return {pixels.x * 2.0f / static_cast<float>(width), pixels.y * 2.0f / static_cast<float>(height)};
	}

	void temporal_pass::set_camera(glm::mat4 const& clip_from_world, glm::vec2 jitter) noexcept {
		clip_from_world_ = clip_from_world;
		jitter_ = jitter;
	}

	void temporal_pass::make_histories(Uint32 width, Uint32 height) {
		if (histories_[0] && width_ == width && height_ == height) return;

		auto* const device = renderer_->device();
		SDL_GPUTextureCreateInfo info{};
		info.type = SDL_GPU_TEXTURETYPE_2D;
		info.format = renderer_->scene_format();
		info.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
		info.width = width;
		info.height = height;
		info.layer_count_or_depth = 1;
		info.num_levels = 1;
		info.sample_count = SDL_GPU_SAMPLECOUNT_1;

		// the old ones are released once the GPU is done with them
		for (auto& history : histories_) {
			history = texture_ptr{device, SDL_CreateGPUTexture(device, &info)};
			if (!history) throw_error("SDL_CreateGPUTexture");
		}
		width_ = width;
		height_ = height;
		history_valid_ = false;
	}

	void temporal_pass::record_passes(SDL_GPUCommandBuffer* commands) {
		resolved_ = nullptr;
		auto* const scene = renderer_->scene_texture();
		auto* const depth = renderer_->depth_texture();
		if (!enabled_ || !scene || !depth) return;

		make_histories(renderer_->frame_width(), renderer_->frame_height());
		auto* const written = histories_[written_].get();
		// with no history yet, the shader does not read it, but something has
		// to be bound
		auto* const previous = history_valid_ ? histories_[1 - written_].get() : scene;

		auto const jittered = glm::translate(glm::mat4{1.0f}, glm::vec3{jitter_, 0.0f}) * clip_from_world_;
		temporal::temporal_uniforms const uniforms{
		    .previous_from_current = previous_clip_from_world_ * glm::inverse(jittered),
		    .jitter = jitter_,
		    .current_weight = current_weight,
		    .reset = history_valid_ ? 0u : 1u,
		};

		SDL_GPUColorTargetInfo color{};
		color.texture = written;
		// every texel is written
		color.load_op = SDL_GPU_LOADOP_DONT_CARE;
		color.store_op = SDL_GPU_STOREOP_STORE;

		SDL_GPURenderPass* render_pass = SDL_BeginGPURenderPass(commands, &color, 1, nullptr);
		if (!render_pass) throw_error("SDL_BeginGPURenderPass");
		SDL_PushGPUFragmentUniformData(commands, temporal::uniforms_slot, &uniforms, sizeof(uniforms));
		SDL_BindGPUGraphicsPipeline(render_pass, pipeline_.get());
		std::array<SDL_GPUTextureSamplerBinding, temporal::fragment_samplers> const bindings{{
		    {.texture = scene, .sampler = nearest_.get()},
		    {.texture = depth, .sampler = nearest_.get()},
		    {.texture = previous, .sampler = linear_.get()},
		}};
		SDL_BindGPUFragmentSamplers(render_pass, 0, bindings.data(), static_cast<Uint32>(bindings.size()));
		SDL_DrawGPUPrimitives(render_pass, 3, 1, 0, 0);
		SDL_EndGPURenderPass(render_pass);

		resolved_ = written;
		written_ = 1 - written_;
		history_valid_ = true;
		previous_clip_from_world_ = clip_from_world_;
	}
	// GCOV_EXCL_STOP
}  // namespace pyxel::sdl3::gpu
