// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <algorithm>
#include <cmath>
#include <pyxel/math/cubic_bezier.hpp>

namespace pyxel::math {
	namespace {
		// the numbers of Gecko's nsSMILKeySpline
		constexpr int newton_iterations = 4;
		constexpr double newton_min_slope = 0.02;
		constexpr double bisection_precision = 1e-7;
		constexpr int bisection_iterations = 10;
	}  // namespace

	double cubic_bezier::operator()(double x) const noexcept {
		x = std::clamp(x, 0.0, 1.0);
		if (linear_ || x == 0.0 || x == 1.0) return x;
		return y_.at(parameter_of(x));
	}

	double cubic_bezier::parameter_of(double x) const noexcept {
		// the last sample at or before x, never the last one of the table
		size_t index = 0;
		while (index + 2 < samples && table_[index + 1] <= x)
			++index;

		auto const low = static_cast<double>(index) * sample_step;
		auto const width = table_[index + 1] - table_[index];
		auto const guess = width > 0.0 ? low + (x - table_[index]) / width * sample_step : low;

		auto const slope = x_.slope(guess);
		if (slope >= newton_min_slope) return newton(x, guess);
		if (slope == 0.0) return guess;
		return bisect(x, low, low + sample_step);
	}

	double cubic_bezier::newton(double x, double guess) const noexcept {
		for (int iteration = 0; iteration < newton_iterations; ++iteration) {
			auto const slope = x_.slope(guess);
			if (slope == 0.0) break;
			guess -= (x_.at(guess) - x) / slope;
		}
		return guess;
	}

	double cubic_bezier::bisect(double x, double low, double high) const noexcept {
		auto middle = low;
		for (int iteration = 0; iteration < bisection_iterations; ++iteration) {
			middle = low + (high - low) / 2.0;
			auto const error = x_.at(middle) - x;
			if (std::abs(error) <= bisection_precision) break;
			if (error > 0.0)
				high = middle;
			else
				low = middle;
		}
		return middle;
	}
}  // namespace pyxel::math
