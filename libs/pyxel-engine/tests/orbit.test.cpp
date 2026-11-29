// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gtest/gtest.h>
#include <cmath>
#include <numbers>
#include <pyxel/orbit.hpp>

namespace pyxel::testing {
	namespace {
		constexpr float pi = std::numbers::pi_v<float>;
		constexpr float eps = 1e-5f;

		AABB unit_box() {
			AABB box{};
			box.add(-0.5f, -0.5f, -0.5f);
			box.add(0.5f, 0.5f, 0.5f);
			return box;
		}

		void expect_near(glm::vec3 const& actual, glm::vec3 const& expected) {
			EXPECT_NEAR(actual.x, expected.x, eps);
			EXPECT_NEAR(actual.y, expected.y, eps);
			EXPECT_NEAR(actual.z, expected.z, eps);
		}
	}  // namespace

	TEST(orbit, framing_matches_the_camera) {
		auto const box = unit_box();
		auto const expected = camera::framing(box, 1.5f);
		auto const actual = orbit::framing(box, 1.5f).camera();

		expect_near(actual.eye, expected.eye);
		expect_near(actual.target, expected.target);
		EXPECT_NEAR(actual.near_plane, expected.near_plane, eps);
		EXPECT_NEAR(actual.far_plane, expected.far_plane, eps);
	}

	TEST(orbit, turning_clockwise_moves_the_camera_to_its_right) {
		auto view = orbit::framing(unit_box(), 1.0f);
		auto const before = view.camera().eye;
		auto const right = view.right();
		view.turn(0.01f, 0.0f);
		auto const moved = view.camera().eye - before;

		EXPECT_GT(glm::dot(moved, right), 0.0f);
		EXPECT_NEAR(moved.y, 0.0f, eps);
		// still looking at the origin, from as far
		EXPECT_NEAR(glm::length(view.camera().eye - view.origin()), view.distance(), eps);
	}

	TEST(orbit, turning_up_shows_the_top) {
		auto view = orbit::framing(unit_box(), 1.0f);
		auto const pitch = view.pitch();
		auto const height = view.camera().eye.y;
		view.turn(0.0f, 0.1f);

		EXPECT_NEAR(view.pitch(), pitch - 0.1f, eps);
		EXPECT_GT(view.camera().eye.y, height);
	}

	TEST(orbit, pitch_stops_straight_above) {
		auto view = orbit::framing(unit_box(), 1.0f);
		view.turn(0.0f, 10.0f);
		EXPECT_NEAR(view.pitch(), -pi / 2.0f, eps);

		// the view stays defined straight above
		auto const cam = view.camera();
		expect_near(glm::normalize(cam.target - cam.eye), {0.0f, -1.0f, 0.0f});
		EXPECT_NEAR(glm::length(cam.up), 1.0f, eps);
		EXPECT_NEAR(glm::dot(cam.up, cam.target - cam.eye), 0.0f, eps);

		view.turn(0.0f, -20.0f);
		EXPECT_NEAR(view.pitch(), pi / 2.0f, eps);
	}

	TEST(orbit, zoom_keeps_its_limits) {
		auto view = orbit::framing(unit_box(), 1.0f);
		auto const distance = view.distance();
		view.zoom(std::log(2.0f));
		EXPECT_NEAR(view.distance(), distance / 2.0f, eps);

		view.zoom(100.0f);
		EXPECT_FLOAT_EQ(view.distance(), orbit::min_distance);
		// the near plane still lets the model be seen up close
		EXPECT_LT(view.camera().near_plane, orbit::min_distance);

		view.zoom(-100.0f);
		EXPECT_NEAR(view.distance(), distance * 100.0f, distance * 1e-3f);
	}

	TEST(orbit, trucking_moves_the_origin_with_the_camera) {
		auto view = orbit::framing(unit_box(), 1.0f);
		auto const before = view.camera();
		view.truck(1.0f, 2.0f);
		auto const after = view.camera();

		auto const moved = after.target - before.target;
		expect_near(after.eye - before.eye, moved);
		expect_near(moved, view.right() + 2.0f * view.up());
		EXPECT_NEAR(view.right().y, 0.0f, eps);  // no roll
	}

	TEST(orbit, trucking_up_from_above_moves_forward) {
		// see Orbiting camera (Inspector) in docs/cameras.md
		auto view = orbit::framing(unit_box(), 1.0f);
		view.turn(0.0f, 10.0f);
		auto const level_forward = glm::vec3{-std::sin(view.yaw()), 0.0f, -std::cos(view.yaw())};
		auto const before = view.origin();
		view.truck(0.0f, 1.0f);
		expect_near(view.origin() - before, level_forward);
	}

	TEST(orbit, frame_brings_the_camera_back_from_the_same_side) {
		auto const box = unit_box();
		auto const framed = orbit::framing(box, 1.0f);
		auto view = framed;
		view.turn(1.0f, 0.5f);
		view.truck(50.0f, -20.0f);
		view.zoom(-3.0f);
		auto const yaw = view.yaw();
		auto const pitch = view.pitch();

		view.frame(box, 1.0f);
		expect_near(view.origin(), box.mid());
		EXPECT_NEAR(view.distance(), framed.distance(), eps);
		EXPECT_NEAR(view.yaw(), yaw, eps);
		EXPECT_NEAR(view.pitch(), pitch, eps);
	}

	TEST(orbit, new_subject_moves_the_planes_not_the_camera) {
		auto view = orbit::framing(unit_box(), 1.0f);
		auto const before = view.camera();
		AABB bigger{};
		bigger.add(-5.0f, -5.0f, -5.0f);
		bigger.add(5.0f, 5.0f, 5.0f);
		view.set_subject(bigger);
		auto const after = view.camera();

		expect_near(after.eye, before.eye);
		expect_near(after.target, before.target);
		EXPECT_GT(after.far_plane, before.far_plane);
		EXPECT_LT(after.near_plane, before.near_plane);
	}

	TEST(orbit, units_per_meter_follow_the_distance) {
		auto view = orbit::framing(unit_box(), 1.0f);
		auto const close = view.units_per_meter(800.0f);
		view.zoom(-std::log(2.0f));
		EXPECT_NEAR(view.units_per_meter(800.0f), close / 2.0f, close * 1e-4f);
	}

	TEST(orbit, look_is_read_back) {
		auto view = orbit::framing(unit_box(), 1.0f);
		view.look({1.0f, 2.0f, 3.0f}, 4.0f, 0.5f, -0.25f);
		expect_near(view.origin(), {1.0f, 2.0f, 3.0f});
		EXPECT_NEAR(view.distance(), 4.0f, eps);
		EXPECT_NEAR(view.yaw(), 0.5f, eps);
		EXPECT_NEAR(view.pitch(), -0.25f, eps);

		auto copy = orbit::framing(unit_box(), 1.0f);
		copy.look(view.origin(), view.distance(), view.yaw(), view.pitch());
		expect_near(copy.camera().eye, view.camera().eye);
	}

	TEST(orbit, look_keeps_the_ranges) {
		auto view = orbit::framing(unit_box(), 1.0f);
		auto const far = view.distance() * 1000.0f;
		view.look({}, far, 7.0f, 3.0f);
		EXPECT_LT(view.distance(), far);
		EXPECT_NEAR(view.yaw(), 7.0f - 2.0f * pi, eps);
		EXPECT_NEAR(view.pitch(), pi / 2.0f, eps);

		view.look({}, 0.0f, 0.0f, -3.0f);
		EXPECT_NEAR(view.distance(), orbit::min_distance, eps);
		EXPECT_NEAR(view.pitch(), -pi / 2.0f, eps);
	}
}  // namespace pyxel::testing
