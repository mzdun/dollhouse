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
		if (code >= SDL_SCANCODE_F13 && code <= SDL_SCANCODE_F24)
			return static_cast<key>(static_cast<int>(key::f13) + (code - SDL_SCANCODE_F13));
		// the keypad, too, has 1 to 9 first, then 0
		if (code >= SDL_SCANCODE_KP_1 && code <= SDL_SCANCODE_KP_9)
			return static_cast<key>(static_cast<int>(key::keypad_1) + (code - SDL_SCANCODE_KP_1));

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
			case SDL_SCANCODE_GRAVE:
				return key::grave;
			case SDL_SCANCODE_LEFTBRACKET:
				return key::left_bracket;
			case SDL_SCANCODE_RIGHTBRACKET:
				return key::right_bracket;
			case SDL_SCANCODE_BACKSLASH:
				return key::backslash;
			case SDL_SCANCODE_SEMICOLON:
				return key::semicolon;
			case SDL_SCANCODE_APOSTROPHE:
				return key::apostrophe;
			case SDL_SCANCODE_COMMA:
				return key::comma;
			case SDL_SCANCODE_PERIOD:
				return key::period;
			case SDL_SCANCODE_SLASH:
				return key::slash;
			case SDL_SCANCODE_NONUSBACKSLASH:
				return key::non_us_backslash;
			case SDL_SCANCODE_CAPSLOCK:
				return key::caps_lock;
			case SDL_SCANCODE_SCROLLLOCK:
				return key::scroll_lock;
			case SDL_SCANCODE_NUMLOCKCLEAR:
				return key::num_lock;
			case SDL_SCANCODE_PRINTSCREEN:
				return key::print_screen;
			case SDL_SCANCODE_PAUSE:
				return key::pause;
			case SDL_SCANCODE_APPLICATION:
				return key::menu;
			case SDL_SCANCODE_LGUI:
				return key::left_super;
			case SDL_SCANCODE_RGUI:
				return key::right_super;
			case SDL_SCANCODE_KP_0:
				return key::keypad_0;
			case SDL_SCANCODE_KP_PERIOD:
				return key::keypad_period;
			case SDL_SCANCODE_KP_DIVIDE:
				return key::keypad_divide;
			case SDL_SCANCODE_KP_MULTIPLY:
				return key::keypad_multiply;
			case SDL_SCANCODE_KP_MINUS:
				return key::keypad_minus;
			case SDL_SCANCODE_KP_PLUS:
				return key::keypad_plus;
			case SDL_SCANCODE_KP_ENTER:
				return key::keypad_enter;
			case SDL_SCANCODE_KP_EQUALS:
				return key::keypad_equals;
			default:
				return std::nullopt;
		}
	}

	input::key to_label(SDL_Keycode code, input::key place) noexcept {
		using input::key;
		// the keys typing no character have their scancode in the keycode
		if (code & SDLK_SCANCODE_MASK)
			return to_key(static_cast<SDL_Scancode>(code & ~SDLK_SCANCODE_MASK)).value_or(place);
		if (code >= SDLK_A && code <= SDLK_Z) return static_cast<key>(static_cast<int>(key::a) + (code - SDLK_A));
		if (code >= SDLK_1 && code <= SDLK_9) return static_cast<key>(static_cast<int>(key::digit_1) + (code - SDLK_1));

		switch (code) {
			case SDLK_0:
				return key::digit_0;
			case SDLK_ESCAPE:
				return key::escape;
			case SDLK_RETURN:
				return key::enter;
			case SDLK_TAB:
				return key::tab;
			case SDLK_BACKSPACE:
				return key::backspace;
			case SDLK_SPACE:
				return key::space;
			case SDLK_DELETE:
				return key::del;
			case SDLK_MINUS:
				return key::minus;
			case SDLK_EQUALS:
				return key::equals;
			case SDLK_GRAVE:
				return key::grave;
			case SDLK_LEFTBRACKET:
				return key::left_bracket;
			case SDLK_RIGHTBRACKET:
				return key::right_bracket;
			case SDLK_BACKSLASH:
				return key::backslash;
			case SDLK_SEMICOLON:
				return key::semicolon;
			case SDLK_APOSTROPHE:
				return key::apostrophe;
			case SDLK_COMMA:
				return key::comma;
			case SDLK_PERIOD:
				return key::period;
			case SDLK_SLASH:
				return key::slash;
			default:
				return place;
		}
	}

	input::modifier to_modifiers(SDL_Keymod mods, bool right_alt_is_alt_gr) noexcept {
		auto const alt = right_alt_is_alt_gr ? SDL_KMOD_LALT : SDL_KMOD_ALT;
		auto const alt_gr = right_alt_is_alt_gr ? (SDL_KMOD_MODE | SDL_KMOD_RALT) : SDL_KMOD_MODE;

		auto result = input::modifier::none;
		if (mods & SDL_KMOD_SHIFT) result = result | input::modifier::shift;
		if (mods & SDL_KMOD_CTRL) result = result | input::modifier::ctrl;
		if (mods & alt) result = result | input::modifier::alt;
		if (mods & SDL_KMOD_GUI) result = result | input::modifier::super;
		if (mods & alt_gr) result = result | input::modifier::alt_gr;
		return result;
	}

	bool layout_has_alt_gr() noexcept {
		// the keys typing characters: the letters, the digits and the
		// punctuation, up to the slash, and the key of the ISO keyboards
		auto const types_with_alt_gr = [](SDL_Scancode code) {
			auto const key = SDL_GetKeyFromScancode(code, SDL_KMOD_MODE, false);
			return key != SDLK_UNKNOWN && !(key & SDLK_SCANCODE_MASK);
		};
		for (int code = SDL_SCANCODE_A; code <= SDL_SCANCODE_SLASH; ++code) {
			if (types_with_alt_gr(static_cast<SDL_Scancode>(code))) return true;
		}
		return types_with_alt_gr(SDL_SCANCODE_NONUSBACKSLASH);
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

	void follow_window_state(app::window_state& state, SDL_WindowEvent const& event, SDL_WindowFlags flags) noexcept {
		auto const hidden_area = SDL_WINDOW_MINIMIZED | SDL_WINDOW_FULLSCREEN;
		auto const maximized = (flags & SDL_WINDOW_MAXIMIZED) != 0;
		// the size of the maximized window comes after its place
		auto const area = [&]() -> app::rect* {
			if (flags & hidden_area) return nullptr;
			if (!maximized) return &state.normal;
			if (!state.maximized) state.maximized.emplace();
			return &*state.maximized;
		};

		switch (event.type) {
			case SDL_EVENT_WINDOW_MOVED:
				if (auto* rect = area()) {
					rect->x = event.data1;
					rect->y = event.data2;
				}
				break;
			case SDL_EVENT_WINDOW_RESIZED:
				if (auto* rect = area()) {
					rect->width = event.data1;
					rect->height = event.data2;
				}
				break;
			case SDL_EVENT_WINDOW_MAXIMIZED:
			case SDL_EVENT_WINDOW_MINIMIZED:
			case SDL_EVENT_WINDOW_RESTORED:
				state.mode = maximized && !(flags & SDL_WINDOW_MINIMIZED) ? app::window_mode::maximized
				                                                          : app::window_mode::normal;
				break;
			default:
				break;
		}
	}

	std::optional<app::event> to_input_event(SDL_Event const& event, bool right_alt_is_alt_gr) noexcept {
		auto const modifiers = [&] { return to_modifiers(event.key.mod, right_alt_is_alt_gr); };
		switch (event.type) {
			case SDL_EVENT_WINDOW_FOCUS_LOST:
				return app::window_focus_lost{.window = event.window.windowID};
			case SDL_EVENT_WINDOW_FOCUS_GAINED:
				return app::window_focus_gained{.window = event.window.windowID};
			case SDL_EVENT_WINDOW_MOUSE_LEAVE:
				return app::mouse_left{.window = event.window.windowID};
			case SDL_EVENT_WINDOW_MOVED:
			case SDL_EVENT_WINDOW_RESIZED:
			case SDL_EVENT_WINDOW_MAXIMIZED:
			case SDL_EVENT_WINDOW_MINIMIZED:
			case SDL_EVENT_WINDOW_RESTORED:
				return app::window_state_changed{.window = event.window.windowID};
			case SDL_EVENT_KEY_DOWN:
				if (auto const key = to_key(event.key.scancode)) {
					return app::key_pressed{.key = *key,
					                        .modifiers = modifiers(),
					                        .repeat = event.key.repeat,
					                        .label = to_label(event.key.key, *key)};
				}
				return std::nullopt;
			case SDL_EVENT_KEY_UP:
				if (auto const key = to_key(event.key.scancode)) {
					return app::key_released{
					    .key = *key, .modifiers = modifiers(), .label = to_label(event.key.key, *key)};
				}
				return std::nullopt;
			case SDL_EVENT_MOUSE_BUTTON_DOWN:
				if (auto const button = to_mouse_button(event.button.button))
					return app::mouse_button_pressed{
					    .button = *button, .x = event.button.x, .y = event.button.y, .clicks = event.button.clicks};
				return std::nullopt;
			case SDL_EVENT_MOUSE_BUTTON_UP:
				if (auto const button = to_mouse_button(event.button.button))
					return app::mouse_button_released{.button = *button, .x = event.button.x, .y = event.button.y};
				return std::nullopt;
			case SDL_EVENT_MOUSE_MOTION:
				return app::mouse_moved{
				    .dx = event.motion.xrel, .dy = event.motion.yrel, .x = event.motion.x, .y = event.motion.y};
			case SDL_EVENT_MOUSE_WHEEL: {
				// "natural" scrolling flips the numbers, not the wheel
				auto const flipped = event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED;
				auto const flip = flipped ? -1.0f : 1.0f;
				return app::mouse_wheel_scrolled{
				    .dx = event.wheel.x * flip, .dy = event.wheel.y * flip, .flipped = flipped};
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
