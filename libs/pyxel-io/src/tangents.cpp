// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include "tangents.hpp"

#include <cmath>
#include <vector>

namespace pyxel::io::tangents {
	namespace {
		// shorter than this, a direction is not there
		inline constexpr float tiny = 1e-12f;

		// the part of `direction` at right angles to `normal`, as a unit
		// vector; zero, if there is none
		glm::vec3 across(glm::vec3 const& normal, glm::vec3 const& direction) noexcept {
			auto const flat = direction - normal * glm::dot(normal, direction);
			auto const length2 = glm::dot(flat, flat);
			return length2 > tiny ? flat / std::sqrt(length2) : glm::vec3{};
		}

		// any unit vector at right angles to the normal
		glm::vec3 any_across(glm::vec3 const& normal) noexcept {
			auto const axis = std::abs(normal.x) < 0.9f ? glm::vec3{1, 0, 0} : glm::vec3{0, 1, 0};
			auto const result = across(normal, axis);
			return result == glm::vec3{} ? glm::vec3{1, 0, 0} : result;
		}
	}  // namespace

	std::vector<glm::vec4> generate(gfx::loaded_model::mesh const& mesh, size_t uv_set) {
		auto const count = mesh.positions.size();
		if (uv_set >= gfx::loaded_model::uv_sets) return {};
		auto const& uvs = mesh.uvs[uv_set];
		if (mesh.normals.size() != count || uvs.size() != count) return {};

		// d position / d U and d position / d V, summed
		std::vector<glm::vec3> along_u(count), along_v(count);
		auto const& indices = mesh.indices;
		for (size_t first = 0; first + 3 <= indices.size(); first += 3) {
			auto const a = indices[first];
			auto const b = indices[first + 1];
			auto const c = indices[first + 2];
			if (a >= count || b >= count || c >= count) continue;

			auto const edge1 = mesh.positions[b] - mesh.positions[a];
			auto const edge2 = mesh.positions[c] - mesh.positions[a];
			auto const duv1 = uvs[b] - uvs[a];
			auto const duv2 = uvs[c] - uvs[a];
			auto const det = duv1.x * duv2.y - duv2.x * duv1.y;
			// the triangle is a line or a point in the image
			if (std::abs(det) <= tiny) continue;

			auto const u = (edge1 * duv2.y - edge2 * duv1.y) / det;
			auto const v = (edge2 * duv1.x - edge1 * duv2.x) / det;
			for (auto const vertex : {a, b, c}) {
				along_u[vertex] += u;
				along_v[vertex] += v;
			}
		}

		std::vector<glm::vec4> result{};
		result.reserve(count);
		for (size_t index = 0; index < count; ++index) {
			auto const& normal = mesh.normals[index];
			auto tangent = across(normal, along_u[index]);
			// the bitangent goes up the image, against +V
			auto const up = -along_v[index];
			if (tangent == glm::vec3{}) {
				auto const bitangent = across(normal, up);
				tangent = bitangent == glm::vec3{} ? any_across(normal) : glm::cross(bitangent, normal);
			}
			result.emplace_back(tangent, handedness(normal, tangent, up));
		}
		return result;
	}

	float handedness(glm::vec3 const& normal, glm::vec3 const& tangent, glm::vec3 const& bitangent) noexcept {
		return glm::dot(glm::cross(normal, tangent), bitangent) < 0.0f ? -1.0f : 1.0f;
	}
}  // namespace pyxel::io::tangents
