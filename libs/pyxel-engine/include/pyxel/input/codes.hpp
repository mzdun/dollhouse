// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <cstdint>
#include <type_traits>

namespace pyxel::input {
	// A key by its place on the keyboard, not by the character it types, so
	// W, A, S and D stay where they are on every layout. The backend names
	// the keys of the US layout.
	enum class key : std::uint8_t {
		unknown,
		// clang-format off
		a, b, c, d, e, f, g, h, i, j, k, l, m, n, o, p, q, r, s, t, u, v, w, x, y, z,
		digit_0, digit_1, digit_2, digit_3, digit_4, digit_5, digit_6, digit_7, digit_8, digit_9,
		f1, f2, f3, f4, f5, f6, f7, f8, f9, f10, f11, f12,
		// clang-format on
		escape,
		enter,
		tab,
		backspace,
		space,
		minus,
		equals,
		insert,
		del,
		home,
		end,
		page_up,
		page_down,
		left,
		right,
		up,
		down,
		left_shift,
		right_shift,
		left_ctrl,
		right_ctrl,
		left_alt,
		right_alt,
	};

	// the modifiers held with a key, with no difference between the left
	// and the right one
	enum class modifier : std::uint8_t {
		none = 0,
		shift = 1,
		ctrl = 2,
		alt = 4,
	};

	constexpr modifier operator|(modifier lhs, modifier rhs) noexcept {
		using U = std::underlying_type_t<modifier>;
		return static_cast<modifier>(static_cast<U>(lhs) | static_cast<U>(rhs));
	}

	enum class mouse_button : std::uint8_t { left, middle, right, x1, x2 };

	// named after the place of the button, as the labels differ between
	// the makers: south is A on Xbox, Cross on PlayStation
	enum class gamepad_button : std::uint8_t {
		south,
		east,
		west,
		north,
		back,
		guide,
		start,
		left_stick,
		right_stick,
		left_shoulder,
		right_shoulder,
		dpad_up,
		dpad_down,
		dpad_left,
		dpad_right,
	};

	// The sticks go from -1 to 1, with +X to the right and +Y up; the
	// triggers go from 0 (let go) to 1 (pressed all the way).
	enum class gamepad_axis : std::uint8_t { left_x, left_y, right_x, right_y, left_trigger, right_trigger };

	// one of the gamepads connected, for as long as it stays connected
	using gamepad_id = std::uint32_t;
}  // namespace pyxel::input
