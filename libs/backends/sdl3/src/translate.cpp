// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include "translate.hpp"

#include <algorithm>

namespace pyxel::sdl3 {
	std::optional<input::key> to_key(SDL_Scancode code) noexcept {
		using input::key;
		if (code >= SDL_SCANCODE_A && code <= SDL_SCANCODE_Z)
			return static_cast<key>(static_cast<int>(key::a) + (code - SDL_SCANCODE_A));
		// SDL has 1 to 9 first, then 0
		if (code >= SDL_SCANCODE_1 && code <= SDL_SCANCODE_9)
			return static_cast<key>(static_cast<int>(key::digit_1) + (code - SDL_SCANCODE_1));
		if (code >= SDL_SCANCODE_F1 && code <= SDL_SCANCODE_F12)
			return static_cast<key>(static_cast<int>(key::f1) + (code - SDL_SCANCODE_F1));

		switch (code) {
			case SDL_SCANCODE_0:
				return key::digit_0;
			case SDL_SCANCODE_ESCAPE:
				return key::escape;
			case SDL_SCANCODE_RETURN:
				return key::enter;
			case SDL_SCANCODE_TAB:
				return key::tab;
			case SDL_SCANCODE_BACKSPACE:
				return key::backspace;
			case SDL_SCANCODE_SPACE:
				return key::space;
			case SDL_SCANCODE_MINUS:
				return key::minus;
			case SDL_SCANCODE_EQUALS:
				return key::equals;
			case SDL_SCANCODE_INSERT:
				return key::insert;
			case SDL_SCANCODE_DELETE:
				return key::del;
			case SDL_SCANCODE_HOME:
				return key::home;
			case SDL_SCANCODE_END:
				return key::end;
			case SDL_SCANCODE_PAGEUP:
				return key::page_up;
			case SDL_SCANCODE_PAGEDOWN:
				return key::page_down;
			case SDL_SCANCODE_LEFT:
				return key::left;
			case SDL_SCANCODE_RIGHT:
				return key::right;
			case SDL_SCANCODE_UP:
				return key::up;
			case SDL_SCANCODE_DOWN:
				return key::down;
			case SDL_SCANCODE_LSHIFT:
				return key::left_shift;
			case SDL_SCANCODE_RSHIFT:
				return key::right_shift;
			case SDL_SCANCODE_LCTRL:
				return key::left_ctrl;
			case SDL_SCANCODE_RCTRL:
				return key::right_ctrl;
			case SDL_SCANCODE_LALT:
				return key::left_alt;
			case SDL_SCANCODE_RALT:
				return key::right_alt;
			default:
				return std::nullopt;
		}
	}

	input::modifier to_modifiers(SDL_Keymod mods) noexcept {
		auto result = input::modifier::none;
		if (mods & SDL_KMOD_SHIFT) result = result | input::modifier::shift;
		if (mods & SDL_KMOD_CTRL) result = result | input::modifier::ctrl;
		if (mods & SDL_KMOD_ALT) result = result | input::modifier::alt;
		return result;
	}

	std::optional<input::mouse_button> to_mouse_button(Uint8 button) noexcept {
		switch (button) {
			case SDL_BUTTON_LEFT:
				return input::mouse_button::left;
			case SDL_BUTTON_MIDDLE:
				return input::mouse_button::middle;
			case SDL_BUTTON_RIGHT:
				return input::mouse_button::right;
			case SDL_BUTTON_X1:
				return input::mouse_button::x1;
			case SDL_BUTTON_X2:
				return input::mouse_button::x2;
			default:
				return std::nullopt;
		}
	}

	std::optional<input::gamepad_button> to_gamepad_button(Uint8 button) noexcept {
		using input::gamepad_button;
		switch (static_cast<SDL_GamepadButton>(button)) {
			case SDL_GAMEPAD_BUTTON_SOUTH:
				return gamepad_button::south;
			case SDL_GAMEPAD_BUTTON_EAST:
				return gamepad_button::east;
			case SDL_GAMEPAD_BUTTON_WEST:
				return gamepad_button::west;
			case SDL_GAMEPAD_BUTTON_NORTH:
				return gamepad_button::north;
			case SDL_GAMEPAD_BUTTON_BACK:
				return gamepad_button::back;
			case SDL_GAMEPAD_BUTTON_GUIDE:
				return gamepad_button::guide;
			case SDL_GAMEPAD_BUTTON_START:
				return gamepad_button::start;
			case SDL_GAMEPAD_BUTTON_LEFT_STICK:
				return gamepad_button::left_stick;
			case SDL_GAMEPAD_BUTTON_RIGHT_STICK:
				return gamepad_button::right_stick;
			case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER:
				return gamepad_button::left_shoulder;
			case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER:
				return gamepad_button::right_shoulder;
			case SDL_GAMEPAD_BUTTON_DPAD_UP:
				return gamepad_button::dpad_up;
			case SDL_GAMEPAD_BUTTON_DPAD_DOWN:
				return gamepad_button::dpad_down;
			case SDL_GAMEPAD_BUTTON_DPAD_LEFT:
				return gamepad_button::dpad_left;
			case SDL_GAMEPAD_BUTTON_DPAD_RIGHT:
				return gamepad_button::dpad_right;
			default:
				return std::nullopt;
		}
	}

	std::optional<input::gamepad_axis> to_gamepad_axis(Uint8 axis) noexcept {
		using input::gamepad_axis;
		switch (static_cast<SDL_GamepadAxis>(axis)) {
			case SDL_GAMEPAD_AXIS_LEFTX:
				return gamepad_axis::left_x;
			case SDL_GAMEPAD_AXIS_LEFTY:
				return gamepad_axis::left_y;
			case SDL_GAMEPAD_AXIS_RIGHTX:
				return gamepad_axis::right_x;
			case SDL_GAMEPAD_AXIS_RIGHTY:
				return gamepad_axis::right_y;
			case SDL_GAMEPAD_AXIS_LEFT_TRIGGER:
				return gamepad_axis::left_trigger;
			case SDL_GAMEPAD_AXIS_RIGHT_TRIGGER:
				return gamepad_axis::right_trigger;
			default:
				return std::nullopt;
		}
	}

	float to_axis_value(input::gamepad_axis axis, Sint16 value) noexcept {
		auto const scaled =
		    std::clamp(static_cast<float>(value) / static_cast<float>(SDL_JOYSTICK_AXIS_MAX), -1.0f, 1.0f);
		// SDL has +Y down on the sticks
		if (axis == input::gamepad_axis::left_y || axis == input::gamepad_axis::right_y) return -scaled;
		return scaled;
	}

	std::optional<app::event> to_input_event(SDL_Event const& event) noexcept {
		switch (event.type) {
			case SDL_EVENT_WINDOW_FOCUS_LOST:
				return app::window_focus_lost{.window = event.window.windowID};
			case SDL_EVENT_KEY_DOWN:
				if (auto const key = to_key(event.key.scancode)) {
					return app::key_pressed{
					    .key = *key, .modifiers = to_modifiers(event.key.mod), .repeat = event.key.repeat};
				}
				return std::nullopt;
			case SDL_EVENT_KEY_UP:
				if (auto const key = to_key(event.key.scancode)) return app::key_released{.key = *key};
				return std::nullopt;
			case SDL_EVENT_MOUSE_BUTTON_DOWN:
				if (auto const button = to_mouse_button(event.button.button))
					return app::mouse_button_pressed{.button = *button};
				return std::nullopt;
			case SDL_EVENT_MOUSE_BUTTON_UP:
				if (auto const button = to_mouse_button(event.button.button))
					return app::mouse_button_released{.button = *button};
				return std::nullopt;
			case SDL_EVENT_MOUSE_MOTION:
				return app::mouse_moved{.dx = event.motion.xrel, .dy = event.motion.yrel};
			case SDL_EVENT_MOUSE_WHEEL: {
				// "natural" scrolling flips the numbers, not the wheel
				auto const flip = event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -1.0f : 1.0f;
				return app::mouse_wheel_scrolled{.dx = event.wheel.x * flip, .dy = event.wheel.y * flip};
			}
			case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
				if (auto const button = to_gamepad_button(event.gbutton.button))
					return app::gamepad_button_pressed{.gamepad = event.gbutton.which, .button = *button};
				return std::nullopt;
			case SDL_EVENT_GAMEPAD_BUTTON_UP:
				if (auto const button = to_gamepad_button(event.gbutton.button))
					return app::gamepad_button_released{.gamepad = event.gbutton.which, .button = *button};
				return std::nullopt;
			case SDL_EVENT_GAMEPAD_AXIS_MOTION:
				if (auto const axis = to_gamepad_axis(event.gaxis.axis)) {
					return app::gamepad_axis_moved{
					    .gamepad = event.gaxis.which, .axis = *axis, .value = to_axis_value(*axis, event.gaxis.value)};
				}
				return std::nullopt;
			case SDL_EVENT_GAMEPAD_REMOVED:
				return app::gamepad_removed{.gamepad = event.gdevice.which};
			default:
				return std::nullopt;
		}
	}
}  // namespace pyxel::sdl3
