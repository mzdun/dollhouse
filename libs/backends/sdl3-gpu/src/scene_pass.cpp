// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <memory>
#include <numbers>
#include <optional>
#include <pyxel/math/glm_ext.hpp>
#include <pyxel/sdl3/gpu/resource.hpp>
#include <pyxel/sdl3/gpu/scene_pass.hpp>
#include <scene_shaders.hpp>
#include <span>
#include <stdexcept>
#include <utility>
#include <vector>

#include "draw_order.hpp"
#include "highlight_pass.hpp"
#include "ltc_tables.hpp"
#include "packed_model.hpp"
#include "scene_uniforms.hpp"
#include "shader.hpp"

namespace pyxel::sdl3::gpu {
	// GCOV_EXCL_START -- nothing in here runs without an SDL_GPUDevice, and the
	// tests have none: the CI runners have no GPU to make one with
	namespace {
		enum class blending { opaque, transparent };

		// Both draw into the scene target, whose alpha is how much of the
		// background still shows through (see pass_target::scene). The
		// opaque pipeline writes the luminance as it is, and hides the
		// background. The transparent one blends the luminance over what is
		// drawn already, with the alpha of the material, leaving 1 - alpha of
		// what showed through before, and tests the depth without writing it,
		// so the semi-transparent meshes do not hide each other.
		// With `mirrored`, for the meshes a mirroring matrix turns inside
		// out, the clockwise triangles face the camera.
		graphics_pipeline_ptr create_pipeline(renderer const& target,
		                                      SDL_GPUShader* vertex,
		                                      SDL_GPUShader* fragment,
		                                      blending mode,
		                                      bool mirrored) {
			auto* const device = target.device();

			SDL_GPUVertexBufferDescription buffer{};
			buffer.slot = 0;
			buffer.pitch = sizeof(scene::vertex);
			buffer.input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;

			// the locations of vertex_input in scene.hlsli
			SDL_GPUVertexAttribute attributes[5]{};
			auto const attribute = [&attributes](Uint32 location, SDL_GPUVertexElementFormat format, Uint32 offset) {
				attributes[location].location = location;
				attributes[location].buffer_slot = 0;
				attributes[location].format = format;
				attributes[location].offset = offset;
			};
			attribute(0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, offsetof(scene::vertex, position));
			attribute(1, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, offsetof(scene::vertex, normal));
			attribute(2, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, offsetof(scene::vertex, uv0));
			attribute(3, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, offsetof(scene::vertex, uv1));
			attribute(4, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, offsetof(scene::vertex, tangent));

			auto const transparent = mode == blending::transparent;

			SDL_GPUColorTargetDescription color{};
			color.format = target.scene_format();
			color.blend_state.enable_blend = true;
			color.blend_state.src_color_blendfactor =
			    transparent ? SDL_GPU_BLENDFACTOR_SRC_ALPHA : SDL_GPU_BLENDFACTOR_ONE;
			color.blend_state.dst_color_blendfactor =
			    transparent ? SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA : SDL_GPU_BLENDFACTOR_ZERO;
			color.blend_state.color_blend_op = SDL_GPU_BLENDOP_ADD;
			// the background showing through: none behind an opaque mesh,
			// 1 - alpha of it behind a semi-transparent one
			color.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ZERO;
			color.blend_state.dst_alpha_blendfactor =
			    transparent ? SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA : SDL_GPU_BLENDFACTOR_ZERO;
			color.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;

			SDL_GPUGraphicsPipelineCreateInfo info{};
			info.vertex_shader = vertex;
			info.fragment_shader = fragment;
			info.vertex_input_state.vertex_buffer_descriptions = &buffer;
			info.vertex_input_state.num_vertex_buffers = 1;
			info.vertex_input_state.vertex_attributes = attributes;
			info.vertex_input_state.num_vertex_attributes = static_cast<Uint32>(std::size(attributes));
			info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
			info.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
			info.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_BACK;
			info.rasterizer_state.front_face =
			    mirrored ? SDL_GPU_FRONTFACE_CLOCKWISE : SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;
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

		// The sky behind the meshes, drawn first over the whole scene target;
		// it writes an alpha of 0, so none of the clear color shows through
		// (see pass_target::scene), and leaves the depth alone.
		graphics_pipeline_ptr create_sky_pipeline(renderer const& target) {
			auto* const device = target.device();
			auto const vertex = create_shader(device, shaders::sky_vert, SDL_GPU_SHADERSTAGE_VERTEX, 0, 0);
			// slot: background_uniforms; sampler: the sky
			auto const fragment = create_shader(device, shaders::sky_frag, SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 1);

			SDL_GPUColorTargetDescription color{};
			color.format = target.scene_format();

			SDL_GPUGraphicsPipelineCreateInfo info{};
			info.vertex_shader = vertex.get();
			info.fragment_shader = fragment.get();
			info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
			info.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
			info.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
			info.target_info.color_target_descriptions = &color;
			info.target_info.num_color_targets = 1;
			info.target_info.depth_stencil_format = target.depth_format();
			info.target_info.has_depth_stencil_target = true;

			graphics_pipeline_ptr result{device, SDL_CreateGPUGraphicsPipeline(device, &info)};
			if (!result) throw_error("SDL_CreateGPUGraphicsPipeline");
			return result;
		}

		// the scene pipelines, for the meshes as they are, and turned inside
		// out by a mirroring matrix (see mirrored())
		struct scene_pipelines {
			graphics_pipeline_ptr as_is;
			graphics_pipeline_ptr mirrored;
		};

		struct pipelines {
			scene_pipelines opaque;
			scene_pipelines transparent;
			graphics_pipeline_ptr sky;
		};

		pipelines create_pipelines(renderer const& target) {
			auto* const device = target.device();
			// slots: draw_uniforms; material_uniforms and light_uniforms
			auto const vertex = create_shader(device, shaders::scene_vert, SDL_GPU_SHADERSTAGE_VERTEX, 1, 0);
			auto const fragment = create_shader(device, shaders::scene_frag, SDL_GPU_SHADERSTAGE_FRAGMENT,
			                                    scene::fragment_uniforms, scene::fragment_samplers);
			// the pipelines keep what they need; the shaders go
			return {
			    .opaque = {create_pipeline(target, vertex.get(), fragment.get(), blending::opaque, false),
			               create_pipeline(target, vertex.get(), fragment.get(), blending::opaque, true)},
			    .transparent = {create_pipeline(target, vertex.get(), fragment.get(), blending::transparent, false),
			                    create_pipeline(target, vertex.get(), fragment.get(), blending::transparent, true)},
			    .sky = create_sky_pipeline(target),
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

		using gfx::loaded_model;

		bool has_pixels(loaded_model::image const& image) noexcept {
			return image.width > 0 && image.height > 0 &&
			       image.pixels.size() == static_cast<size_t>(image.width) * image.height * 4;
		}

		// down to a single pixel
		Uint32 mip_levels(unsigned width, unsigned height) noexcept {
			Uint32 levels = 1;
			for (auto size = std::max(width, height); size > 1; size /= 2)
				++levels;
			return levels;
		}

		// What the color channels of an image are: the GPU decodes the sRGB
		// ones on reading.
		enum class color_space { srgb, linear };

		// A texture with mipmaps is a color target, too, as SDL draws them
		// from the image.
		texture_ptr create_texture(SDL_GPUDevice* device, loaded_model::image const& image, color_space space) {
			SDL_GPUTextureCreateInfo info{};
			info.type = SDL_GPU_TEXTURETYPE_2D;
			info.format = space == color_space::srgb ? SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM_SRGB
			                                         : SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
			info.width = image.width;
			info.height = image.height;
			info.layer_count_or_depth = 1;
			info.num_levels = mip_levels(image.width, image.height);
			info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
			if (info.num_levels > 1) info.usage |= SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;

			texture_ptr result{device, SDL_CreateGPUTexture(device, &info)};
			if (!result) throw_error("SDL_CreateGPUTexture");
			return result;
		}

		// where each image starts in the transfer buffer; D3D12 copies
		// textures from offsets of 512 bytes
		inline constexpr Uint64 texture_alignment = 512;

		// One texture per image in the color space, with its mipmaps; an
		// empty one for an image no texture reads in it (`wanted`, a flag
		// per image), and for an image with no pixels, or with fewer than its
		// size says.
		std::vector<texture_ptr> upload_images(SDL_GPUDevice* device,
		                                       SDL_GPUCommandBuffer* commands,
		                                       std::span<loaded_model::image const> images,
		                                       std::span<std::uint8_t const> wanted,
		                                       color_space space) {
			std::vector<texture_ptr> result{};
			result.reserve(images.size());
			std::vector<Uint32> offsets{};
			offsets.reserve(images.size());
			Uint64 size{};
			for (size_t index = 0; index < images.size(); ++index) {
				auto const& image = images[index];
				size = (size + texture_alignment - 1) / texture_alignment * texture_alignment;
				offsets.push_back(static_cast<Uint32>(size));
				if (index >= wanted.size() || !wanted[index] || !has_pixels(image)) {
					result.emplace_back();
					continue;
				}
				size += image.pixels.size();
				if (size > UINT32_MAX) throw std::length_error{"the images are too big for the scene pass"};
				result.push_back(create_texture(device, image, space));
			}
			if (size == 0) return result;

			SDL_GPUTransferBufferCreateInfo transfer_info{};
			transfer_info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
			transfer_info.size = static_cast<Uint32>(size);
			// released once the copy below is done
			transfer_buffer_ptr transfer{device, SDL_CreateGPUTransferBuffer(device, &transfer_info)};
			if (!transfer) throw_error("SDL_CreateGPUTransferBuffer");

			auto* const mapped = static_cast<std::byte*>(SDL_MapGPUTransferBuffer(device, transfer.get(), false));
			if (!mapped) throw_error("SDL_MapGPUTransferBuffer");
			for (size_t index = 0; index < images.size(); ++index) {
				if (!result[index]) continue;
				auto const& pixels = images[index].pixels;
				std::memcpy(mapped + offsets[index], pixels.data(), pixels.size());
			}
			SDL_UnmapGPUTransferBuffer(device, transfer.get());

			SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(commands);
			if (!copy) throw_error("SDL_BeginGPUCopyPass");
			for (size_t index = 0; index < images.size(); ++index) {
				if (!result[index]) continue;
				SDL_GPUTextureTransferInfo source{};
				source.transfer_buffer = transfer.get();
				source.offset = offsets[index];
				source.pixels_per_row = images[index].width;
				source.rows_per_layer = images[index].height;
				SDL_GPUTextureRegion destination{};
				destination.texture = result[index].get();
				destination.w = images[index].width;
				destination.h = images[index].height;
				destination.d = 1;
				SDL_UploadToGPUTexture(copy, &source, &destination, false);
			}
			SDL_EndGPUCopyPass(copy);

			// outside of any pass, after the copy
			for (size_t index = 0; index < images.size(); ++index) {
				if (result[index] && mip_levels(images[index].width, images[index].height) > 1)
					SDL_GenerateMipmapsForGPUTexture(commands, result[index].get());
			}
			return result;
		}

		// The tables of the area lights (see ltc_tables.hpp), as textures of
		// 16-bit floats, which every GPU filters: the matrix, then the
		// scale, in red and green.
		std::array<texture_ptr, 2> upload_ltc_tables(SDL_GPUDevice* device, SDL_GPUCommandBuffer* commands) {
			constexpr size_t texels = size_t{ltc::size} * ltc::size;
			constexpr size_t texture_bytes = texels * 4 * sizeof(std::uint16_t);
			static_assert(texture_bytes % texture_alignment == 0);

			std::vector<std::uint16_t> halves(2 * texels * 4);
			for (size_t texel = 0; texel < texels; ++texel) {
				for (size_t channel = 0; channel < 4; ++channel)
					halves[texel * 4 + channel] = glm::packHalf1x16(ltc::matrix[texel * 4 + channel]);
				halves[(texels + texel) * 4 + 0] = glm::packHalf1x16(ltc::scale[texel * 2 + 0]);
				halves[(texels + texel) * 4 + 1] = glm::packHalf1x16(ltc::scale[texel * 2 + 1]);
			}

			std::array<texture_ptr, 2> result{};
			for (auto& texture : result) {
				SDL_GPUTextureCreateInfo info{};
				info.type = SDL_GPU_TEXTURETYPE_2D;
				info.format = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
				info.width = ltc::size;
				info.height = ltc::size;
				info.layer_count_or_depth = 1;
				info.num_levels = 1;
				info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
				texture = texture_ptr{device, SDL_CreateGPUTexture(device, &info)};
				if (!texture) throw_error("SDL_CreateGPUTexture");
			}

			SDL_GPUTransferBufferCreateInfo transfer_info{};
			transfer_info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
			transfer_info.size = static_cast<Uint32>(2 * texture_bytes);
			// released once the copy below is done
			transfer_buffer_ptr transfer{device, SDL_CreateGPUTransferBuffer(device, &transfer_info)};
			if (!transfer) throw_error("SDL_CreateGPUTransferBuffer");
			auto* const mapped = SDL_MapGPUTransferBuffer(device, transfer.get(), false);
			if (!mapped) throw_error("SDL_MapGPUTransferBuffer");
			std::memcpy(mapped, halves.data(), 2 * texture_bytes);
			SDL_UnmapGPUTransferBuffer(device, transfer.get());

			SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(commands);
			if (!copy) throw_error("SDL_BeginGPUCopyPass");
			for (size_t index = 0; index < result.size(); ++index) {
				SDL_GPUTextureTransferInfo source{};
				source.transfer_buffer = transfer.get();
				source.offset = static_cast<Uint32>(index * texture_bytes);
				source.pixels_per_row = ltc::size;
				source.rows_per_layer = ltc::size;
				SDL_GPUTextureRegion destination{};
				destination.texture = result[index].get();
				destination.w = ltc::size;
				destination.h = ltc::size;
				destination.d = 1;
				SDL_UploadToGPUTexture(copy, &source, &destination, false);
			}
			SDL_EndGPUCopyPass(copy);
			return result;
		}

		// linear between the texels, clamped at the edges
		// One white texel on each face, as R11G11B10_UFLOAT: a 1 has the
		// exponent of 15 and no mantissa, in the 11 bits of red and green and
		// the 10 of blue.
		inline constexpr std::uint32_t white_texel = (15u << 6) | (15u << 6) << 11 | (15u << 5) << 22;
		alignas(4) constexpr std::array<std::uint32_t, sky_map::faces> white_faces{
		    white_texel, white_texel, white_texel, white_texel, white_texel, white_texel};

		// The sky of 1 everywhere, which makes the sky light the even
		// ambient light: its irradiance is π all around.
		sky_map white_sky() noexcept {
			sky_map result{.size = 1, .levels = 1};
			result.irradiance[0] = glm::vec3{std::numbers::pi_v<float> / 0.282095f};
			result.texels = std::as_bytes(std::span{white_faces});
			return result;
		}

		// R11G11B10_UFLOAT as R16G16B16A16_FLOAT, for a GPU unable to sample
		// the first one: both have the exponent of 5 bits with the same bias,
		// so only the mantissas move.
		std::vector<std::byte> widen_texels(std::span<std::byte const> packed) {
			std::vector<std::byte> result(packed.size() * 2);
			for (size_t offset = 0; offset < packed.size(); offset += 4) {
				std::uint32_t texel{};
				std::memcpy(&texel, packed.data() + offset, 4);
				std::array<std::uint16_t, 4> const halves{
				    static_cast<std::uint16_t>((texel & 0x7FFu) << 4),
				    static_cast<std::uint16_t>(((texel >> 11) & 0x7FFu) << 4),
				    static_cast<std::uint16_t>(((texel >> 22) & 0x3FFu) << 5), std::uint16_t{0x3C00},  // 1
				};
				std::memcpy(result.data() + offset * 2, halves.data(), sizeof(halves));
			}
			return result;
		}

		// The cube map of the sky, with all of its levels.
		texture_ptr upload_sky(SDL_GPUDevice* device, SDL_GPUCommandBuffer* commands, sky_map const& sky) {
			auto const packed = SDL_GPUTextureSupportsFormat(device, SDL_GPU_TEXTUREFORMAT_R11G11B10_UFLOAT,
			                                                 SDL_GPU_TEXTURETYPE_CUBE, SDL_GPU_TEXTUREUSAGE_SAMPLER);
			std::vector<std::byte> wide{};
			if (!packed) wide = widen_texels(sky.texels);

			SDL_GPUTextureCreateInfo info{};
			info.type = SDL_GPU_TEXTURETYPE_CUBE;
			info.format = packed ? SDL_GPU_TEXTUREFORMAT_R11G11B10_UFLOAT : SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
			info.width = sky.size;
			info.height = sky.size;
			info.layer_count_or_depth = sky_map::faces;
			info.num_levels = sky.levels;
			info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
			texture_ptr result{device, SDL_CreateGPUTexture(device, &info)};
			if (!result) throw_error("SDL_CreateGPUTexture");

			// every face from an offset D3D12 copies from
			struct face_copy {
				Uint32 level{};
				Uint32 face{};
				Uint32 offset{};
				std::span<std::byte const> bytes{};
			};
			std::vector<face_copy> faces{};
			Uint64 size{};
			for (unsigned level = 0; level < sky.levels; ++level) {
				for (unsigned face = 0; face < sky_map::faces; ++face) {
					auto bytes = sky.face(level, face);
					if (!packed) {
						auto const start = static_cast<size_t>(bytes.data() - sky.texels.data()) * 2;
						bytes = std::span<std::byte const>{wide}.subspan(start, bytes.size() * 2);
					}
					size = (size + texture_alignment - 1) / texture_alignment * texture_alignment;
					faces.push_back({level, face, static_cast<Uint32>(size), bytes});
					size += bytes.size();
				}
			}
			if (size > UINT32_MAX) throw std::length_error{"the sky is too big for the scene pass"};

			SDL_GPUTransferBufferCreateInfo transfer_info{};
			transfer_info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
			transfer_info.size = static_cast<Uint32>(size);
			// released once the copy below is done
			transfer_buffer_ptr transfer{device, SDL_CreateGPUTransferBuffer(device, &transfer_info)};
			if (!transfer) throw_error("SDL_CreateGPUTransferBuffer");
			auto* const mapped = static_cast<std::byte*>(SDL_MapGPUTransferBuffer(device, transfer.get(), false));
			if (!mapped) throw_error("SDL_MapGPUTransferBuffer");
			for (auto const& face : faces)
				std::memcpy(mapped + face.offset, face.bytes.data(), face.bytes.size());
			SDL_UnmapGPUTransferBuffer(device, transfer.get());

			SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(commands);
			if (!copy) throw_error("SDL_BeginGPUCopyPass");
			for (auto const& face : faces) {
				auto const side = sky.size >> face.level;
				SDL_GPUTextureTransferInfo source{};
				source.transfer_buffer = transfer.get();
				source.offset = face.offset;
				source.pixels_per_row = side;
				source.rows_per_layer = side;
				SDL_GPUTextureRegion destination{};
				destination.texture = result.get();
				destination.mip_level = face.level;
				destination.layer = face.face;
				destination.w = side;
				destination.h = side;
				destination.d = 1;
				SDL_UploadToGPUTexture(copy, &source, &destination, false);
			}
			SDL_EndGPUCopyPass(copy);
			return result;
		}

		// linear between the texels and between the levels, clamped at the
		// edges of the faces
		sampler_ptr create_sky_sampler(SDL_GPUDevice* device) {
			SDL_GPUSamplerCreateInfo info{};
			info.min_filter = SDL_GPU_FILTER_LINEAR;
			info.mag_filter = SDL_GPU_FILTER_LINEAR;
			info.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_LINEAR;
			info.address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
			info.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
			info.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
			info.min_lod = 0.0f;
			info.max_lod = 1000.0f;
			sampler_ptr result{device, SDL_CreateGPUSampler(device, &info)};
			if (!result) throw_error("SDL_CreateGPUSampler");
			return result;
		}

		sampler_ptr create_table_sampler(SDL_GPUDevice* device) {
			SDL_GPUSamplerCreateInfo info{};
			info.min_filter = SDL_GPU_FILTER_LINEAR;
			info.mag_filter = SDL_GPU_FILTER_LINEAR;
			info.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
			info.address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
			info.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
			info.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
			info.min_lod = 0.0f;
			info.max_lod = 0.0f;
			sampler_ptr result{device, SDL_CreateGPUSampler(device, &info)};
			if (!result) throw_error("SDL_CreateGPUSampler");
			return result;
		}

		SDL_GPUFilter to_filter(loaded_model::filter filter) noexcept {
			return filter == loaded_model::filter::nearest ? SDL_GPU_FILTER_NEAREST : SDL_GPU_FILTER_LINEAR;
		}

		SDL_GPUSamplerAddressMode to_address_mode(loaded_model::wrap wrap) noexcept {
			switch (wrap) {
				case loaded_model::wrap::clamp_to_edge:
					return SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
				case loaded_model::wrap::mirrored_repeat:
					return SDL_GPU_SAMPLERADDRESSMODE_MIRRORED_REPEAT;
				default:
					break;
			}
			return SDL_GPU_SAMPLERADDRESSMODE_REPEAT;
		}

		sampler_ptr create_sampler(SDL_GPUDevice* device, loaded_model::sampler const& settings, unsigned anisotropy) {
			SDL_GPUSamplerCreateInfo info{};
			// Direct3D 12 has one anisotropic filter for the minification,
			// the magnification and the mipmaps, all of them linear; a
			// texture asking for the nearest texels keeps them
			if (anisotropy > 1 && settings.min == loaded_model::filter::linear &&
			    settings.mag == loaded_model::filter::linear && settings.mip == loaded_model::filter::linear) {
				info.enable_anisotropy = true;
				info.max_anisotropy = static_cast<float>(anisotropy);
			}
			info.min_filter = to_filter(settings.min);
			info.mag_filter = to_filter(settings.mag);
			info.mipmap_mode = settings.mip == loaded_model::filter::nearest ? SDL_GPU_SAMPLERMIPMAPMODE_NEAREST
			                                                                 : SDL_GPU_SAMPLERMIPMAPMODE_LINEAR;
			info.address_mode_u = to_address_mode(settings.wrap_u);
			info.address_mode_v = to_address_mode(settings.wrap_v);
			info.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_REPEAT;
			// with no mipmaps, the image itself only; with them, every one
			// down to the last (VK_LOD_CLAMP_NONE of Vulkan)
			info.min_lod = 0.0f;
			info.max_lod = settings.mip ? 1000.0f : 0.0f;

			sampler_ptr result{device, SDL_CreateGPUSampler(device, &info)};
			if (!result) throw_error("SDL_CreateGPUSampler");
			return result;
		}

		// FXAA draws the display target, in the format of the swapchain, and
		// reads it back; TAA reads the depth buffer
		std::vector<pyxel::antialiasing> supported_antialiasing(renderer const& target) {
			std::vector<pyxel::antialiasing> result{pyxel::antialiasing::off};
			if (SDL_GPUTextureSupportsFormat(target.device(), target.swapchain_format(), SDL_GPU_TEXTURETYPE_2D,
			                                 SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER))
				result.push_back(pyxel::antialiasing::fxaa);
			if (target.depth_readable()) result.push_back(pyxel::antialiasing::taa);
			return result;
		}
	}  // namespace

	// one model of the scene pass, as it is uploaded
	struct uploaded_model {
		buffer_ptr vertices{};
		buffer_ptr indices{};
		std::vector<mesh_range> meshes{};
		// one per packed_model::images, in sRGB for the color textures and
		// linear for the others; empty for the images no texture reads so,
		// and for the ones which have no pixels
		std::vector<texture_ptr> srgb_images{};
		std::vector<texture_ptr> linear_images{};
		// one per mesh, in the order of scene::sampler_slot, up to the
		// tables of the area lights
		std::vector<std::array<SDL_GPUTextureSamplerBinding, scene::material_samplers>> bindings{};

		bool drawable() const noexcept { return vertices && indices; }
	};

	struct scene_pass::state {
		SDL_GPUDevice* device;
		pipelines pipeline;
		// by their ids; an empty one for an id with no model
		std::vector<uploaded_model> models{};
		// what a mesh with no texture reads; uploaded with the first model
		texture_ptr white{};
		// the tables of the area lights, in the order of
		// scene::sampler_slot, and how they are read; uploaded with the
		// first model, too
		std::array<texture_ptr, 2> ltc_tables{};
		sampler_ptr table_sampler{};
		// one for each sampling the textures have had, created as they come
		std::vector<std::pair<loaded_model::sampler, sampler_ptr>> samplers{};
		// what the samplers are made with (see set_anisotropy()), and what
		// they are to be made with, from the next frame on
		unsigned anisotropy{1};
		unsigned wanted_anisotropy{1};
		// the models set since the last frame, not uploaded yet, by their
		// ids, after dropping every model uploaded, if `drop_models`
		std::vector<std::pair<size_t, packed_model>> pending{};
		bool drop_models{false};
		std::vector<draw_item> draws{};
		glm::mat4 clip_from_world{1.0f};
		// with the jitter of the frame, if any; the meshes and the sky are
		// drawn with this one
		glm::mat4 frame_clip_from_world{1.0f};
		glm::vec3 eye{};
		lighting light{};
		scene::lights_uniforms lights{};
		// the sky set since the last frame, with its texels copied, or none
		// for the white one; uploaded with the first frame, too
		bool sky_pending{true};
		std::optional<sky_map> next_sky{};
		std::vector<std::byte> next_sky_texels{};
		// the sky uploaded, and how it is read
		texture_ptr sky{};
		sampler_ptr sky_sampler{};
		scene::sky_uniforms sky_light{};
		// see sky_map::median
		float sky_median{1.0f};
		// a sky was set, so it is drawn behind the meshes
		bool sky_background{false};
		// the outline over the screen, which draws its mask with the
		// buffers above; made with the scene pass
		std::unique_ptr<highlight_pass> highlight{};

		void upload_sky(SDL_GPUCommandBuffer* commands);
		void draw_sky(SDL_GPUCommandBuffer* commands, SDL_GPURenderPass* target) const;

		void upload(SDL_GPUCommandBuffer* commands, uploaded_model& into, packed_model const& model);
		void upload_textures(SDL_GPUCommandBuffer* commands, uploaded_model& into, packed_model const& model);
		// the textures and samplers of each mesh, from the images uploaded
		void bind_textures(uploaded_model& model);
		// the meshes of every model, by their ids, for order_draws()
		std::vector<std::span<mesh_range const>> meshes_of_models() const;
		// drops the samplers, made with another anisotropy, and binds the
		// textures again
		void apply_anisotropy();
		SDL_GPUSampler* sampler_for(loaded_model::sampler const& settings);
		// the texture of the mesh in the images uploaded, or white
		SDL_GPUTextureSamplerBinding binding_of(std::optional<loaded_model::texture> const& texture,
		                                        std::vector<texture_ptr> const& images);
		// the draws of `items`, which order_draws() checked, with one
		// pair of the pipelines, each draw with the one for its matrix
		void draw(SDL_GPUCommandBuffer* commands,
		          SDL_GPURenderPass* target,
		          scene_pipelines const& with,
		          std::span<size_t const> items) const;
	};

	scene_pass::scene_pass(renderer const& target)
	    : renderer_{&target}
	    , state_{std::make_unique<state>(target.device(), create_pipelines(target))}
	    , temporal_{target}
	    , tone_map_{target}
	    , antialias_{target}
	    , modes_{supported_antialiasing(target)} {
		tone_map_.set_source(&temporal_);
		state_->highlight = std::make_unique<highlight_pass>(target);
	}

	scene_pass::~scene_pass() = default;

	void scene_pass::set_antialiasing(pyxel::antialiasing mode) noexcept {
		if (std::ranges::find(modes_, mode) == modes_.end()) mode = pyxel::antialiasing::off;
		antialiasing_ = mode;
		temporal_.set_enabled(mode == pyxel::antialiasing::taa);
		antialias_.set_mode(mode);
		tone_map_.set_output(mode == pyxel::antialiasing::fxaa ? pass_target::display : pass_target::screen);
	}

	void scene_pass::set_anisotropy(unsigned max) noexcept {
		// the largest power of two up to `max`, in [1, 16]
		unsigned result = 1;
		while (result < 16 && result * 2 <= max)
			result *= 2;
		state_->wanted_anisotropy = result;
	}

	unsigned scene_pass::anisotropy() const noexcept { return state_->wanted_anisotropy; }

	void scene_pass::set_model(gfx::loaded_model const& model) {
		state_->pending.clear();
		state_->pending.emplace_back(0, pack(model));
		state_->drop_models = true;
		state_->draws.clear();
		state_->highlight->set_draws({});
		// the old model would linger in the history
		temporal_.reset();
	}

	void scene_pass::add_model(size_t id, gfx::loaded_model const& model) {
		auto& pending = state_->pending;
		std::erase_if(pending, [id](auto const& item) { return item.first == id; });
		pending.emplace_back(id, pack(model));
		state_->draws.clear();
		state_->highlight->set_draws({});
		// a model replaced would linger in the history; a new one only
		// shows up
		if (id < state_->models.size() && state_->models[id].drawable()) temporal_.reset();
	}

	void scene_pass::set_draws(std::vector<draw_item> draws) { state_->draws = std::move(draws); }

	void scene_pass::set_highlight(std::vector<draw_item> draws) { state_->highlight->set_draws(std::move(draws)); }

	void scene_pass::set_highlight_style(glm::vec4 const& color, float width) noexcept {
		state_->highlight->set_style(color, width);
	}

	pass& scene_pass::highlight() noexcept { return *state_->highlight; }

	void scene_pass::set_camera(glm::mat4 const& clip_from_world, glm::vec3 const& eye) noexcept {
		state_->clip_from_world = clip_from_world;
		state_->eye = eye;
	}

	void scene_pass::set_lighting(lighting const& light) noexcept {
		state_->light = light;
		tone_map_.set_tone_map(light.tone);
	}

	void scene_pass::set_lights(std::vector<punctual_light> const& lights) {
		auto& block = state_->lights;
		std::ranges::fill(block.lights, scene::punctual_light{});
		auto const count = std::min<size_t>(lights.size(), scene::max_lights);
		for (size_t index = 0; index < count; ++index) {
			auto const& light = lights[index];
			block.lights[index] = {
			    .position = light.position,
			    .range = light.range.value_or(0.0f),
			    .direction = light.direction,
			    .cone_scale = light.cone_scale,
			    .intensity = light.intensity,
			    .cone_offset = light.cone_offset,
			    .directional = light.directional ? 1u : 0u,
			};
		}
		block.count = static_cast<std::uint32_t>(count);
	}

	void scene_pass::set_area_lights(std::vector<area_light> const& lights) {
		auto& block = state_->lights;
		std::ranges::fill(block.area_lights, scene::area_light{});
		auto const count = std::min<size_t>(lights.size(), scene::max_area_lights);
		for (size_t index = 0; index < count; ++index) {
			auto const& light = lights[index];
			block.area_lights[index] = {
			    .center = light.center,
			    .range = light.range.value_or(0.0f),
			    .half_width = light.half_width,
			    .cos_half_spread = light.cos_half_spread,
			    .half_height = light.half_height,
			    .ellipse = light.ellipse ? 1u : 0u,
			    .direction = light.direction,
			    .radiance = light.radiance,
			};
		}
		block.area_count = static_cast<std::uint32_t>(count);
	}

	void scene_pass::set_sky(std::optional<sky_map> const& sky) {
		auto& current = *state_;
		current.sky_pending = true;
		current.next_sky = sky;
		current.next_sky_texels.clear();
		if (!sky) return;
		current.next_sky_texels.assign(sky->texels.begin(), sky->texels.end());
		current.next_sky->texels = current.next_sky_texels;
	}

	void scene_pass::prepare(SDL_GPUCommandBuffer* commands) {
		auto& current = *state_;
		auto const jitter = temporal_.next_jitter(renderer_->frame_width(), renderer_->frame_height());
		// moved in the clip space, by `jitter` times w, so by `jitter` on the
		// screen, after the division
		current.frame_clip_from_world =
		    glm::translate(glm::mat4{1.0f}, glm::vec3{jitter, 0.0f}) * current.clip_from_world;
		temporal_.set_camera(current.clip_from_world, jitter);

		if (state_->sky_pending) state_->upload_sky(commands);
		// before a model is uploaded, so its samplers are made once
		state_->apply_anisotropy();
		// the old buffers and textures are released once the GPU is done
		// with them
		if (current.drop_models) current.models.clear();
		current.drop_models = false;
		for (auto const& [id, model] : std::exchange(current.pending, {})) {
			if (id >= current.models.size()) current.models.resize(id + 1);
			current.models[id] = {};
			current.upload(commands, current.models[id], model);
		}

		// with the camera with no jitter, so the outline stays still
		std::vector<model_buffers> buffers{};
		buffers.reserve(current.models.size());
		for (auto const& model : current.models)
			buffers.push_back({model.vertices.get(), model.indices.get(), model.meshes});
		current.highlight->draw_mask(commands, buffers, current.clip_from_world);
	}

	void scene_pass::state::upload_sky(SDL_GPUCommandBuffer* commands) {
		auto const map = next_sky ? *next_sky : white_sky();
		// the old texture is released once the GPU is done with it
		sky = gpu::upload_sky(device, commands, map);
		if (!sky_sampler) sky_sampler = create_sky_sampler(device);
		for (unsigned index = 0; index < sky_map::harmonics; ++index)
			sky_light.irradiance[index] = glm::vec4{map.irradiance[index], 0.0f};
		sky_light.max_level = static_cast<float>(map.levels - 1);
		sky_median = map.median;
		sky_background = next_sky.has_value();

		sky_pending = false;
		next_sky.reset();
		next_sky_texels = {};
	}

	void scene_pass::state::draw_sky(SDL_GPUCommandBuffer* commands, SDL_GPURenderPass* target) const {
		scene::background_uniforms const uniforms{
		    .world_from_clip = glm::inverse(frame_clip_from_world),
		    .eye = eye,
		    .yaw_cos = std::cos(light.sky_yaw),
		    // the median as bright as a grey card of 18% facing the sun
		    .scale = light.sun_illuminance * (0.18f / std::numbers::pi_v<float> / sky_median *
		                                      std::exp2(light.background_stops) * light.exposure),
		    .yaw_sin = std::sin(light.sky_yaw),
		};
		SDL_PushGPUFragmentUniformData(commands, 0, &uniforms, sizeof(uniforms));
		SDL_BindGPUGraphicsPipeline(target, pipeline.sky.get());
		SDL_GPUTextureSamplerBinding const binding{.texture = sky.get(), .sampler = sky_sampler.get()};
		SDL_BindGPUFragmentSamplers(target, 0, &binding, 1);
		SDL_DrawGPUPrimitives(target, 3, 1, 0, 0);
	}

	void scene_pass::state::upload(SDL_GPUCommandBuffer* commands, uploaded_model& into, packed_model const& model) {
		into.meshes = model.meshes;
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

		into.vertices = std::move(next_vertices);
		into.indices = std::move(next_indices);

		upload_textures(commands, into, model);
	}

	void scene_pass::state::upload_textures(SDL_GPUCommandBuffer* commands,
	                                        uploaded_model& into,
	                                        packed_model const& model) {
		if (!white) {
			// white in sRGB is white in linear, too
			loaded_model::image const pixel{.width = 1, .height = 1, .pixels = {255, 255, 255, 255}};
			std::uint8_t const wanted[] = {1};
			white = std::move(upload_images(device, commands, {&pixel, 1}, wanted, color_space::srgb).front());
		}
		if (!ltc_tables[0]) {
			ltc_tables = upload_ltc_tables(device, commands);
			table_sampler = create_table_sampler(device);
		}

		// an image used both ways is uploaded twice; a vector<bool> has no
		// span to give, so the flags are bytes
		std::vector<std::uint8_t> srgb(model.images.size()), linear(model.images.size());
		auto const mark = [](std::vector<std::uint8_t>& flags, std::optional<loaded_model::texture> const& texture) {
			if (texture && texture->image < flags.size()) flags[texture->image] = 1;
		};
		for (auto const& mesh : into.meshes) {
			mark(srgb, mesh.base_color_texture);
			mark(linear, mesh.metallic_roughness_texture);
			mark(linear, mesh.occlusion_texture);
			mark(srgb, mesh.emissive_texture);
			mark(linear, mesh.normal_texture);
		}
		into.srgb_images = upload_images(device, commands, model.images, srgb, color_space::srgb);
		into.linear_images = upload_images(device, commands, model.images, linear, color_space::linear);
		bind_textures(into);
	}

	void scene_pass::state::bind_textures(uploaded_model& model) {
		model.bindings.clear();
		model.bindings.reserve(model.meshes.size());
		for (auto const& mesh : model.meshes) {
			model.bindings.push_back({
			    binding_of(mesh.base_color_texture, model.srgb_images),
			    binding_of(mesh.metallic_roughness_texture, model.linear_images),
			    binding_of(mesh.occlusion_texture, model.linear_images),
			    binding_of(mesh.emissive_texture, model.srgb_images),
			    binding_of(mesh.normal_texture, model.linear_images),
			});
		}
	}

	std::vector<std::span<mesh_range const>> scene_pass::state::meshes_of_models() const {
		std::vector<std::span<mesh_range const>> result{};
		result.reserve(models.size());
		for (auto const& model : models)
			result.emplace_back(model.drawable() ? std::span<mesh_range const>{model.meshes}
			                                     : std::span<mesh_range const>{});
		return result;
	}

	SDL_GPUTextureSamplerBinding scene_pass::state::binding_of(std::optional<loaded_model::texture> const& texture,
	                                                           std::vector<texture_ptr> const& images) {
		if (texture && texture->image < images.size() && images[texture->image])
			return {.texture = images[texture->image].get(), .sampler = sampler_for(texture->sampling)};
		return {.texture = white.get(), .sampler = sampler_for({})};
	}

	SDL_GPUSampler* scene_pass::state::sampler_for(loaded_model::sampler const& settings) {
		for (auto const& [known, sampler] : samplers) {
			if (known == settings) return sampler.get();
		}
		return samplers.emplace_back(settings, create_sampler(device, settings, anisotropy)).second.get();
	}

	void scene_pass::state::apply_anisotropy() {
		if (wanted_anisotropy == anisotropy) return;
		anisotropy = wanted_anisotropy;
		// the old ones are released once the GPU is done with them
		samplers.clear();
		// a model with no meshes uploaded has nothing to bind
		for (auto& model : models) {
			if (model.drawable()) bind_textures(model);
		}
	}

	void scene_pass::record(SDL_GPUCommandBuffer* commands, SDL_GPURenderPass* target) {
		auto const& current = *state_;
		if (current.sky_background && current.sky) current.draw_sky(commands, target);
		if (current.draws.empty()) return;

		auto const order = order_draws(current.draws, current.meshes_of_models(), current.clip_from_world);
		if (order.opaque.empty() && order.transparent.empty()) return;

		scene::light_uniforms const light{
		    .towards_sun = current.light.towards_sun,
		    .exposure = current.light.exposure,
		    .sun_illuminance = current.light.sun_illuminance,
		    .ambient_illuminance = current.light.ambient_illuminance,
		    .emissive_luminance = current.light.emissive_luminance,
		    .camera_position = current.eye,
		};
		SDL_PushGPUFragmentUniformData(commands, scene::light_slot, &light, sizeof(light));
		SDL_PushGPUFragmentUniformData(commands, scene::lights_slot, &current.lights, sizeof(current.lights));
		auto sky_light = current.sky_light;
		sky_light.yaw_cos = std::cos(current.light.sky_yaw);
		sky_light.yaw_sin = std::sin(current.light.sky_yaw);
		SDL_PushGPUFragmentUniformData(commands, scene::sky_slot, &sky_light, sizeof(sky_light));

		// the opaque meshes first, filling the depth buffer, then the
		// semi-transparent ones over them
		current.draw(commands, target, current.pipeline.opaque, order.opaque);
		current.draw(commands, target, current.pipeline.transparent, order.transparent);
	}

	void scene_pass::state::draw(SDL_GPUCommandBuffer* commands,
	                             SDL_GPURenderPass* target,
	                             scene_pipelines const& with,
	                             std::span<size_t const> items) const {
		if (items.empty()) return;

		// bound again only when a draw needs the other one
		SDL_GPUGraphicsPipeline* bound = with.as_is.get();
		SDL_BindGPUGraphicsPipeline(target, bound);

		// the tables of the area lights and the sky, the same for every draw
		std::array<SDL_GPUTextureSamplerBinding, scene::fragment_samplers - scene::material_samplers> const tables{{
		    {.texture = ltc_tables[0].get(), .sampler = table_sampler.get()},
		    {.texture = ltc_tables[1].get(), .sampler = table_sampler.get()},
		    {.texture = sky.get(), .sampler = sky_sampler.get()},
		}};
		SDL_BindGPUFragmentSamplers(target, scene::material_samplers, tables.data(),
		                            static_cast<Uint32>(tables.size()));

		// the buffers of a model, bound again only when a draw is in
		// another one; order_draws() checked the models and the meshes
		uploaded_model const* bound_model = nullptr;
		for (auto const index : items) {
			auto const& draw = draws[index];
			auto const& model = models[draw.model];
			auto const& mesh = model.meshes[draw.mesh];
			if (&model != bound_model) {
				bound_model = &model;
				SDL_GPUBufferBinding vertex_binding{};
				vertex_binding.buffer = model.vertices.get();
				SDL_BindGPUVertexBuffers(target, 0, &vertex_binding, 1);
				SDL_GPUBufferBinding index_binding{};
				index_binding.buffer = model.indices.get();
				SDL_BindGPUIndexBuffer(target, &index_binding, SDL_GPU_INDEXELEMENTSIZE_32BIT);
			}

			auto* const wanted = mirrored(draw.world_from_model) ? with.mirrored.get() : with.as_is.get();
			if (wanted != bound) {
				bound = wanted;
				SDL_BindGPUGraphicsPipeline(target, bound);
			}

			scene::draw_uniforms const uniforms{
			    .clip_from_model = frame_clip_from_world * draw.world_from_model,
			    .normal_from_model = draw.normal_from_model,
			    .world_from_model = draw.world_from_model,
			};
			SDL_PushGPUVertexUniformData(commands, scene::draw_slot, &uniforms, sizeof(uniforms));

			scene::material_uniforms const material{
			    .base_color = mesh.base_color,
			    .metallic = mesh.metallic,
			    .roughness = mesh.roughness,
			    .alpha_cutoff = mesh.alpha == gfx::loaded_model::alpha_mode::mask ? mesh.alpha_cutoff : 0.0f,
			    .occlusion_strength = mesh.occlusion_texture ? mesh.occlusion_strength : 0.0f,
			    .base_color_coords = coords_of(mesh.base_color_texture),
			    .metallic_roughness_coords = coords_of(mesh.metallic_roughness_texture),
			    .occlusion_coords = coords_of(mesh.occlusion_texture),
			    .emissive = mesh.emissive * draw.glow,
			    .normal_scale = mesh.normal_texture ? mesh.normal_scale : 0.0f,
			    .emissive_coords = coords_of(mesh.emissive_texture),
			    .normal_coords = coords_of(mesh.normal_texture),
			    .tile = mesh.tiles ? glm::vec4{mesh.tiles->size, mesh.tiles->offset} : glm::vec4{},
			    .grout = mesh.tiles ? glm::vec4{mesh.tiles->grout_color, mesh.tiles->grout_width} : glm::vec4{},
			    .grout_depth = mesh.tiles ? mesh.tiles->grout_depth : 0.0f,
			};
			SDL_PushGPUFragmentUniformData(commands, scene::material_slot, &material, sizeof(material));
			auto const& textures = model.bindings[draw.mesh];
			SDL_BindGPUFragmentSamplers(target, 0, textures.data(), static_cast<Uint32>(textures.size()));

			SDL_DrawGPUIndexedPrimitives(target, mesh.index_count, 1, mesh.first_index, mesh.vertex_offset, 0);
		}
	}
	// GCOV_EXCL_STOP
}  // namespace pyxel::sdl3::gpu
