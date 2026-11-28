// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <cmath>
#include <cstdint>
#include <pyxel/scene.hpp>
#include <vector>

namespace pyxel {
	namespace {
		float linear_channel(std::uint8_t channel) noexcept {
			auto const value = static_cast<float>(channel) / 255.0f;
			if (value <= 0.04045f) return value / 12.92f;
			return std::pow((value + 0.055f) / 1.055f, 2.4f);
		}
	}  // namespace

	glm::mat4 normal_matrix(glm::mat4 const& world) noexcept {
		glm::mat3 const upper{world};
		auto const determinant = glm::determinant(upper);
		if (!std::isfinite(determinant) || std::abs(determinant) < 1e-12f) return world;
		return glm::mat4{glm::transpose(glm::inverse(upper))};
	}

	std::vector<draw_item> draw_list(gfx::loaded_model const& model,
	                                 std::span<glm::mat4 const> moves,
	                                 std::span<float const> glows) {
		auto const world = model.world_matrices(moves);
		std::vector<draw_item> result{};
		for (size_t index = 0; index < model.nodes.size(); ++index) {
			auto const& meshes = model.nodes[index].meshes;
			if (meshes.empty()) continue;
			auto const normal = normal_matrix(world[index]);
			auto const glow = index < glows.size() ? glows[index] : 1.0f;
			for (auto const mesh : meshes) {
				if (mesh >= model.meshes.size()) continue;
				result.push_back(
				    {.mesh = mesh, .world_from_model = world[index], .normal_from_model = normal, .glow = glow});
			}
		}
		return result;
	}

	glm::vec3 linear_rgb(gfx::color const& color) noexcept {
		return {linear_channel(color.r), linear_channel(color.g), linear_channel(color.b)};
	}

	lighting lighting_of(sun const& source, float exposure) noexcept {
		auto const illuminance = linear_rgb(source.light.color) * source.light.intensity;
		return {
		    .towards_sun = glm::normalize(source.towards),
		    .sun_illuminance = illuminance,
		    .ambient_illuminance = illuminance * source.ambient,
		    .exposure = exposure,
		};
	}
}  // namespace pyxel
