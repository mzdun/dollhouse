// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <cstdint>
#include <pyxel/input/codes.hpp>
#include <variant>

namespace pyxel::app {
	using window_id = std::uint32_t;

	// the whole application should close (last window closed, OS logout)
	struct quit_requested {};

	// the user asked to close one window
	struct window_close_requested {
		window_id window{};
	};

	// the keys and buttons held are not seen as let go, while the window
	// has no focus
	struct window_focus_lost {
		window_id window{};
	};

	struct key_pressed {
		input::key key{};
		input::modifier modifiers{};
		// sent again by the OS, while the key is held
		bool repeat{false};
	};

	struct key_released {
		input::key key{};
	};

	struct mouse_button_pressed {
		input::mouse_button button{};
	};

	struct mouse_button_released {
		input::mouse_button button{};
	};

	// relative, in screen coordinates (see window::size()), +Y down
	struct mouse_moved {
		float dx{};
		float dy{};
	};

	// in notches of the wheel, +Y away from the user, whatever way the OS
	// is set to scroll
	struct mouse_wheel_scrolled {
		float dx{};
		float dy{};
	};

	struct gamepad_button_pressed {
		input::gamepad_id gamepad{};
		input::gamepad_button button{};
	};

	struct gamepad_button_released {
		input::gamepad_id gamepad{};
		input::gamepad_button button{};
	};

	// the new position of the axis (see input::gamepad_axis)
	struct gamepad_axis_moved {
		input::gamepad_id gamepad{};
		input::gamepad_axis axis{};
		float value{};
	};

	struct gamepad_removed {
		input::gamepad_id gamepad{};
	};

	// the engine's own events; backends translate theirs into these
	using event = std::variant<quit_requested,
	                           window_close_requested,
	                           window_focus_lost,
	                           key_pressed,
	                           key_released,
	                           mouse_button_pressed,
	                           mouse_button_released,
	                           mouse_moved,
	                           mouse_wheel_scrolled,
	                           gamepad_button_pressed,
	                           gamepad_button_released,
	                           gamepad_axis_moved,
	                           gamepad_removed>;
}  // namespace pyxel::app
