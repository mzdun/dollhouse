// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <algorithm>
#include <cmath>
#include <numbers>
#include <pyxel/orbit.hpp>

namespace pyxel {
	namespace {
		constexpr float half_pi = std::numbers::pi_v<float> / 2.0f;
		constexpr float pi = std::numbers::pi_v<float>;
	}  // namespace

	orbit orbit::framing(AABB const& box, float aspect, math::radians fov_y) noexcept {
		auto const view = camera::framing(box, aspect, fov_y);
		auto const direction = glm::normalize(view.target - view.eye);

		orbit result{};
		result.yaw_ = std::atan2(-direction.x, -direction.z);
		result.pitch_ = std::asin(std::clamp(direction.y, -1.0f, 1.0f));
		result.fov_y_ = fov_y;
		result.frame(box, aspect);
		return result;
	}

	void orbit::frame(AABB const& box, float aspect) noexcept {
		// camera::framing() fits the bounding sphere, which looks the same
		// from every side, so its distance holds for any yaw and pitch
		auto const view = camera::framing(box, aspect, fov_y_);
		origin_ = view.target;
		distance_ = glm::length(view.target - view.eye);
		max_distance_ = distance_ * 100.0f;
		set_subject(box);
	}

	void orbit::set_subject(AABB const& box) noexcept {
		subject_ = box.mid();
		radius_ = glm::length(box.size()) / 2.0f;
		if (radius_ <= 0.0f) radius_ = 1.0f;
	}

	void orbit::turn(float clockwise, float up) noexcept {
		// the view turns the other way than the scene (see Orbiting camera
		// in docs/cameras.md)
		yaw_ = std::remainder(yaw_ + clockwise, 2.0f * pi);
		pitch_ = std::clamp(pitch_ - up, -half_pi, half_pi);
	}

	void orbit::zoom(float amount) noexcept {
		distance_ = std::clamp(distance_ * std::exp(-amount), min_distance, std::max(max_distance_, min_distance));
	}

	void orbit::look(glm::vec3 const& origin, float distance, float yaw, float pitch) noexcept {
		origin_ = origin;
		distance_ = std::clamp(distance, min_distance, std::max(max_distance_, min_distance));
		yaw_ = std::remainder(yaw, 2.0f * pi);
		pitch_ = std::clamp(pitch, -half_pi, half_pi);
	}

	void orbit::truck(float right_by, float up_by) noexcept { origin_ += right() * right_by + up() * up_by; }

	float orbit::units_per_meter(float screen_height) const noexcept {
		auto const height = 2.0f * distance_ * static_cast<float>(std::tan(fov_y_.count() / 2.0));
		return height > 0.0f ? screen_height / height : 0.0f;
	}

	glm::vec3 orbit::forward() const noexcept {
		auto const flat = std::cos(pitch_);
		return {-std::sin(yaw_) * flat, std::sin(pitch_), -std::cos(yaw_) * flat};
	}

	// level, whatever the pitch, as the camera does not roll; so the up
	// vector stays right also when looking straight up or down
	glm::vec3 orbit::right() const noexcept { return {std::cos(yaw_), 0.0f, -std::sin(yaw_)}; }

	glm::vec3 orbit::up() const noexcept { return glm::cross(right(), forward()); }

	pyxel::camera orbit::camera() const noexcept {
		pyxel::camera result{};
		result.target = origin_;
		result.eye = origin_ - forward() * distance_;
		result.up = up();
		result.fov_y = fov_y_;

		// the planes around the sphere of the box, a little apart, as in
		// camera::framing(); with the camera inside the sphere, the near
		// plane gets as close as the depth buffer allows
		auto const center = glm::length(subject_ - result.eye);
		result.far_plane = (center + radius_) * 1.01f;
		result.near_plane = std::max((center - radius_) * 0.99f, result.far_plane * 1e-4f);
		return result;
	}
}  // namespace pyxel
