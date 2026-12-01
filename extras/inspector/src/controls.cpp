// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include "controls.hpp"

#include <numbers>

namespace inspector {
	orbit_speeds default_orbit_speeds() noexcept {
		return {
		    .turn_per_second = std::numbers::pi_v<float> / 2.0f,
		    .turn_per_window = std::numbers::pi_v<float>,
		    .zoom_per_second = 1.5f,
		    .zoom_per_notch = 0.15f,
		    .truck_per_second = 1.0f,
		};
	}

	void add_menu_mappings(pyxel::input::bindings& input) {
		using namespace pyxel::input;

		input.add_cmd_mappings(cmd::open_model, modifier::ctrl + key::o);
		input.add_cmd_mappings(cmd::reload, key::f5);
	}

	void add_camera_mappings(pyxel::input::bindings& input) {
		using namespace pyxel::input;

		// the table in docs/cameras.md, row by row: keyboard, mouse, gamepad;
		// the mouse drags the model, so it moves the camera the other way
		// than the keys and the sticks
		input.add_cmd_mappings(cmd::turn_clockwise, key::right, mouse_button::left + mouse_move::left,
		                       +gamepad_axis::left_x);
		input.add_cmd_mappings(cmd::turn_counter_clockwise, key::left, mouse_button::left + mouse_move::right,
		                       -gamepad_axis::left_x);
		input.add_cmd_mappings(cmd::turn_up, key::up, mouse_button::left + mouse_move::down, +gamepad_axis::left_y);
		input.add_cmd_mappings(cmd::turn_down, key::down, mouse_button::left + mouse_move::up, -gamepad_axis::left_y);
		input.add_cmd_mappings(cmd::zoom_in, key::home, mouse_wheel::up, +gamepad_axis::left_trigger);
		input.add_cmd_mappings(cmd::zoom_out, key::end, mouse_wheel::down, +gamepad_axis::right_trigger);
		input.add_cmd_mappings(cmd::truck_up, key::w, mouse_button::right + mouse_move::down, +gamepad_axis::right_y);
		input.add_cmd_mappings(cmd::truck_left, key::a, mouse_button::right + mouse_move::right,
		                       -gamepad_axis::right_x);
		input.add_cmd_mappings(cmd::truck_down, key::s, mouse_button::right + mouse_move::up, -gamepad_axis::right_y);
		input.add_cmd_mappings(cmd::truck_right, key::d, mouse_button::right + mouse_move::left,
		                       +gamepad_axis::right_x);
		input.add_cmd_mappings(cmd::center_camera, key::c, mouse_button::middle, gamepad_button::left_stick);
		input.add_cmd_mappings(cmd::activate_object, key::e, key::enter, mouse_double_click{mouse_button::left},
		                       gamepad_button::west);
		input.add_cmd_mappings(cmd::show_options, key::q, mouse_double_click{mouse_button::right},
		                       gamepad_button::start);
	}
}  // namespace inspector
