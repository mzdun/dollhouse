// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gtest/gtest.h>
#include <cmath>
#include <numbers>
#include <pyxel/free_flight.hpp>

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

	TEST(free_flight, framing_matches_the_camera) {
		auto const box = unit_box();
		auto const expected = camera::framing(box, 1.5f);
		auto const actual = free_flight::framing(box, 1.5f).camera();

		expect_near(actual.eye, expected.eye);
		expect_near(glm::normalize(actual.target - actual.eye), glm::normalize(expected.target - expected.eye));
		EXPECT_NEAR(actual.near_plane, expected.near_plane, eps);
		EXPECT_NEAR(actual.far_plane, expected.far_plane, eps);
	}

	TEST(free_flight, framing_from_a_side_keeps_the_distance) {
		auto const box = unit_box();
		auto const expected = camera::framing(box, 1.5f);
		auto const distance = glm::length(expected.eye - expected.target);
		// from +Z, 45 degrees up
		auto const actual = free_flight::framing(box, 1.5f, doom_fov_y(), {0.0f, 2.0f, 2.0f}).camera();

		expect_near(actual.eye, expected.target + glm::vec3{0.0f, 1.0f, 1.0f} * (distance / std::sqrt(2.0f)));
		expect_near(glm::normalize(actual.target - actual.eye), glm::normalize(glm::vec3{0.0f, -1.0f, -1.0f}));
		EXPECT_NEAR(actual.near_plane, expected.near_plane, eps);
		EXPECT_NEAR(actual.far_plane, expected.far_plane, eps);
	}

	TEST(free_flight, starts_looking_along_minus_z) {
		free_flight view{};
		expect_near(view.forward(), {0.0f, 0.0f, -1.0f});
		expect_near(view.right(), {1.0f, 0.0f, 0.0f});
		expect_near(view.up(), {0.0f, 1.0f, 0.0f});
	}

	TEST(free_flight, turning_clockwise_looks_to_the_right_and_stays_put) {
		free_flight view{};
		view.look({1.0f, 2.0f, 3.0f}, 0.0f, 0.0f);
		view.turn(pi / 2.0f, 0.0f);

		expect_near(view.position(), {1.0f, 2.0f, 3.0f});
		expect_near(view.forward(), {1.0f, 0.0f, 0.0f});
		EXPECT_NEAR(view.yaw(), -pi / 2.0f, eps);
	}

	TEST(free_flight, turning_up_raises_the_view_up_to_the_zenith) {
		free_flight view{};
		view.turn(0.0f, 0.1f);
		EXPECT_NEAR(view.pitch(), 0.1f, eps);
		EXPECT_GT(view.forward().y, 0.0f);

		view.turn(0.0f, 10.0f);
		EXPECT_NEAR(view.pitch(), pi / 2.0f, eps);
		// still level to the right, looking straight up
		expect_near(view.right(), {1.0f, 0.0f, 0.0f});
		expect_near(view.forward(), {0.0f, 1.0f, 0.0f});

		view.turn(0.0f, -20.0f);
		EXPECT_NEAR(view.pitch(), -pi / 2.0f, eps);
	}

	TEST(free_flight, trucking_moves_along_the_view_directions) {
		free_flight view{};
		view.look({}, -pi / 2.0f, 0.0f);  // looking along +X
		view.truck(1.0f, 2.0f, 3.0f);

		// right is +Z, up is +Y, forward is +X
		expect_near(view.position(), {3.0f, 2.0f, 1.0f});
		EXPECT_NEAR(view.yaw(), -pi / 2.0f, eps);
		EXPECT_NEAR(view.pitch(), 0.0f, eps);
	}

	TEST(free_flight, trucking_up_follows_the_pitch) {
		free_flight view{};
		view.look({}, 0.0f, pi / 2.0f);  // looking straight up
		view.truck(0.0f, 1.0f);

		// the view tipped back from -Z, so the top of the screen is +Z now
		expect_near(view.position(), {0.0f, 0.0f, 1.0f});
	}

	TEST(free_flight, planes_stay_around_the_subject) {
		auto view = free_flight::framing(unit_box(), 1.0f);
		auto const far = view.camera().far_plane;

		// inside the box, the near plane comes close
		view.look({}, 0.0f, 0.0f);
		auto const inside = view.camera();
		EXPECT_GT(inside.near_plane, 0.0f);
		EXPECT_LT(inside.near_plane, 0.01f);
		EXPECT_LT(inside.far_plane, far);

		// a bigger subject moves the far plane
		AABB bigger{};
		bigger.add(-5.0f, -5.0f, -5.0f);
		bigger.add(5.0f, 5.0f, 5.0f);
		view.set_subject(bigger);
		EXPECT_GT(view.camera().far_plane, inside.far_plane);
	}

	TEST(free_flight, field_of_view_reaches_the_camera) {
		free_flight view{};
		EXPECT_EQ(doom_fov_y(), view.fov_y());

		auto const wide = math::radians{pi / 2.0};
		view.set_fov_y(wide);
		EXPECT_EQ(wide, view.fov_y());
		EXPECT_EQ(wide, view.camera().fov_y);
	}
}  // namespace pyxel::testing
