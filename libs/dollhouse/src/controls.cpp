// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include "controls.hpp"

#include <numbers>

namespace house {
	flight_speeds default_flight_speeds() noexcept {
		return {
		    .turn_per_second = std::numbers::pi_v<float> / 2.0f,
		    .zoom_per_second = 2.0f,
		    .zoom_per_notch = 0.25f,
		    .truck_per_second = 2.0f,
		};
	}

	void add_menu_mappings(pyxel::input::bindings& input) {
		using namespace pyxel::input;

		input.add_cmd_mappings(cmd::open_project, modifier::ctrl + key::o);
		input.add_cmd_mappings(cmd::reload, key::f5);
	}

	void add_camera_mappings(pyxel::input::bindings& input) {
		using namespace pyxel::input;

		// a click on the view locks the mouse to it, and the next ones
		// activate what the crosshair is on; the clicks on the UI stay with
		// the UI
		input.add_cmd_mappings(cmd::activate_object, mouse_button::left, key::enter, gamepad_button::south);
		input.add_cmd_mappings(cmd::unlock_mouse, key::escape);

		// the table in docs/cameras.md, row by row: keyboard, mouse, gamepad;
		// the locked mouse looks around, as the sticks do, which need no
		// lock of their own
		input.add_cmd_mappings(cmd::turn_clockwise, key::right, mouse_look::right, +gamepad_axis::right_x);
		input.add_cmd_mappings(cmd::turn_counter_clockwise, key::left, mouse_look::left, -gamepad_axis::right_x);
		input.add_cmd_mappings(cmd::turn_up, key::up, mouse_look::up, +gamepad_axis::right_y);
		input.add_cmd_mappings(cmd::turn_down, key::down, mouse_look::down, -gamepad_axis::right_y);
		// as in the Inspector
		input.add_cmd_mappings(cmd::zoom_in, key::home, mouse_wheel::up, +gamepad_axis::left_trigger);
		input.add_cmd_mappings(cmd::zoom_out, key::end, mouse_wheel::down, +gamepad_axis::right_trigger);
		input.add_cmd_mappings(cmd::truck_forward, key::w, +gamepad_axis::left_y);
		input.add_cmd_mappings(cmd::truck_left, key::a, -gamepad_axis::left_x);
		input.add_cmd_mappings(cmd::truck_back, key::s, -gamepad_axis::left_y);
		input.add_cmd_mappings(cmd::truck_right, key::d, +gamepad_axis::left_x);
	}
}  // namespace house
