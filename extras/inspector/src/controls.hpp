// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <pyxel/input/bindings.hpp>

namespace inspector {
	namespace cmd {
		using pyxel::input::action_command;
		using pyxel::input::axis_command;

		inline constexpr action_command open_model{"open-model"};
		inline constexpr action_command reload{"reload"};
		inline constexpr action_command center_camera{"center-camera"};
		inline constexpr action_command activate_object{"activate-object"};
		inline constexpr action_command show_options{"show-options"};

		inline constexpr axis_command turn_clockwise{"turn-clockwise"};
		inline constexpr axis_command turn_counter_clockwise{"turn-counter-clockwise"};
		inline constexpr axis_command turn_up{"turn-up"};
		inline constexpr axis_command turn_down{"turn-down"};
		inline constexpr axis_command zoom_in{"zoom-in"};
		inline constexpr axis_command zoom_out{"zoom-out"};
		inline constexpr axis_command truck_up{"truck-up"};
		inline constexpr axis_command truck_left{"truck-left"};
		inline constexpr axis_command truck_down{"truck-down"};
		inline constexpr axis_command truck_right{"truck-right"};
	}  // namespace cmd

	// how fast the orbiting camera goes
	struct orbit_speeds {
		// radians for a second of a key held, or a stick pushed all the way
		float turn_per_second{};
		// radians for a move of the mouse across the whole height of the
		// window
		float turn_per_window{};
		// e^zoom for a second of a key held, or a trigger pressed all the way
		float zoom_per_second{};
		float zoom_per_notch{};
		// distances to the origin, for a second of a key held, or a stick
		// pushed all the way
		float truck_per_second{};
	};

	// the defaults; a mouse drag of a truck moves the origin with the
	// pointer, so it has no speed of its own
	orbit_speeds default_orbit_speeds() noexcept;

	// the shortcuts of the menu: Ctrl+O to open a model, F5 to reload it
	void add_menu_mappings(pyxel::input::bindings& input);
	// the mappings of Orbiting camera (Inspector) in docs/cameras.md
	void add_camera_mappings(pyxel::input::bindings& input);
}  // namespace inspector
