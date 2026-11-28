// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <cmath>
#include <pyxel/sun.hpp>

namespace pyxel {
	glm::vec3 sun::direction(math::radians yaw, math::radians pitch) noexcept {
		auto const flat = math::cos(pitch);
		return glm::vec3{glm::dvec3{math::sin(yaw) * flat, math::sin(pitch), math::cos(yaw) * flat}};
	}

	glm::mat4 sun::placement() const noexcept {
		auto const z = glm::normalize(towards);
		// a sun straight above or below has no "up" in the world; use -Z,
		// so that the local +y points away from a camera on the +Z side
		auto const up = std::abs(z.y) > 0.999f ? glm::vec3{0.0f, 0.0f, -1.0f} : glm::vec3{0.0f, 1.0f, 0.0f};
		auto const x = glm::normalize(glm::cross(up, z));
		auto const y = glm::cross(z, x);

		return glm::mat4{
		    glm::vec4{x, 0.0f},
		    glm::vec4{y, 0.0f},
		    glm::vec4{z, 0.0f},
		    glm::vec4{0.0f, 0.0f, 0.0f, 1.0f},
		};
	}
}  // namespace pyxel
