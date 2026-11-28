// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gtest/gtest.h>
#include <cmath>
#include <pyxel/camera.hpp>
#include <pyxel/math/glm.hpp>
#include <pyxel/sun.hpp>

#ifdef __GNUC__
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wnull-dereference"
#endif
#include <glm/gtc/matrix_transform.hpp>
#ifdef __GNUC__
#pragma GCC diagnostic pop
#endif

namespace pyxel::testing {
	namespace {
		void expect_near(glm::vec3 const& actual, glm::vec3 const& expected) {
			EXPECT_NEAR(actual.x, expected.x, 1e-5f);
			EXPECT_NEAR(actual.y, expected.y, 1e-5f);
			EXPECT_NEAR(actual.z, expected.z, 1e-5f);
		}

		glm::vec3 apply(glm::mat4 const& matrix, glm::dvec3 const& dir) {
			return glm::vec3{matrix * glm::vec4{glm::vec3{dir}, 0.0f}};
		}

		TEST(sun, defaults) {
			sun const s{};
			EXPECT_EQ(s.light.type, gfx::light_type::directional);
			EXPECT_EQ(s.light.name, "sun");
			EXPECT_NEAR(glm::length(s.towards), 1.0f, 1e-6f);
			expect_near(s.towards, glm::normalize(glm::vec3{1.0f, 4.0f, 3.0f}));
		}

		TEST(sun, left_of_and_above_the_camera) {
			AABB const box{.min = {-1, -1, -1}, .max = {1, 1, 1}};
			auto const cam = camera::framing(box, 16.0f / 9.0f);
			auto const back = glm::normalize(cam.eye - cam.target);
			auto const right = glm::normalize(glm::cross(-back, cam.up));

			sun const s{};
			EXPECT_LT(glm::dot(s.towards, right), 0.0f);
			EXPECT_GT(s.towards.y, back.y);
			EXPECT_GT(glm::dot(s.towards, back), 0.0f);
		}

		TEST(sun, three_shades_of_a_box) {
			sun const s{};
			auto const top = glm::dot(s.towards, glm::vec3{0, 1, 0});
			auto const front = glm::dot(s.towards, glm::vec3{0, 0, 1});
			auto const side = glm::dot(s.towards, glm::vec3{1, 0, 0});
			EXPECT_GT(top, front);
			EXPECT_GT(front, side);
			EXPECT_GT(side, 0.0f);
		}

		TEST(sun, direction_starts_at_the_front) {
			using namespace math::literals;
			expect_near(sun::direction(0_deg, 0_deg), {0, 0, 1});
			expect_near(sun::direction(90_deg, 0_deg), {1, 0, 0});
			expect_near(sun::direction(-90_deg, 0_deg), {-1, 0, 0});
			expect_near(sun::direction(180_deg, 0_deg), {0, 0, -1});
			expect_near(sun::direction(0_deg, 90_deg), {0, 1, 0});
			expect_near(sun::direction(0_deg, -90_deg), {0, -1, 0});
			EXPECT_NEAR(glm::length(sun::direction(37_deg, 21_deg)), 1.0f, 1e-6f);
		}

		TEST(sun, yaw_turns_as_the_model_does) {
			// glm::rotate around +Y is the right-handed turn of the model space
			using namespace math::literals;
			auto const turn = glm::rotate(glm::mat4{1.0f}, glm::radians(30.0f), glm::vec3{0, 1, 0});
			auto const level = apply(turn, glm::dvec3{0, 0, 1});
			expect_near(sun::direction(30_deg, 0_deg), level);

			auto const raised = sun::direction(0_deg, 40_deg);
			expect_near(sun::direction(30_deg, 40_deg), apply(turn, glm::dvec3{raised}));
		}

		struct placement_case {
			glm::vec3 towards{};
		};

		class sun_placement : public ::testing::TestWithParam<placement_case> {};

		TEST_P(sun_placement, shines_away_from_the_sun) {
			sun const s{.towards = GetParam().towards};
			auto const m = s.placement();
			auto const z = glm::normalize(GetParam().towards);
			expect_near(apply(m, gfx::light::direction()), -z);
		}

		TEST_P(sun_placement, rotation_only) {
			sun const s{.towards = GetParam().towards};
			auto const m = s.placement();
			auto const x = glm::vec3{m[0]};
			auto const y = glm::vec3{m[1]};
			auto const z = glm::vec3{m[2]};
			EXPECT_NEAR(glm::length(x), 1.0f, 1e-5f);
			EXPECT_NEAR(glm::length(y), 1.0f, 1e-5f);
			EXPECT_NEAR(glm::length(z), 1.0f, 1e-5f);
			EXPECT_NEAR(glm::dot(x, y), 0.0f, 1e-5f);
			EXPECT_NEAR(glm::dot(y, z), 0.0f, 1e-5f);
			EXPECT_NEAR(glm::dot(z, x), 0.0f, 1e-5f);
			// right-handed, no mirror
			EXPECT_NEAR(glm::determinant(m), 1.0f, 1e-5f);
			expect_near(glm::vec3{m[3]}, {});
		}

		TEST_P(sun_placement, local_up_above_the_horizon) {
			auto const towards = glm::normalize(GetParam().towards);
			if (std::abs(towards.y) > 0.999f) return;
			sun const s{.towards = towards};
			auto const y = glm::vec3{s.placement()[1]};
			EXPECT_GT(y.y, 0.0f);
		}

		INSTANTIATE_TEST_SUITE_P(directions,
		                         sun_placement,
		                         ::testing::Values(placement_case{sun{}.towards},
		                                           placement_case{{1, 4, 3}},
		                                           placement_case{{0, 0, 1}},
		                                           placement_case{{-1, 0.5f, -2}},
		                                           placement_case{{0, 1, 0}},
		                                           placement_case{{0, -1, 0}}));
	}  // namespace
}  // namespace pyxel::testing
