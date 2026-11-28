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

		input.add_mappings(key::f5 >> cmd::reload);
	}

	void add_camera_mappings(pyxel::input::bindings& input) {
		using namespace pyxel::input;

		// the table in docs/cameras.md, row by row: keyboard, mouse, gamepad;
		// the mouse drags the model, so it moves the camera the other way
		// than the keys and the sticks
		input.add_mappings(key::right >> cmd::turn_clockwise,
		                   mouse_button::left + mouse_move::left >> cmd::turn_clockwise,
		                   +gamepad_axis::left_x >> cmd::turn_clockwise);
		input.add_mappings(key::left >> cmd::turn_counter_clockwise,
		                   mouse_button::left + mouse_move::right >> cmd::turn_counter_clockwise,
		                   -gamepad_axis::left_x >> cmd::turn_counter_clockwise);
		input.add_mappings(key::up >> cmd::turn_up, mouse_button::left + mouse_move::down >> cmd::turn_up,
		                   +gamepad_axis::left_y >> cmd::turn_up);
		input.add_mappings(key::down >> cmd::turn_down, mouse_button::left + mouse_move::up >> cmd::turn_down,
		                   -gamepad_axis::left_y >> cmd::turn_down);
		input.add_mappings(key::home >> cmd::zoom_in, mouse_wheel::up >> cmd::zoom_in,
		                   +gamepad_axis::left_trigger >> cmd::zoom_in);
		input.add_mappings(key::end >> cmd::zoom_out, mouse_wheel::down >> cmd::zoom_out,
		                   +gamepad_axis::right_trigger >> cmd::zoom_out);
		input.add_mappings(key::w >> cmd::truck_up, mouse_button::right + mouse_move::down >> cmd::truck_up,
		                   +gamepad_axis::right_y >> cmd::truck_up);
		input.add_mappings(key::a >> cmd::truck_left, mouse_button::right + mouse_move::right >> cmd::truck_left,
		                   -gamepad_axis::right_x >> cmd::truck_left);
		input.add_mappings(key::s >> cmd::truck_down, mouse_button::right + mouse_move::up >> cmd::truck_down,
		                   -gamepad_axis::right_y >> cmd::truck_down);
		input.add_mappings(key::d >> cmd::truck_right, mouse_button::right + mouse_move::left >> cmd::truck_right,
		                   +gamepad_axis::right_x >> cmd::truck_right);
		input.add_mappings(key::c >> cmd::center_camera, mouse_button::middle >> cmd::center_camera,
		                   gamepad_button::left_stick >> cmd::center_camera);
	}
}  // namespace inspector
