// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>
#include <pyxel/sdl3/gpu/resource.hpp>
#include <pyxel/sdl3/gpu/scene_pass.hpp>
#include <scene_shaders.hpp>
#include <span>
#include <stdexcept>
#include <utility>
#include <vector>

#include "draw_order.hpp"
#include "packed_model.hpp"
#include "scene_uniforms.hpp"

namespace pyxel::sdl3::gpu {
	namespace {
		shader_ptr create_shader(SDL_GPUDevice* device,
		                         compiled_shader const& shader,
		                         SDL_GPUShaderStage stage,
		                         Uint32 uniform_buffers) {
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

			shader_ptr result{device, SDL_CreateGPUShader(device, &info)};
			if (!result) throw_error("SDL_CreateGPUShader");
			return result;
		}

		enum class blending { opaque, transparent };

		// Both write the color only: the alpha of the swapchain stays at the
		// 1 it was cleared to, and the window stays opaque. The transparent
		// pipeline blends the color over what is drawn already, with the
		// alpha of the material, and tests the depth without writing it, so
		// the semi-transparent meshes do not hide each other.
		graphics_pipeline_ptr create_pipeline(renderer const& target,
		                                      SDL_GPUShader* vertex,
		                                      SDL_GPUShader* fragment,
		                                      blending mode) {
			auto* const device = target.device();

			SDL_GPUVertexBufferDescription buffer{};
			buffer.slot = 0;
			buffer.pitch = sizeof(scene::vertex);
			buffer.input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;

			// the locations of vertex_input in scene.hlsli
			SDL_GPUVertexAttribute attributes[2]{};
			attributes[0].location = 0;
			attributes[0].buffer_slot = 0;
			attributes[0].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3;
			attributes[0].offset = offsetof(scene::vertex, position);
			attributes[1].location = 1;
			attributes[1].buffer_slot = 0;
			attributes[1].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3;
			attributes[1].offset = offsetof(scene::vertex, normal);

			auto const transparent = mode == blending::transparent;

			SDL_GPUColorTargetDescription color{};
			color.format = target.swapchain_format();
			color.blend_state.enable_color_write_mask = true;
			color.blend_state.color_write_mask =
			    SDL_GPU_COLORCOMPONENT_R | SDL_GPU_COLORCOMPONENT_G | SDL_GPU_COLORCOMPONENT_B;
			if (transparent) {
				color.blend_state.enable_blend = true;
				color.blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
				color.blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
				color.blend_state.color_blend_op = SDL_GPU_BLENDOP_ADD;
				// masked out above, but still has to be valid
				color.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ZERO;
				color.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
				color.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
			}

			SDL_GPUGraphicsPipelineCreateInfo info{};
			info.vertex_shader = vertex;
			info.fragment_shader = fragment;
			info.vertex_input_state.vertex_buffer_descriptions = &buffer;
			info.vertex_input_state.num_vertex_buffers = 1;
			info.vertex_input_state.vertex_attributes = attributes;
			info.vertex_input_state.num_vertex_attributes = 2;
			info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
			info.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
			info.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_BACK;
			info.rasterizer_state.front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;
			// the depth buffer is cleared to 1, the far plane of a ZO projection
			info.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS;
			info.depth_stencil_state.enable_depth_test = true;
			info.depth_stencil_state.enable_depth_write = !transparent;
			info.target_info.color_target_descriptions = &color;
			info.target_info.num_color_targets = 1;
			info.target_info.depth_stencil_format = target.depth_format();
			info.target_info.has_depth_stencil_target = true;

			graphics_pipeline_ptr result{device, SDL_CreateGPUGraphicsPipeline(device, &info)};
			if (!result) throw_error("SDL_CreateGPUGraphicsPipeline");
			return result;
		}

		struct pipelines {
			graphics_pipeline_ptr opaque;
			graphics_pipeline_ptr transparent;
		};

		pipelines create_pipelines(renderer const& target) {
			auto* const device = target.device();
			// slots: draw_uniforms; material_uniforms and light_uniforms
			auto const vertex = create_shader(device, shaders::scene_vert, SDL_GPU_SHADERSTAGE_VERTEX, 1);
			auto const fragment = create_shader(device, shaders::scene_frag, SDL_GPU_SHADERSTAGE_FRAGMENT, 2);
			// the pipelines keep what they need; the shaders go
			return {
			    .opaque = create_pipeline(target, vertex.get(), fragment.get(), blending::opaque),
			    .transparent = create_pipeline(target, vertex.get(), fragment.get(), blending::transparent),
			};
		}

		buffer_ptr create_buffer(SDL_GPUDevice* device, SDL_GPUBufferUsageFlags usage, Uint32 size) {
			SDL_GPUBufferCreateInfo info{};
			info.usage = usage;
			info.size = size;
			buffer_ptr result{device, SDL_CreateGPUBuffer(device, &info)};
			if (!result) throw_error("SDL_CreateGPUBuffer");
			return result;
		}

		template <typename Item>
		Uint32 size_of(std::vector<Item> const& items) noexcept {
			// pack() made sure it fits
			return static_cast<Uint32>(items.size() * sizeof(Item));
		}
	}  // namespace

	struct scene_pass::state {
		SDL_GPUDevice* device;
		pipelines pipeline;
		buffer_ptr vertices{};
		buffer_ptr indices{};
		std::vector<mesh_range> meshes{};
		// the model set since the last frame, not uploaded yet
		std::optional<packed_model> pending{};
		std::vector<draw_item> draws{};
		glm::mat4 clip_from_world{1.0f};
		glm::vec3 eye{};
		lighting light{};

		void upload(SDL_GPUCommandBuffer* commands, packed_model const& model);
		// the draws of `items`, which order_draws() checked, with one
		// of the pipelines
		void draw(SDL_GPUCommandBuffer* commands,
		          SDL_GPURenderPass* target,
		          SDL_GPUGraphicsPipeline* with,
		          std::span<size_t const> items) const;
	};

	scene_pass::scene_pass(renderer const& target)
	    : state_{std::make_unique<state>(target.device(), create_pipelines(target))} {}

	scene_pass::~scene_pass() = default;

	void scene_pass::set_model(gfx::loaded_model const& model) {
		state_->pending = pack(model);
		state_->draws.clear();
	}

	void scene_pass::set_draws(std::vector<draw_item> draws) { state_->draws = std::move(draws); }

	void scene_pass::set_camera(glm::mat4 const& clip_from_world, glm::vec3 const& eye) noexcept {
		state_->clip_from_world = clip_from_world;
		state_->eye = eye;
	}

	void scene_pass::set_lighting(lighting const& light) noexcept { state_->light = light; }

	void scene_pass::prepare(SDL_GPUCommandBuffer* commands) {
		if (!state_->pending) return;
		auto const model = std::move(*state_->pending);
		state_->pending.reset();
		state_->upload(commands, model);
	}

	void scene_pass::state::upload(SDL_GPUCommandBuffer* commands, packed_model const& model) {
		// the old buffers are released once the GPU is done with them
		vertices.reset();
		indices.reset();
		meshes = model.meshes;
		if (model.vertices.empty() || model.indices.empty()) return;

		auto const vertex_bytes = size_of(model.vertices);
		auto const index_bytes = size_of(model.indices);
		if (vertex_bytes > UINT32_MAX - index_bytes) throw std::length_error{"the model is too big for the scene pass"};

		auto next_vertices = create_buffer(device, SDL_GPU_BUFFERUSAGE_VERTEX, vertex_bytes);
		auto next_indices = create_buffer(device, SDL_GPU_BUFFERUSAGE_INDEX, index_bytes);

		SDL_GPUTransferBufferCreateInfo transfer_info{};
		transfer_info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
		transfer_info.size = vertex_bytes + index_bytes;
		// released once the copy below is done
		transfer_buffer_ptr transfer{device, SDL_CreateGPUTransferBuffer(device, &transfer_info)};
		if (!transfer) throw_error("SDL_CreateGPUTransferBuffer");

		auto* const mapped = static_cast<std::byte*>(SDL_MapGPUTransferBuffer(device, transfer.get(), false));
		if (!mapped) throw_error("SDL_MapGPUTransferBuffer");
		std::memcpy(mapped, model.vertices.data(), vertex_bytes);
		std::memcpy(mapped + vertex_bytes, model.indices.data(), index_bytes);
		SDL_UnmapGPUTransferBuffer(device, transfer.get());

		SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(commands);
		if (!copy) throw_error("SDL_BeginGPUCopyPass");

		SDL_GPUTransferBufferLocation source{};
		source.transfer_buffer = transfer.get();
		SDL_GPUBufferRegion destination{};
		destination.buffer = next_vertices.get();
		destination.size = vertex_bytes;
		SDL_UploadToGPUBuffer(copy, &source, &destination, false);

		source.offset = vertex_bytes;
		destination.buffer = next_indices.get();
		destination.size = index_bytes;
		SDL_UploadToGPUBuffer(copy, &source, &destination, false);

		SDL_EndGPUCopyPass(copy);

		vertices = std::move(next_vertices);
		indices = std::move(next_indices);
	}

	void scene_pass::record(SDL_GPUCommandBuffer* commands, SDL_GPURenderPass* target) {
		auto const& current = *state_;
		if (!current.vertices || !current.indices || current.draws.empty()) return;

		auto const order = order_draws(current.draws, current.meshes, current.clip_from_world);

		scene::light_uniforms const light{
		    .towards_sun = current.light.towards_sun,
		    .exposure = current.light.exposure,
		    .sun_illuminance = current.light.sun_illuminance,
		    .tone_map = static_cast<std::uint32_t>(current.light.tone),
		    .ambient_illuminance = current.light.ambient_illuminance,
		    .camera_position = current.eye,
		};
		SDL_PushGPUFragmentUniformData(commands, scene::light_slot, &light, sizeof(light));

		// the opaque meshes first, filling the depth buffer, then the
		// semi-transparent ones over them
		current.draw(commands, target, current.pipeline.opaque.get(), order.opaque);
		current.draw(commands, target, current.pipeline.transparent.get(), order.transparent);
	}

	void scene_pass::state::draw(SDL_GPUCommandBuffer* commands,
	                             SDL_GPURenderPass* target,
	                             SDL_GPUGraphicsPipeline* with,
	                             std::span<size_t const> items) const {
		if (items.empty()) return;

		SDL_BindGPUGraphicsPipeline(target, with);

		SDL_GPUBufferBinding vertex_binding{};
		vertex_binding.buffer = vertices.get();
		SDL_BindGPUVertexBuffers(target, 0, &vertex_binding, 1);

		SDL_GPUBufferBinding index_binding{};
		index_binding.buffer = indices.get();
		SDL_BindGPUIndexBuffer(target, &index_binding, SDL_GPU_INDEXELEMENTSIZE_32BIT);

		for (auto const index : items) {
			auto const& draw = draws[index];
			auto const& mesh = meshes[draw.mesh];

			scene::draw_uniforms const uniforms{
			    .clip_from_model = clip_from_world * draw.world_from_model,
			    .normal_from_model = draw.normal_from_model,
			    .world_from_model = draw.world_from_model,
			};
			SDL_PushGPUVertexUniformData(commands, scene::draw_slot, &uniforms, sizeof(uniforms));

			scene::material_uniforms const material{
			    .base_color = mesh.base_color,
			    .metallic = mesh.metallic,
			    .roughness = mesh.roughness,
			};
			SDL_PushGPUFragmentUniformData(commands, scene::material_slot, &material, sizeof(material));

			SDL_DrawGPUIndexedPrimitives(target, mesh.index_count, 1, mesh.first_index, mesh.vertex_offset, 0);
		}
	}
}  // namespace pyxel::sdl3::gpu
