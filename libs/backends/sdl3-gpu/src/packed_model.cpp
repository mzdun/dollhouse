// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include "packed_model.hpp"

#include <cmath>
#include <cstddef>
#include <limits>
#include <stdexcept>

namespace pyxel::sdl3::gpu {
	namespace {
		template <typename Target>
		Target checked(size_t value) {
			if (value > static_cast<size_t>(std::numeric_limits<Target>::max()))
				throw std::length_error{"the model is too big for the scene pass"};
			return static_cast<Target>(value);
		}

		// the texture, unless its image or its set of texture coordinates is
		// not there
		std::optional<gfx::loaded_model::texture> usable(gfx::loaded_model const& model,
		                                                 std::optional<gfx::loaded_model::texture> const& texture) {
			if (texture && texture->image < model.images.size() && texture->uv_set < gfx::loaded_model::uv_sets)
				return texture;
			return std::nullopt;
		}
	}  // namespace

	scene::texture_coords coords_of(std::optional<gfx::loaded_model::texture> const& texture) noexcept {
		if (!texture) return {};
		// T(offset) · R(rotation) · S(scale), as KHR_texture_transform has it
		auto const& transform = texture->transform;
		auto const cos = std::cos(transform.rotation);
		auto const sin = std::sin(transform.rotation);
		auto const sx = transform.scale.x;
		auto const sy = transform.scale.y;
		return {
		    .u_row = {cos * sx, sin * sy, transform.offset.x, static_cast<float>(texture->uv_set)},
		    .v_row = {-sin * sx, cos * sy, transform.offset.y, 0.0f},
		};
	}

	packed_model pack(gfx::loaded_model const& model) {
		packed_model result{};
		result.meshes.reserve(model.meshes.size());

		for (auto const& mesh : model.meshes) {
			mesh_range range{
			    .first_index = checked<std::uint32_t>(result.indices.size()),
			    .vertex_offset = checked<std::int32_t>(result.vertices.size()),
			};
			if (mesh.material < model.materials.size()) {
				auto const& material = model.materials[mesh.material];
				range.base_color = material.base_color;
				range.metallic = material.metallic;
				range.roughness = material.roughness;
				range.alpha = material.alpha;
				range.alpha_cutoff = material.alpha_cutoff;
				range.base_color_texture = usable(model, material.base_color_texture);
				range.metallic_roughness_texture = usable(model, material.metallic_roughness_texture);
				range.occlusion_texture = usable(model, material.occlusion_texture);
				range.occlusion_strength = material.occlusion_strength;
				range.emissive = material.emissive * material.emissive_strength;
				range.emissive_texture = usable(model, material.emissive_texture);
				range.normal_texture = usable(model, material.normal_texture);
				range.normal_scale = material.normal_scale;
				range.tiles = material.tiles;
			}

			auto const vertex_count = mesh.positions.size();
			if (vertex_count > 0) {
				auto low = mesh.positions[0];
				auto high = low;
				for (auto const& position : mesh.positions) {
					low = glm::min(low, position);
					high = glm::max(high, position);
				}
				range.center = (low + high) * 0.5f;
			}
			auto const uv = [&mesh](size_t set, size_t index) {
				auto const& uvs = mesh.uvs[set];
				return index < uvs.size() ? uvs[index] : glm::vec2{};
			};
			for (size_t index = 0; index < vertex_count; ++index) {
				result.vertices.push_back({
				    .position = mesh.positions[index],
				    .normal = index < mesh.normals.size() ? mesh.normals[index] : glm::vec3{},
				    .uv0 = uv(0, index),
				    .uv1 = uv(1, index),
				    .tangent = index < mesh.tangents.size() ? mesh.tangents[index] : glm::vec4{},
				});
			}

			auto const& indices = mesh.indices;
			for (size_t first = 0; first + 3 <= indices.size(); first += 3) {
				auto const a = indices[first];
				auto const b = indices[first + 1];
				auto const c = indices[first + 2];
				if (a >= vertex_count || b >= vertex_count || c >= vertex_count) continue;
				result.indices.insert(result.indices.end(), {a, b, c});
			}

			range.index_count = checked<std::uint32_t>(result.indices.size() - range.first_index);
			result.meshes.push_back(range);
		}

		checked<std::uint32_t>(result.vertices.size() * sizeof(scene::vertex));
		checked<std::uint32_t>(result.indices.size() * sizeof(std::uint32_t));
		result.images = model.images;
		return result;
	}
}  // namespace pyxel::sdl3::gpu
