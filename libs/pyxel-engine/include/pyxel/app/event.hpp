// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <cstdint>
#include <pyxel/input/codes.hpp>
#include <string>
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

	struct window_focus_gained {
		window_id window{};
	};

	// the window was moved, resized, maximized, minimized or restored; its
	// state() tells where it is now
	struct window_state_changed {
		window_id window{};
	};

	// The keys are named twice. `key` is the place on the keyboard, for the
	// bindings, which stay where they are on every layout. `label` is the key
	// of the US layout typing the same character on the layout of the user,
	// for the shortcuts, so Ctrl+Z undoes on a German keyboard, too; a key
	// typing a character the US layout does not have keeps its place there.
	// The backends fill both; an event with no label (key::unknown) has it
	// the same as the key.
	struct key_pressed {
		input::key key{};
		input::modifier modifiers{};
		// sent again by the OS, while the key is held
		bool repeat{false};
		input::key label{};
	};

	// the modifiers still held, after the key is let go
	struct key_released {
		input::key key{};
		input::modifier modifiers{};
		input::key label{};
	};

	// x and y: where the pointer is, in screen coordinates (see
	// window::size()), from the top left corner of the window
	// clicks: 1 for a single click, 2 for a double click, and so on, as
	// the system counts them
	struct mouse_button_pressed {
		input::mouse_button button{};
		float x{};
		float y{};
		unsigned clicks{1};
	};

	struct mouse_button_released {
		input::mouse_button button{};
		float x{};
		float y{};
	};

	// dx and dy: relative, in screen coordinates (see window::size()), +Y
	// down; x and y: where the pointer is now, as in mouse_button_pressed
	struct mouse_moved {
		float dx{};
		float dy{};
		float x{};
		float y{};
	};

	// the pointer is outside of the window
	struct mouse_left {
		window_id window{};
	};

	// In notches of the wheel, +Y away from the user, whatever way the OS
	// is set to scroll. `flipped`: the OS is set to the "natural" scrolling,
	// so a UI scrolling its content follows the fingers with -dx and -dy.
	struct mouse_wheel_scrolled {
		float dx{};
		float dy{};
		bool flipped{false};
	};

	// the text typed, UTF-8, while the window takes text (see
	// window::text_input())
	struct text_entered {
		std::string text{};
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
	                           window_focus_gained,
	                           window_state_changed,
	                           key_pressed,
	                           key_released,
	                           mouse_button_pressed,
	                           mouse_button_released,
	                           mouse_moved,
	                           mouse_left,
	                           mouse_wheel_scrolled,
	                           text_entered,
	                           gamepad_button_pressed,
	                           gamepad_button_released,
	                           gamepad_axis_moved,
	                           gamepad_removed>;
}  // namespace pyxel::app
