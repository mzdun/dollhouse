// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <pyxel/input/bindings.hpp>

namespace house {
	namespace cmd {
		using pyxel::input::action_command;
		using pyxel::input::axis_command;

		inline constexpr action_command open_project{"open-project"};
		inline constexpr action_command reload{"reload"};
		// locks the mouse to the view, or, locked, activates the object under
		// the crosshair
		inline constexpr action_command activate_object{"activate-object"};
		inline constexpr action_command unlock_mouse{"unlock-mouse"};

		inline constexpr axis_command turn_clockwise{"turn-clockwise"};
		inline constexpr axis_command turn_counter_clockwise{"turn-counter-clockwise"};
		inline constexpr axis_command turn_up{"turn-up"};
		inline constexpr axis_command turn_down{"turn-down"};
		inline constexpr axis_command zoom_in{"zoom-in"};
		inline constexpr axis_command zoom_out{"zoom-out"};
		inline constexpr axis_command truck_forward{"truck-forward"};
		inline constexpr axis_command truck_left{"truck-left"};
		inline constexpr axis_command truck_back{"truck-back"};
		inline constexpr axis_command truck_right{"truck-right"};
	}  // namespace cmd

	// how fast the free-flying camera goes
	struct flight_speeds {
		// radians for a second of a key held, or a stick pushed all the way;
		// the locked mouse turns the view by how far it moves, so it has no
		// speed of its own
		float turn_per_second{};
		// meters for a second of a key held, or a trigger pressed all the
		// way, and for a notch of the wheel
		float zoom_per_second{};
		float zoom_per_notch{};
		// meters for a second of a key held, or a stick pushed all the way
		float truck_per_second{};
	};

	flight_speeds default_flight_speeds() noexcept;

	// the shortcuts of the menu: Ctrl+O to open a project, F5 to reload it
	void add_menu_mappings(pyxel::input::bindings& input);
	// the mappings of Free-flying camera (Dollhouse) in docs/cameras.md: a
	// click locks the mouse to the view, Esc lets it go; locked, the click,
	// Enter and the south button activate the object under the crosshair
	void add_camera_mappings(pyxel::input::bindings& input);
}  // namespace house
