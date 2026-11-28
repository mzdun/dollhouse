// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <pyxel/gfx/light.hpp>
#include <pyxel/math/glm.hpp>
#include <pyxel/math/value.hpp>

namespace pyxel {
	// The "artificial sun": a directional light of the viewer, in the world
	// of glTF 2 (+Y up), not a part of any model.
	//
	// The default direction is normalize(1, 4, 3), about 27° to the left of
	// a camera from camera::framing() and 52° up, a bit higher than the
	// camera's 35°. The three faces of a box such a camera sees get three
	// different shades: about 0.78 on the top, 0.59 on +Z and 0.20 on +X.
	struct sun {
		// towards the sun, in the space of the world; normalized
		glm::vec3 towards{0.19611614f, 0.78446454f, 0.58834841f};
		gfx::light light{
		    .type = gfx::light_type::directional,
		    .name = "sun",
		    // lux; a placeholder until there is an exposure to scale it
		    .intensity = 1.0f,
		};
		// the light reaching every surface from every direction at once (the
		// sky, the walls around), as a part of the sun's; without it, the
		// faces turned away from the sun are black
		float ambient{0.2f};

		// Towards a sun `pitch` above the horizon, and `yaw` around the
		// vertical axis from +Z, the front of a glTF model. A positive yaw
		// turns counter-clockwise, as seen from above, as the rotations of
		// a model do (right-handed, around +Y): 90° is +X.
		static glm::vec3 direction(math::radians yaw, math::radians pitch) noexcept;

		// The rotation placing the light, which shines along its local -z
		// (see gfx::light): the local +z goes to `towards`, and the local
		// +y stays as close to the world +Y as it can.
		glm::mat4 placement() const noexcept;
	};
}  // namespace pyxel
