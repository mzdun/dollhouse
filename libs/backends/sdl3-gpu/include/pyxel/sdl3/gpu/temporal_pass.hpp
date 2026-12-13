// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <array>
#include <pyxel/math/glm.hpp>
#include <pyxel/sdl3/gpu/renderer.hpp>
#include <pyxel/sdl3/gpu/resource.hpp>

namespace pyxel::sdl3::gpu {
	// GCOV_EXCL_START -- nothing in here runs without an SDL_GPUDevice, and the
	// tests have none: the CI runners have no GPU to make one with
	// Temporal Anti-Aliasing: blends the scene target of each frame, drawn
	// with a jitter of the projection (see jitter()), into a history of the
	// frames before, reprojected by the depth buffer and the camera of the
	// last frame. Runs in render passes of its own, between the scene and the
	// tone map, which then reads resolved() in place of the scene target.
	// Needs renderer::depth_readable(); does nothing while disabled, or in a
	// frame with no scene target. Create it after the renderer and destroy it
	// before, with the GPU idle.
	class temporal_pass : public pass {
	public:
		explicit temporal_pass(renderer const& target);  // throws
		~temporal_pass() override;

		temporal_pass(temporal_pass const&) = delete;
		temporal_pass& operator=(temporal_pass const&) = delete;

		bool enabled() const noexcept { return enabled_; }
		// the history starts over, when it is enabled again
		void set_enabled(bool on) noexcept;
		// the next frame starts with no history, e.g. with a new model
		void reset() noexcept { history_valid_ = false; }

		// The offset of the projection for the next frame, in the normalized
		// device coordinates, for the frame of the given size; zero while
		// disabled. Moves on to the next offset of the sequence with each
		// call, so call it once a frame.
		glm::vec2 next_jitter(Uint32 width, Uint32 height) noexcept;
		// the camera of this frame, without the jitter, and the jitter given
		// to it; once a frame, before record_passes()
		void set_camera(glm::mat4 const& clip_from_world, glm::vec2 jitter) noexcept;

		// The history, as this frame left it, for the passes after this one;
		// null before it ran in a frame, while disabled, and in a frame with
		// nothing resolved.
		SDL_GPUTexture* resolved() const noexcept { return resolved_; }

		void prepare(SDL_GPUCommandBuffer*) override { resolved_ = nullptr; }
		void record(SDL_GPUCommandBuffer*, SDL_GPURenderPass*) override {}
		void record_passes(SDL_GPUCommandBuffer* commands) override;
		pass_target draws_into() const noexcept override { return pass_target::own; }

	private:
		// the two histories, of the size of the frame
		void make_histories(Uint32 width, Uint32 height);

		renderer const* renderer_;
		graphics_pipeline_ptr pipeline_;
		sampler_ptr nearest_;
		sampler_ptr linear_;
		// the one written this frame, then the one read the next frame
		std::array<texture_ptr, 2> histories_{};
		Uint32 width_{};
		Uint32 height_{};
		unsigned written_{0};
		bool history_valid_{false};
		bool enabled_{false};
		unsigned frame_{0};
		glm::mat4 clip_from_world_{1.0f};
		glm::mat4 previous_clip_from_world_{1.0f};
		glm::vec2 jitter_{};
		SDL_GPUTexture* resolved_{};
	};
	// GCOV_EXCL_STOP
}  // namespace pyxel::sdl3::gpu
