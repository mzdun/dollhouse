// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include "highlight_pass.hpp"

#include <algorithm>
#include <cstddef>
#include <scene_shaders.hpp>
#include <utility>

#include "highlight_uniforms.hpp"
#include "scene_uniforms.hpp"
#include "shader.hpp"

namespace pyxel::sdl3::gpu {
	// GCOV_EXCL_START -- nothing in here runs without an SDL_GPUDevice, and the
	// tests have none: the CI runners have no GPU to make one with
	namespace {
		// one channel is enough, if the device can draw into it
		SDL_GPUTextureFormat best_mask_format(SDL_GPUDevice* device) {
			constexpr auto usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
			if (SDL_GPUTextureSupportsFormat(device, SDL_GPU_TEXTUREFORMAT_R8_UNORM, SDL_GPU_TEXTURETYPE_2D, usage))
				return SDL_GPU_TEXTUREFORMAT_R8_UNORM;
			return SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
		}

		// the positions of the vertices of the scene, both faces, no depth
		graphics_pipeline_ptr create_mask_pipeline(SDL_GPUDevice* device, SDL_GPUTextureFormat format) {
			auto const vertex = create_shader(device, shaders::mask_vert, SDL_GPU_SHADERSTAGE_VERTEX,
			                                  highlight::mask_vertex_uniforms, 0);
			auto const fragment = create_shader(device, shaders::mask_frag, SDL_GPU_SHADERSTAGE_FRAGMENT, 0, 0);

			SDL_GPUVertexBufferDescription buffer{};
			buffer.slot = 0;
			buffer.pitch = sizeof(scene::vertex);
			buffer.input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;

			SDL_GPUVertexAttribute position{};
			position.location = 0;
			position.buffer_slot = 0;
			position.format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3;
			position.offset = offsetof(scene::vertex, position);

			SDL_GPUColorTargetDescription color{};
			color.format = format;

			SDL_GPUGraphicsPipelineCreateInfo info{};
			info.vertex_shader = vertex.get();
			info.fragment_shader = fragment.get();
			info.vertex_input_state.vertex_buffer_descriptions = &buffer;
			info.vertex_input_state.num_vertex_buffers = 1;
			info.vertex_input_state.vertex_attributes = &position;
			info.vertex_input_state.num_vertex_attributes = 1;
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

		graphics_pipeline_ptr create_outline_pipeline(SDL_GPUDevice* device, SDL_GPUTextureFormat format) {
			return create_fullscreen_pipeline(device, format, shaders::outline_frag,
			                                  highlight::outline_fragment_uniforms,
			                                  highlight::outline_fragment_samplers, true);
		}
	}  // namespace

	highlight_pass::highlight_pass(renderer const& target)
	    : renderer_{&target}
	    , mask_format_{best_mask_format(target.device())}
	    , mask_pipeline_{create_mask_pipeline(target.device(), mask_format_)}
	    , format_{target.swapchain_format()}
	    , outline_pipeline_{create_outline_pipeline(target.device(), format_)}
	    , sampler_{create_screen_sampler(target.device(), SDL_GPU_FILTER_NEAREST)} {}

	highlight_pass::~highlight_pass() = default;

	SDL_GPUTexture* highlight_pass::mask_for(Uint32 width, Uint32 height) {
		if (mask_ && mask_width_ == width && mask_height_ == height) return mask_.get();

		SDL_GPUTextureCreateInfo info{};
		info.type = SDL_GPU_TEXTURETYPE_2D;
		info.format = mask_format_;
		info.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
		info.width = width;
		info.height = height;
		info.layer_count_or_depth = 1;
		info.num_levels = 1;

		auto* const device = renderer_->device();
		// the old one is released once the GPU is done with it
		mask_ = texture_ptr{device, SDL_CreateGPUTexture(device, &info)};
		if (!mask_) throw_error("SDL_CreateGPUTexture");
		mask_width_ = width;
		mask_height_ = height;
		return mask_.get();
	}

	void highlight_pass::draw_mask(SDL_GPUCommandBuffer* commands,
	                               std::span<model_buffers const> models,
	                               glm::mat4 const& clip_from_world) {
		masked_ = false;
		auto const width = renderer_->frame_width();
		auto const height = renderer_->frame_height();
		auto const drawn = [models](draw_item const& draw) -> model_buffers const* {
			if (draw.model >= models.size()) return nullptr;
			auto const& model = models[draw.model];
			if (!model.vertices || !model.indices || draw.mesh >= model.meshes.size()) return nullptr;
			return &model;
		};
		if (width == 0 || height == 0 || std::ranges::none_of(draws_, drawn)) return;

		SDL_GPUColorTargetInfo color{};
		color.texture = mask_for(width, height);
		color.clear_color = {0.0f, 0.0f, 0.0f, 0.0f};
		color.load_op = SDL_GPU_LOADOP_CLEAR;
		color.store_op = SDL_GPU_STOREOP_STORE;
		// a frame still in flight may read the mask of the last one
		color.cycle = true;

		SDL_GPURenderPass* target = SDL_BeginGPURenderPass(commands, &color, 1, nullptr);
		if (!target) throw_error("SDL_BeginGPURenderPass");

		SDL_BindGPUGraphicsPipeline(target, mask_pipeline_.get());
		// bound again only when a draw is in another model
		model_buffers const* bound = nullptr;
		for (auto const& draw : draws_) {
			auto const* model = drawn(draw);
			if (!model) continue;
			if (model != bound) {
				bound = model;
				SDL_GPUBufferBinding vertex_binding{};
				vertex_binding.buffer = model->vertices;
				SDL_BindGPUVertexBuffers(target, 0, &vertex_binding, 1);
				SDL_GPUBufferBinding index_binding{};
				index_binding.buffer = model->indices;
				SDL_BindGPUIndexBuffer(target, &index_binding, SDL_GPU_INDEXELEMENTSIZE_32BIT);
			}
			auto const& mesh = model->meshes[draw.mesh];
			highlight::mask_uniforms const uniforms{.clip_from_model = clip_from_world * draw.world_from_model};
			SDL_PushGPUVertexUniformData(commands, highlight::uniforms_slot, &uniforms, sizeof(uniforms));
			SDL_DrawGPUIndexedPrimitives(target, mesh.index_count, 1, mesh.first_index, mesh.vertex_offset, 0);
			masked_ = true;
		}

		SDL_EndGPURenderPass(target);
	}

	void highlight_pass::prepare(SDL_GPUCommandBuffer*) {
		auto const format = renderer_->swapchain_format();
		if (format == format_) return;
		// the old one is released once the GPU is done with it
		outline_pipeline_ = create_outline_pipeline(renderer_->device(), format);
		format_ = format;
	}

	void highlight_pass::record(SDL_GPUCommandBuffer* commands, SDL_GPURenderPass* target) {
		if (!masked_ || !mask_ || color_.a <= 0.0f || width_ <= 0.0f) return;

		highlight::outline_uniforms const uniforms{
		    .color = color_,
		    .output_mode = static_cast<std::uint32_t>(renderer_->current_output()),
		    .paper_white = renderer_->levels().paper_white,
		    .width = std::min(width_, 8.0f),
		};
		SDL_PushGPUFragmentUniformData(commands, highlight::uniforms_slot, &uniforms, sizeof(uniforms));

		SDL_BindGPUGraphicsPipeline(target, outline_pipeline_.get());
		SDL_GPUTextureSamplerBinding const binding{.texture = mask_.get(), .sampler = sampler_.get()};
		SDL_BindGPUFragmentSamplers(target, 0, &binding, 1);
		SDL_DrawGPUPrimitives(target, 3, 1, 0, 0);
	}
	// GCOV_EXCL_STOP
}  // namespace pyxel::sdl3::gpu
