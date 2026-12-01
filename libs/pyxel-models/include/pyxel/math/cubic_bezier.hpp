// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <array>
#include <cstddef>

namespace pyxel::math {
	// The timing function of CSS Easing Functions Level 1: a cubic Bézier
	// curve from (0, 0) to (1, 1), with the control points (x1, y1) and
	// (x2, y2), x1 and x2 in [0, 1], so the curve has one y for every x.
	//
	// The curve is built at compile time, with a table of x(s) at even
	// steps of the curve parameter s; a call finds the s of the input in
	// the table, refines it with Newton-Raphson or, where the curve is too
	// flat for it, with bisection, and returns y(s), as Gecko does.
	class cubic_bezier {
	public:
		static constexpr size_t samples = 11;
		static constexpr double sample_step = 1.0 / static_cast<double>(samples - 1);

		constexpr cubic_bezier(double x1, double y1, double x2, double y2) noexcept
		    : x_{coefficients_of(x1, x2)}, y_{coefficients_of(y1, y2)}, linear_{x1 == y1 && x2 == y2} {
			for (size_t index = 0; index < samples; ++index)
				table_[index] = x_.at(static_cast<double>(index) * sample_step);
		}

		// y for x, with x clamped to [0, 1]
		double operator()(double x) const noexcept;

		// the curve parameter s, x(s) = x, for x in [0, 1]
		double parameter_of(double x) const noexcept;

	private:
		// a·s³ + b·s² + c·s, from the control points 0, p1, p2 and 1 of
		// one coordinate
		struct polynomial {
			double a{};
			double b{};
			double c{};

			constexpr double at(double s) const noexcept { return ((a * s + b) * s + c) * s; }
			constexpr double slope(double s) const noexcept { return (3.0 * a * s + 2.0 * b) * s + c; }
		};

		static constexpr polynomial coefficients_of(double p1, double p2) noexcept {
			auto const c = 3.0 * p1;
			auto const b = 3.0 * (p2 - p1) - c;
			return {.a = 1.0 - c - b, .b = b, .c = c};
		}

		double newton(double x, double guess) const noexcept;
		double bisect(double x, double low, double high) const noexcept;

		polynomial x_;
		polynomial y_;
		bool linear_;
		std::array<double, samples> table_{};
	};
}  // namespace pyxel::math
