// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <pyxel/math/glm.hpp>
#include <pyxel/scene.hpp>
#include <pyxel/sdl3/gpu/renderer.hpp>
#include <pyxel/sdl3/gpu/resource.hpp>
#include <span>
#include <utility>
#include <vector>

#include "packed_model.hpp"

namespace pyxel::sdl3::gpu {
	// The buffers of one model of the scene pass, with its meshes; empty
	// buffers for an id with no model.
	struct model_buffers {
		SDL_GPUBuffer* vertices{};
		SDL_GPUBuffer* indices{};
		std::span<mesh_range const> meshes{};
	};

	// GCOV_EXCL_START -- nothing in here runs without an SDL_GPUDevice, and the
	// tests have none: the CI runners have no GPU to make one with
	// The outline of some meshes of the scene, over the screen. The meshes
	// are drawn into a mask of their own, the size of the frame, in
	// prepare() of the scene pass, which has the buffers of the model (see
	// draw_mask()); record() then blends a band around the mask over the
	// screen. The meshes are drawn whole, with no depth test, so the
	// outline goes around the parts other meshes hide, too. Add it after
	// the passes bringing the scene to the screen, before the UI. Create
	// it after the renderer and destroy it before, with the GPU idle.
	class highlight_pass : public pass {
	public:
		explicit highlight_pass(renderer const& target);  // throws
		~highlight_pass() override;

		highlight_pass(highlight_pass const&) = delete;
		highlight_pass& operator=(highlight_pass const&) = delete;

		// the meshes to outline, as the scene pass takes them; none draws
		// nothing
		void set_draws(std::vector<draw_item> draws) { draws_ = std::move(draws); }
		// sRGB, with straight alpha, as the UI has its colors; the width in
		// pixels of the frame, up to 8
		void set_style(glm::vec4 const& color, float width) noexcept {
			color_ = color;
			width_ = width;
		}

		// Draws the mask of the frame, with the camera with no jitter, so the
		// outline stays still under TAA. Called from the prepare() of the
		// scene pass, outside of any other pass, with its models by their
		// ids; with no draws, or none in the models, the frame has no
		// outline.
		void draw_mask(SDL_GPUCommandBuffer* commands,
		               std::span<model_buffers const> models,
		               glm::mat4 const& clip_from_world);

		// makes the outline pipeline again, when the swapchain format changes
		void prepare(SDL_GPUCommandBuffer* commands) override;
		void record(SDL_GPUCommandBuffer* commands, SDL_GPURenderPass* target) override;

	private:
		// a mask the size of the frame, made again when the size changes
		SDL_GPUTexture* mask_for(Uint32 width, Uint32 height);

		renderer const* renderer_;
		SDL_GPUTextureFormat mask_format_;
		graphics_pipeline_ptr mask_pipeline_;
		SDL_GPUTextureFormat format_;
		graphics_pipeline_ptr outline_pipeline_;
		sampler_ptr sampler_;
		texture_ptr mask_{};
		Uint32 mask_width_{};
		Uint32 mask_height_{};
		// the mask has the meshes of this frame
		bool masked_{false};
		std::vector<draw_item> draws_{};
		glm::vec4 color_{1.0f};
		float width_{2.0f};
	};
	// GCOV_EXCL_STOP
}  // namespace pyxel::sdl3::gpu
