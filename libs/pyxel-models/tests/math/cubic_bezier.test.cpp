// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gtest/gtest.h>
#include <pyxel/math/cubic_bezier.hpp>

namespace pyxel::math::testing {
	namespace {
		constexpr cubic_bezier ease{0.25, 0.1, 0.25, 1.0};
		constexpr cubic_bezier ease_in{0.42, 0.0, 1.0, 1.0};
		constexpr cubic_bezier ease_out{0.0, 0.0, 0.58, 1.0};
		constexpr cubic_bezier ease_in_out{0.42, 0.0, 0.58, 1.0};
		constexpr cubic_bezier linear{0.0, 0.0, 1.0, 1.0};

		// x(s) and y(s) of the curve, written out as in the definition
		double coordinate(double p1, double p2, double s) {
			auto const r = 1.0 - s;
			return 3.0 * r * r * s * p1 + 3.0 * r * s * s * p2 + s * s * s;
		}
	}  // namespace

	TEST(math_cubic_bezier, ends_and_clamping) {
		for (auto const* curve : {&ease, &ease_in, &ease_out, &ease_in_out, &linear}) {
			EXPECT_EQ((*curve)(0.0), 0.0);
			EXPECT_EQ((*curve)(1.0), 1.0);
			EXPECT_EQ((*curve)(-0.5), 0.0);
			EXPECT_EQ((*curve)(1.5), 1.0);
		}
	}

	TEST(math_cubic_bezier, linear_is_the_identity) {
		for (auto const x : {0.1, 0.25, 0.5, 0.75, 0.9})
			EXPECT_EQ(linear(x), x);
		// any curve with both control points on the diagonal
		EXPECT_EQ((cubic_bezier{0.3, 0.3, 0.6, 0.6})(0.4), 0.4);
	}

	TEST(math_cubic_bezier, known_values) {
		EXPECT_NEAR(ease(0.5), 0.8024033877399112, 1e-6);
		EXPECT_NEAR(ease_in_out(0.5), 0.5, 1e-6);
		// symmetric around the middle
		EXPECT_NEAR(ease_in_out(0.2) + ease_in_out(0.8), 1.0, 1e-6);
		// ease-in and ease-out mirror each other
		EXPECT_NEAR(ease_in(0.3) + ease_out(0.7), 1.0, 1e-6);
	}

	TEST(math_cubic_bezier, parameter_solves_the_x_of_the_curve) {
		// ease-in is flat at its start, where the solver bisects; the others
		// go through Newton-Raphson
		for (auto const* curve : {&ease, &ease_in, &ease_out, &ease_in_out}) {
			for (int step = 1; step < 100; ++step) {
				auto const x = step / 100.0;
				auto const s = curve->parameter_of(x);
				EXPECT_GE(s, 0.0);
				EXPECT_LE(s, 1.0);
				if (curve == &ease)
					EXPECT_NEAR(coordinate(0.25, 0.25, s), x, 1e-6) << "x = " << x;
				else if (curve == &ease_in)
					EXPECT_NEAR(coordinate(0.42, 1.0, s), x, 1e-6) << "x = " << x;
				else if (curve == &ease_out)
					EXPECT_NEAR(coordinate(0.0, 0.58, s), x, 1e-6) << "x = " << x;
				else
					EXPECT_NEAR(coordinate(0.42, 0.58, s), x, 1e-6) << "x = " << x;
			}
		}
	}

	TEST(math_cubic_bezier, monotonic) {
		for (auto const* curve : {&ease, &ease_in, &ease_out, &ease_in_out}) {
			double last = 0.0;
			for (int step = 1; step <= 1000; ++step) {
				auto const y = (*curve)(step / 1000.0);
				EXPECT_GE(y, last - 1e-9);
				last = y;
			}
		}
	}

	TEST(math_cubic_bezier, flat_start_is_bisected) {
		// x'(0) = 3·x1 = 0 and x'(s) stays under the Newton slope near 0
		constexpr cubic_bezier flat{0.0, 0.5, 0.0, 0.5};
		auto const s = flat.parameter_of(0.0001);
		EXPECT_NEAR(coordinate(0.0, 0.0, s), 0.0001, 1e-6);
	}
}  // namespace pyxel::math::testing
