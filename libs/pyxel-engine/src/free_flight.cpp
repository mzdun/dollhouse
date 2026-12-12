// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <algorithm>
#include <cmath>
#include <numbers>
#include <pyxel/free_flight.hpp>

namespace pyxel {
	namespace {
		constexpr float half_pi = std::numbers::pi_v<float> / 2.0f;
		constexpr float pi = std::numbers::pi_v<float>;
	}  // namespace

	free_flight free_flight::framing(AABB const& box, float aspect, math::radians fov_y) noexcept {
		auto const view = camera::framing(box, aspect, fov_y);
		return framing(box, aspect, fov_y, view.eye - view.target);
	}

	free_flight free_flight::framing(AABB const& box,
	                                 float aspect,
	                                 math::radians fov_y,
	                                 glm::vec3 const& from) noexcept {
		auto const view = camera::framing(box, aspect, fov_y);
		auto const length = glm::length(from);
		auto const back = length > 0.0f ? from / length : glm::normalize(view.eye - view.target);
		auto const direction = -back;

		free_flight result{};
		result.fov_y_ = fov_y;
		result.look(view.target + back * glm::length(view.eye - view.target), std::atan2(-direction.x, -direction.z),
		            std::asin(std::clamp(direction.y, -1.0f, 1.0f)));
		result.set_subject(box);
		return result;
	}

	void free_flight::turn(float clockwise, float up) noexcept {
		// a positive yaw turns counter-clockwise
		yaw_ = std::remainder(yaw_ - clockwise, 2.0f * pi);
		pitch_ = std::clamp(pitch_ + up, -half_pi, half_pi);
	}

	void free_flight::truck(float right_by, float up_by, float forward_by) noexcept {
		position_ += right() * right_by + up() * up_by + forward() * forward_by;
	}

	void free_flight::look(glm::vec3 const& position, float yaw, float pitch) noexcept {
		position_ = position;
		yaw_ = std::remainder(yaw, 2.0f * pi);
		pitch_ = std::clamp(pitch, -half_pi, half_pi);
	}

	void free_flight::set_subject(AABB const& box) noexcept {
		subject_ = box.mid();
		radius_ = glm::length(box.size()) / 2.0f;
		if (radius_ <= 0.0f) radius_ = 1.0f;
	}

	glm::vec3 free_flight::forward() const noexcept {
		auto const flat = std::cos(pitch_);
		return {-std::sin(yaw_) * flat, std::sin(pitch_), -std::cos(yaw_) * flat};
	}

	// level, whatever the pitch, as the camera does not roll; so the up
	// vector stays right also when looking straight up or down
	glm::vec3 free_flight::right() const noexcept { return {std::cos(yaw_), 0.0f, -std::sin(yaw_)}; }

	glm::vec3 free_flight::up() const noexcept { return glm::cross(right(), forward()); }

	pyxel::camera free_flight::camera() const noexcept {
		pyxel::camera result{};
		result.eye = position_;
		result.target = position_ + forward();
		result.up = up();
		result.fov_y = fov_y_;

		// the planes around the sphere of the subject, a little apart, as in
		// camera::framing(); inside the sphere, or past it, the near plane
		// gets as close as the depth buffer allows
		auto const center = glm::length(subject_ - result.eye);
		result.far_plane = (center + radius_) * 1.01f;
		result.near_plane = std::max((center - radius_) * 0.99f, result.far_plane * 1e-4f);
		return result;
	}
}  // namespace pyxel
