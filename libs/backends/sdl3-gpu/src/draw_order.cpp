// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include "draw_order.hpp"

#include <algorithm>
#include <span>
#include <utility>
#include <vector>

namespace pyxel::sdl3::gpu {
	bool mirrored(glm::mat4 const& world_from_model) noexcept {
		return glm::determinant(glm::mat3{world_from_model}) < 0.0f;
	}

	draw_order order_draws(std::span<draw_item const> draws,
	                       std::span<mesh_range const> meshes,
	                       glm::mat4 const& clip_from_world) {
		std::span<mesh_range const> const models[] = {meshes};
		return order_draws(draws, models, clip_from_world);
	}

	draw_order order_draws(std::span<draw_item const> draws,
	                       std::span<std::span<mesh_range const> const> models,
	                       glm::mat4 const& clip_from_world) {
		draw_order result{};
		// the clip-space z grows with the distance from the camera, for a
		// perspective and an orthographic projection alike, and needs no
		// division by w, which goes wrong behind the camera
		std::vector<std::pair<float, size_t>> transparent{};

		for (size_t index = 0; index < draws.size(); ++index) {
			auto const& draw = draws[index];
			if (draw.model >= models.size()) continue;
			auto const meshes = models[draw.model];
			if (draw.mesh >= meshes.size()) continue;
			auto const& mesh = meshes[draw.mesh];
			if (mesh.index_count == 0) continue;

			if (!mesh.transparent()) {
				result.opaque.push_back(index);
				continue;
			}
			auto const clip = clip_from_world * draw.world_from_model * glm::vec4{mesh.center, 1.0f};
			transparent.emplace_back(clip.z, index);
		}

		std::stable_sort(transparent.begin(), transparent.end(),
		                 [](auto const& lhs, auto const& rhs) { return lhs.first > rhs.first; });
		result.transparent.reserve(transparent.size());
		for (auto const& [depth, index] : transparent)
			result.transparent.push_back(index);
		return result;
	}
}  // namespace pyxel::sdl3::gpu
