// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include "packed_model.hpp"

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
	}  // namespace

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
			for (size_t index = 0; index < vertex_count; ++index) {
				result.vertices.push_back({
				    .position = mesh.positions[index],
				    .normal = index < mesh.normals.size() ? mesh.normals[index] : glm::vec3{},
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
		return result;
	}
}  // namespace pyxel::sdl3::gpu
