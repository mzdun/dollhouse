// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <pyxel/camera.hpp>
#include <pyxel/math/aabb.hpp>
#include <pyxel/math/glm.hpp>
#include <pyxel/math/value.hpp>

namespace pyxel {
	// The orbiting camera of the Inspector (see Orbiting camera in
	// docs/cameras.md): looks at its origin from a distance, and turns
	// around it. The yaw and the pitch are those of the view: a yaw of 0
	// looks along -Z, a positive yaw turns the view counter-clockwise, as
	// seen from above, and a positive pitch looks up.
	class orbit {
	public:
		static constexpr float min_distance = 0.01f;

		orbit() = default;
		// looks at the box the way camera::framing() does, and keeps the box
		// for the near and the far planes
		static orbit framing(AABB const& box, float aspect, math::radians fov_y = doom_fov_y()) noexcept;

		// Clockwise spins the scene clockwise around the origin, as seen
		// from above, so the camera moves to its right. Up shows more of the
		// top of the scene, so the camera rises; it stops right above the
		// origin, or right below. Both in radians.
		void turn(float clockwise, float up) noexcept;
		// closer by e^amount (further, with a negative amount), from
		// `min_distance` to a hundred times the distance of the framing
		void zoom(float amount) noexcept;
		// moves the origin and the camera together, in the directions of
		// the camera (see Operations in docs/cameras.md), in meters
		void truck(float right, float up) noexcept;

		// looks at the middle of the box again, from as far as framing()
		// does, keeping the yaw and the pitch; for a camera, which ran
		// away from the model
		void frame(AABB const& box, float aspect) noexcept;
		// looks at the origin from the distance, yaw and pitch, as read
		// back from origin(), distance(), yaw() and pitch(); the distance and
		// the pitch are kept in their ranges, as zoom() and turn() keep them
		void look(glm::vec3 const& origin, float distance, float yaw, float pitch) noexcept;
		// keeps the box between the near and the far planes from now on,
		// without moving the camera; for a model loaded again
		void set_subject(AABB const& box) noexcept;

		// how far a point at the distance of the origin moves on a screen
		// `screen_height` units high, when it moves by a meter
		float units_per_meter(float screen_height) const noexcept;

		glm::vec3 const& origin() const noexcept { return origin_; }
		float distance() const noexcept { return distance_; }
		float yaw() const noexcept { return yaw_; }
		float pitch() const noexcept { return pitch_; }

		// the view direction and the directions of the screen
		glm::vec3 forward() const noexcept;
		glm::vec3 right() const noexcept;
		glm::vec3 up() const noexcept;

		// with the near and the far planes around the box of the framing,
		// wherever the camera is now
		pyxel::camera camera() const noexcept;

	private:
		glm::vec3 origin_{};
		float distance_{1.0f};
		float max_distance_{100.0f};
		float yaw_{};
		float pitch_{};
		math::radians fov_y_{doom_fov_y()};
		// the bounding sphere of the box of the framing
		glm::vec3 subject_{};
		float radius_{1.0f};
	};
}  // namespace pyxel
