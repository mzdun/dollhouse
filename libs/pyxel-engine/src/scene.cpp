// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>
#include <pyxel/scene.hpp>
#include <span>
#include <vector>

namespace pyxel {
	namespace {
		float linear_channel(std::uint8_t channel) noexcept {
			auto const value = static_cast<float>(channel) / 255.0f;
			if (value <= 0.04045f) return value / 12.92f;
			return std::pow((value + 0.055f) / 1.055f, 2.4f);
		}

		// The factor of the light source describing each light, or none
		// for the lights no source describes; a light described by more
		// than one takes the largest, as a glowing node does.
		std::vector<std::optional<float>> source_factors(gfx::loaded_model const& model,
		                                                 std::span<double const> light_factors) {
			std::vector<std::optional<float>> factors(model.lights.size());
			for (size_t index = 0; index < model.objects.size(); ++index) {
				auto const light = model.objects[index].light;
				if (!light || *light >= factors.size()) continue;
				auto const factor = index < light_factors.size() ? static_cast<float>(light_factors[index]) : 1.0f;
				auto& value = factors[*light];
				value = value ? std::max(*value, factor) : factor;
			}
			return factors;
		}
	}  // namespace

	glm::mat4 normal_matrix(glm::mat4 const& world) noexcept {
		glm::mat3 const upper{world};
		auto const determinant = glm::determinant(upper);
		if (!std::isfinite(determinant) || std::abs(determinant) < 1e-12f) return world;
		return glm::mat4{glm::transpose(glm::inverse(upper))};
	}

	void place_draws(std::span<draw_item> draws, glm::mat4 const& placement, size_t model) noexcept {
		for (auto& draw : draws) {
			draw.world_from_model = placement * draw.world_from_model;
			draw.normal_from_model = normal_matrix(draw.world_from_model);
			draw.model = model;
		}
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
				result.push_back({.mesh = mesh,
				                  .world_from_model = world[index],
				                  .normal_from_model = normal,
				                  .glow = glow,
				                  .node = index});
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

	std::vector<punctual_light> punctual_lights(gfx::loaded_model const& model,
	                                            std::span<glm::mat4 const> moves,
	                                            std::span<double const> light_factors) {
		auto const factors = source_factors(model, light_factors);
		auto const world = model.world_matrices(moves);
		std::vector<punctual_light> result{};
		result.reserve(model.lights.size());
		for (size_t index = 0; index < model.lights.size(); ++index) {
			auto const& source = model.lights[index];
			if (source.type == gfx::light_type::area || source.node >= world.size()) continue;
			auto const factor = factors[index].value_or(1.0f);
			if (factor <= 0.0f) continue;

			auto const& matrix = world[source.node];
			auto const direction = glm::vec3{matrix * glm::vec4{0.0f, 0.0f, -1.0f, 0.0f}};
			auto const length = glm::length(direction);
			// a node scaled down to nothing has no direction to shine along
			if (!(length > 0.0f)) continue;

			punctual_light light{
			    .directional = source.type == gfx::light_type::directional,
			    .position = glm::vec3{matrix[3]},
			    .direction = direction / length,
			    .intensity = source.color * factor,
			    .range = source.range,
			};
			if (source.type == gfx::light_type::spot) {
				// as KHR_lights_punctual suggests; an inner cone as wide as
				// the outer one gives a hard edge
				auto const cos_outer = std::cos(source.outer_cone);
				auto const cos_inner = std::cos(source.inner_cone);
				light.cone_scale = 1.0f / std::max(cos_inner - cos_outer, 1e-3f);
				light.cone_offset = -cos_outer * light.cone_scale;
			}
			result.push_back(light);
		}
		return result;
	}

	std::vector<area_light> area_lights(gfx::loaded_model const& model,
	                                    std::span<glm::mat4 const> moves,
	                                    std::span<double const> light_factors) {
		auto const factors = source_factors(model, light_factors);
		auto const world = model.world_matrices(moves);
		std::vector<area_light> result{};
		for (size_t index = 0; index < model.lights.size(); ++index) {
			auto const& source = model.lights[index];
			if (source.type != gfx::light_type::area || source.node >= world.size()) continue;
			auto const factor = factors[index].value_or(1.0f);
			if (factor <= 0.0f) continue;

			auto const square = source.shape == gfx::area_shape::square || source.shape == gfx::area_shape::disk;
			auto const ellipse = source.shape == gfx::area_shape::disk || source.shape == gfx::area_shape::ellipse;
			auto const height = square ? source.width : source.height;

			auto const& matrix = world[source.node];
			auto const half_width = glm::vec3{matrix * glm::vec4{source.width / 2, 0.0f, 0.0f, 0.0f}};
			auto const half_height = glm::vec3{matrix * glm::vec4{0.0f, height / 2, 0.0f, 0.0f}};
			// the light shines to the side the surface faces; a matrix
			// mirroring the light turns the surface over, but not the
			// side it shines to
			auto const direction = glm::vec3{matrix * glm::vec4{0.0f, 0.0f, -1.0f, 0.0f}};
			auto const length = glm::length(direction);
			auto const normal = glm::cross(half_width, half_height);
			auto surface = 4.0f * glm::length(normal);
			if (ellipse) surface *= std::numbers::pi_v<float> / 4;
			if (!(length > 0.0f) || !(surface > 0.0f) || !std::isfinite(surface)) continue;

			result.push_back({
			    .center = glm::vec3{matrix[3]},
			    .half_width = half_width,
			    .half_height = half_height,
			    .direction = direction / length,
			    .ellipse = ellipse,
			    .radiance = source.color * (factor / surface),
			    .range = source.range,
			    .cos_half_spread = std::max(std::cos(source.spread / 2), 0.0f),
			});
		}
		return result;
	}

	std::vector<punctual_light> place_lights(std::vector<punctual_light> lights, glm::mat4 const& placement) {
		std::erase_if(lights, [&placement](punctual_light& light) {
			auto const direction = glm::vec3{placement * glm::vec4{light.direction, 0.0f}};
			auto const length = glm::length(direction);
			if (!(length > 0.0f) || !std::isfinite(length)) return true;
			light.position = glm::vec3{placement * glm::vec4{light.position, 1.0f}};
			light.direction = direction / length;
			return false;
		});
		return lights;
	}

	std::vector<area_light> place_lights(std::vector<area_light> lights, glm::mat4 const& placement) {
		std::erase_if(lights, [&placement](area_light& light) {
			auto const direction = glm::vec3{placement * glm::vec4{light.direction, 0.0f}};
			auto const half_width = glm::vec3{placement * glm::vec4{light.half_width, 0.0f}};
			auto const half_height = glm::vec3{placement * glm::vec4{light.half_height, 0.0f}};
			auto const length = glm::length(direction);
			// the ellipse and the rectangle scale alike, so the ratio of the
			// spans is the ratio of the surfaces
			auto const before = glm::length(glm::cross(light.half_width, light.half_height));
			auto const after = glm::length(glm::cross(half_width, half_height));
			if (!(length > 0.0f) || !std::isfinite(length) || !(after > 0.0f) || !std::isfinite(after)) return true;

			light.center = glm::vec3{placement * glm::vec4{light.center, 1.0f}};
			light.half_width = half_width;
			light.half_height = half_height;
			light.direction = direction / length;
			light.radiance *= before / after;
			return false;
		});
		return lights;
	}

	std::vector<double> light_factors(gfx::loaded_model const& model,
	                                  std::span<gfx::interactions::storage const> storage) {
		std::vector<double> factors(model.objects.size(), 1.0);
		for (size_t index = 0; index < factors.size() && index < storage.size(); ++index)
			factors[index] = storage[index].light.value_or(1.0);
		return factors;
	}

	posed_model pose(gfx::loaded_model const& model, std::span<gfx::interactions::storage const> storage) {
		auto const factors = light_factors(model, storage);
		auto const glows = model.glow_factors(factors);
		auto const precise = model.moves(storage);
		std::vector<glm::mat4> const moves(precise.begin(), precise.end());
		return {
		    .draws = draw_list(model, moves, glows),
		    .lights = punctual_lights(model, moves, factors),
		    .area_lights = area_lights(model, moves, factors),
		};
	}

	std::optional<placed_aim> aim(std::span<placed_model const> models, math::ray const& ray) {
		std::optional<placed_aim> nearest{};
		std::optional<double> nearest_t{};
		for (size_t index = 0; index < models.size(); ++index) {
			auto const& placed = models[index];
			if (!placed.model) continue;
			glm::dmat4 const matrix{placed.placement};
			if (std::abs(glm::determinant(matrix)) < 1e-18) continue;

			// the ray in the space of the model keeps the t of every point
			auto const hit = placed.model->hit(ray.transformed(glm::inverse(matrix)), placed.storage);
			if (!hit || (nearest_t && *nearest_t <= hit->t)) continue;
			nearest_t = hit->t;
			nearest.reset();
			if (hit->object)
				nearest = placed_aim{.placement = index, .object = *hit->object, .node = hit->node, .t = hit->t};
		}
		return nearest;
	}
}  // namespace pyxel
