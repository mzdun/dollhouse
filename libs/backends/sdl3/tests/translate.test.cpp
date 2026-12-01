// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include "translate.hpp"

#include <gtest/gtest.h>
#include <variant>

namespace pyxel::sdl3::testing {
	using input::key;

	TEST(translate, keys_by_place) {
		EXPECT_EQ(to_key(SDL_SCANCODE_A), key::a);
		EXPECT_EQ(to_key(SDL_SCANCODE_W), key::w);
		EXPECT_EQ(to_key(SDL_SCANCODE_Z), key::z);
		EXPECT_EQ(to_key(SDL_SCANCODE_1), key::digit_1);
		EXPECT_EQ(to_key(SDL_SCANCODE_9), key::digit_9);
		EXPECT_EQ(to_key(SDL_SCANCODE_0), key::digit_0);
		EXPECT_EQ(to_key(SDL_SCANCODE_F5), key::f5);
		EXPECT_EQ(to_key(SDL_SCANCODE_F12), key::f12);
		EXPECT_EQ(to_key(SDL_SCANCODE_HOME), key::home);
		EXPECT_EQ(to_key(SDL_SCANCODE_END), key::end);
		EXPECT_EQ(to_key(SDL_SCANCODE_UP), key::up);
		EXPECT_EQ(to_key(SDL_SCANCODE_RALT), key::right_alt);
		EXPECT_EQ(to_key(SDL_SCANCODE_F13), key::f13);
		EXPECT_EQ(to_key(SDL_SCANCODE_F24), key::f24);
		EXPECT_EQ(to_key(SDL_SCANCODE_KP_1), key::keypad_1);
		EXPECT_EQ(to_key(SDL_SCANCODE_KP_9), key::keypad_9);
		EXPECT_EQ(to_key(SDL_SCANCODE_KP_0), key::keypad_0);
		EXPECT_EQ(to_key(SDL_SCANCODE_KP_ENTER), key::keypad_enter);
		EXPECT_EQ(to_key(SDL_SCANCODE_GRAVE), key::grave);
		EXPECT_EQ(to_key(SDL_SCANCODE_SLASH), key::slash);
		EXPECT_EQ(to_key(SDL_SCANCODE_RGUI), key::right_super);
		EXPECT_EQ(to_key(SDL_SCANCODE_MUTE), std::nullopt);
	}

	TEST(translate, labels_from_the_layout) {
		// Z on a German keyboard, where the US layout has Y
		EXPECT_EQ(to_label(SDLK_Z, key::y), key::z);
		// A on a French keyboard, where the US layout has Q
		EXPECT_EQ(to_label(SDLK_A, key::q), key::a);
		EXPECT_EQ(to_label(SDLK_7, key::digit_7), key::digit_7);
		EXPECT_EQ(to_label(SDLK_SEMICOLON, key::comma), key::semicolon);
		// the keys typing no character
		EXPECT_EQ(to_label(SDLK_LEFT, key::left), key::left);
		EXPECT_EQ(to_label(SDLK_KP_5, key::keypad_5), key::keypad_5);
		EXPECT_EQ(to_label(SDLK_RETURN, key::enter), key::enter);
		// a character the US layout does not have: the place stays
		EXPECT_EQ(to_label(0x0444, key::a), key::a);  // Cyrillic ef
		EXPECT_EQ(to_label(SDLK_MUTE, key::unknown), key::unknown);
	}

	TEST(translate, modifiers_of_either_side) {
		EXPECT_EQ(to_modifiers(SDL_KMOD_NONE), input::modifier::none);
		EXPECT_EQ(to_modifiers(SDL_KMOD_RSHIFT), input::modifier::shift);
		EXPECT_EQ(to_modifiers(static_cast<SDL_Keymod>(SDL_KMOD_LCTRL | SDL_KMOD_RALT | SDL_KMOD_NUM)),
		          input::modifier::ctrl | input::modifier::alt);
		EXPECT_EQ(to_modifiers(SDL_KMOD_LGUI), input::modifier::super);
	}

	TEST(translate, alt_gr) {
		using input::modifier;
		// Linux: the level 3 shift
		EXPECT_EQ(to_modifiers(SDL_KMOD_MODE), modifier::alt_gr);
		// Windows: the right Alt, on a layout with AltGr...
		EXPECT_EQ(to_modifiers(SDL_KMOD_RALT, true), modifier::alt_gr);
		EXPECT_EQ(to_modifiers(static_cast<SDL_Keymod>(SDL_KMOD_LALT | SDL_KMOD_RALT), true),
		          modifier::alt | modifier::alt_gr);
		EXPECT_EQ(to_modifiers(SDL_KMOD_LALT, true), modifier::alt);
		// ...and the plain Alt on the others
		EXPECT_EQ(to_modifiers(SDL_KMOD_RALT, false), modifier::alt);
	}

	TEST(translate, sticks_have_y_up) {
		EXPECT_FLOAT_EQ(to_axis_value(input::gamepad_axis::left_x, SDL_JOYSTICK_AXIS_MAX), 1.0f);
		EXPECT_FLOAT_EQ(to_axis_value(input::gamepad_axis::left_x, SDL_JOYSTICK_AXIS_MIN), -1.0f);
		EXPECT_FLOAT_EQ(to_axis_value(input::gamepad_axis::right_y, SDL_JOYSTICK_AXIS_MIN), 1.0f);
		EXPECT_FLOAT_EQ(to_axis_value(input::gamepad_axis::left_trigger, SDL_JOYSTICK_AXIS_MAX), 1.0f);
	}

	TEST(translate, key_event) {
		SDL_Event event{};
		event.type = SDL_EVENT_KEY_DOWN;
		event.key.scancode = SDL_SCANCODE_D;
		event.key.key = SDLK_E;
		event.key.mod = SDL_KMOD_LSHIFT;
		event.key.repeat = true;

		auto const translated = to_input_event(event);
		ASSERT_TRUE(translated);
		auto const* pressed = std::get_if<app::key_pressed>(&*translated);
		ASSERT_NE(pressed, nullptr);
		EXPECT_EQ(pressed->key, key::d);
		EXPECT_EQ(pressed->modifiers, input::modifier::shift);
		EXPECT_TRUE(pressed->repeat);
		EXPECT_EQ(pressed->label, key::e);

		event.type = SDL_EVENT_KEY_UP;
		event.key.mod = SDL_KMOD_LCTRL;
		auto const up = to_input_event(event);
		ASSERT_TRUE(up);
		auto const* released = std::get_if<app::key_released>(&*up);
		ASSERT_NE(released, nullptr);
		EXPECT_EQ(released->key, key::d);
		EXPECT_EQ(released->modifiers, input::modifier::ctrl);
		EXPECT_EQ(released->label, key::e);

		event.key.scancode = SDL_SCANCODE_MUTE;
		EXPECT_FALSE(to_input_event(event));
	}

	TEST(translate, mouse_events_know_where_the_pointer_is) {
		SDL_Event event{};
		event.type = SDL_EVENT_MOUSE_MOTION;
		event.motion.x = 100.5f;
		event.motion.y = 20.0f;
		event.motion.xrel = 3.0f;
		event.motion.yrel = -1.0f;
		auto const moved = to_input_event(event);
		ASSERT_TRUE(moved);
		ASSERT_TRUE(std::holds_alternative<app::mouse_moved>(*moved));
		auto const& motion = std::get<app::mouse_moved>(*moved);
		EXPECT_FLOAT_EQ(motion.dx, 3.0f);
		EXPECT_FLOAT_EQ(motion.dy, -1.0f);
		EXPECT_FLOAT_EQ(motion.x, 100.5f);
		EXPECT_FLOAT_EQ(motion.y, 20.0f);

		event = {};
		event.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
		event.button.button = SDL_BUTTON_RIGHT;
		event.button.x = 7.0f;
		event.button.y = 8.0f;
		event.button.clicks = 2;
		auto const pressed = to_input_event(event);
		ASSERT_TRUE(pressed);
		ASSERT_TRUE(std::holds_alternative<app::mouse_button_pressed>(*pressed));
		auto const& button = std::get<app::mouse_button_pressed>(*pressed);
		EXPECT_EQ(button.button, input::mouse_button::right);
		EXPECT_FLOAT_EQ(button.x, 7.0f);
		EXPECT_FLOAT_EQ(button.y, 8.0f);
		EXPECT_EQ(button.clicks, 2u);
	}

	TEST(translate, window_events) {
		SDL_Event event{};
		event.window.windowID = 5;

		event.type = SDL_EVENT_WINDOW_FOCUS_GAINED;
		auto translated = to_input_event(event);
		ASSERT_TRUE(translated);
		ASSERT_TRUE(std::holds_alternative<app::window_focus_gained>(*translated));
		EXPECT_EQ(std::get<app::window_focus_gained>(*translated).window, 5u);

		event.type = SDL_EVENT_WINDOW_MOUSE_LEAVE;
		translated = to_input_event(event);
		ASSERT_TRUE(translated);
		ASSERT_TRUE(std::holds_alternative<app::mouse_left>(*translated));
		EXPECT_EQ(std::get<app::mouse_left>(*translated).window, 5u);
	}

	TEST(translate, flipped_wheel_turns_back) {
		SDL_Event event{};
		event.type = SDL_EVENT_MOUSE_WHEEL;
		event.wheel.y = -1.0f;
		event.wheel.direction = SDL_MOUSEWHEEL_FLIPPED;

		auto const translated = to_input_event(event);
		ASSERT_TRUE(translated);
		auto const* scrolled = std::get_if<app::mouse_wheel_scrolled>(&*translated);
		ASSERT_NE(scrolled, nullptr);
		EXPECT_FLOAT_EQ(scrolled->dy, 1.0f);
		EXPECT_TRUE(scrolled->flipped);
	}

	TEST(translate, gamepad_axis_event) {
		SDL_Event event{};
		event.type = SDL_EVENT_GAMEPAD_AXIS_MOTION;
		event.gaxis.which = 3;
		event.gaxis.axis = SDL_GAMEPAD_AXIS_LEFTY;
		event.gaxis.value = SDL_JOYSTICK_AXIS_MIN;

		auto const translated = to_input_event(event);
		ASSERT_TRUE(translated);
		auto const* moved = std::get_if<app::gamepad_axis_moved>(&*translated);
		ASSERT_NE(moved, nullptr);
		EXPECT_EQ(moved->gamepad, 3u);
		EXPECT_EQ(moved->axis, input::gamepad_axis::left_y);
		EXPECT_FLOAT_EQ(moved->value, 1.0f);  // pushed up
	}

	TEST(translate, other_events_are_not_input) {
		SDL_Event event{};
		event.type = SDL_EVENT_WINDOW_EXPOSED;
		EXPECT_FALSE(to_input_event(event));
	}

	TEST(translate, window_state_events) {
		SDL_Event event{};
		event.window.windowID = 5;
		for (auto const type : {SDL_EVENT_WINDOW_MOVED, SDL_EVENT_WINDOW_RESIZED, SDL_EVENT_WINDOW_MAXIMIZED,
		                        SDL_EVENT_WINDOW_MINIMIZED, SDL_EVENT_WINDOW_RESTORED}) {
			event.type = type;
			auto const translated = to_input_event(event);
			ASSERT_TRUE(translated) << type;
			ASSERT_TRUE(std::holds_alternative<app::window_state_changed>(*translated)) << type;
			EXPECT_EQ(std::get<app::window_state_changed>(*translated).window, 5u);
		}
	}

	namespace {
		void follow(app::window_state& state, SDL_EventType type, Sint32 data1, Sint32 data2, SDL_WindowFlags flags) {
			SDL_WindowEvent event{};
			event.type = type;
			event.data1 = data1;
			event.data2 = data2;
			follow_window_state(state, event, flags);
		}
	}  // namespace

	TEST(translate, follow_window_state) {
		app::window_state state{};
		follow(state, SDL_EVENT_WINDOW_MOVED, 10, 20, 0);
		follow(state, SDL_EVENT_WINDOW_RESIZED, 300, 200, 0);
		EXPECT_EQ((app::rect{.x = 10, .y = 20, .width = 300, .height = 200}), state.normal);
		EXPECT_FALSE(state.maximized);
		EXPECT_EQ(app::window_mode::normal, state.mode);

		// SDL sends the mode first, then where the maximized window is
		follow(state, SDL_EVENT_WINDOW_MAXIMIZED, 0, 0, SDL_WINDOW_MAXIMIZED);
		follow(state, SDL_EVENT_WINDOW_MOVED, -8, -8, SDL_WINDOW_MAXIMIZED);
		follow(state, SDL_EVENT_WINDOW_RESIZED, 1936, 1056, SDL_WINDOW_MAXIMIZED);
		EXPECT_EQ(app::window_mode::maximized, state.mode);
		EXPECT_EQ((app::rect{.x = 10, .y = 20, .width = 300, .height = 200}), state.normal);
		EXPECT_EQ((app::rect{.x = -8, .y = -8, .width = 1936, .height = 1056}), state.maximized);

		// minimized: comes back as a normal window, wherever it was
		follow(state, SDL_EVENT_WINDOW_MINIMIZED, 0, 0, SDL_WINDOW_MAXIMIZED | SDL_WINDOW_MINIMIZED);
		follow(state, SDL_EVENT_WINDOW_MOVED, -32000, -32000, SDL_WINDOW_MAXIMIZED | SDL_WINDOW_MINIMIZED);
		follow(state, SDL_EVENT_WINDOW_RESIZED, 160, 28, SDL_WINDOW_MINIMIZED);
		EXPECT_EQ(app::window_mode::normal, state.mode);
		EXPECT_EQ((app::rect{.x = 10, .y = 20, .width = 300, .height = 200}), state.normal);
		EXPECT_EQ((app::rect{.x = -8, .y = -8, .width = 1936, .height = 1056}), state.maximized);

		// restored into the maximized window
		follow(state, SDL_EVENT_WINDOW_RESTORED, 0, 0, SDL_WINDOW_MAXIMIZED);
		EXPECT_EQ(app::window_mode::maximized, state.mode);

		// and back to the normal one
		follow(state, SDL_EVENT_WINDOW_RESTORED, 0, 0, 0);
		follow(state, SDL_EVENT_WINDOW_MOVED, 15, 25, 0);
		EXPECT_EQ(app::window_mode::normal, state.mode);
		EXPECT_EQ((app::rect{.x = 15, .y = 25, .width = 300, .height = 200}), state.normal);

		// the full screen is not kept
		follow(state, SDL_EVENT_WINDOW_RESIZED, 1920, 1080, SDL_WINDOW_FULLSCREEN);
		EXPECT_EQ((app::rect{.x = 15, .y = 25, .width = 300, .height = 200}), state.normal);
	}
}  // namespace pyxel::sdl3::testing
