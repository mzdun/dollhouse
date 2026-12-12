// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <pyxel/camera.hpp>
#include <pyxel/math/aabb.hpp>
#include <pyxel/math/glm.hpp>
#include <pyxel/math/value.hpp>

namespace pyxel {
	// The free-flying camera of Dollhouse (see Free-flying camera in
	// docs/cameras.md): turns around its own position, and moves in the
	// directions it looks. The yaw and the pitch are those of the view, as
	// in pyxel::orbit: a yaw of 0 looks along -Z, a positive yaw turns the
	// view counter-clockwise, as seen from above, and a positive pitch
	// looks up. It does not roll.
	class free_flight {
	public:
		free_flight() = default;
		// looks at the box from where camera::framing() puts the eye, and
		// keeps the box for the near and the far planes
		static free_flight framing(AABB const& box, float aspect, math::radians fov_y = doom_fov_y()) noexcept;
		// as framing() above, at the same distance, with the eye on the side
		// of `from`, a direction from the middle of the box
		static free_flight framing(AABB const& box, float aspect, math::radians fov_y, glm::vec3 const& from) noexcept;

		// Clockwise turns the view to the right, as seen from above; up
		// raises it, up to looking straight up, or down. Both in radians.
		void turn(float clockwise, float up) noexcept;
		// moves the camera in its own directions (see Operations in
		// docs/cameras.md), in meters: forward is the view direction, up is
		// the top of the screen
		void truck(float right, float up, float forward = 0.0f) noexcept;

		// stands at `position`, looking with the yaw and the pitch; the
		// pitch is kept in its range, as turn() keeps it
		void look(glm::vec3 const& position, float yaw, float pitch) noexcept;
		// keeps the box between the near and the far planes from now on,
		// without moving the camera; for a model loaded again
		void set_subject(AABB const& box) noexcept;
		void set_fov_y(math::radians fov_y) noexcept { fov_y_ = fov_y; }

		glm::vec3 const& position() const noexcept { return position_; }
		float yaw() const noexcept { return yaw_; }
		float pitch() const noexcept { return pitch_; }
		math::radians fov_y() const noexcept { return fov_y_; }

		// the view direction and the directions of the screen
		glm::vec3 forward() const noexcept;
		glm::vec3 right() const noexcept;
		glm::vec3 up() const noexcept;

		// with the near and the far planes around the box of the subject,
		// wherever the camera is now
		pyxel::camera camera() const noexcept;

	private:
		glm::vec3 position_{0.0f, 0.0f, 1.0f};
		float yaw_{};
		float pitch_{};
		math::radians fov_y_{doom_fov_y()};
		// the bounding sphere of the subject
		glm::vec3 subject_{};
		float radius_{1.0f};
	};
}  // namespace pyxel
