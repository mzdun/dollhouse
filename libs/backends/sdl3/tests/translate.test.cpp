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
		EXPECT_EQ(to_key(SDL_SCANCODE_KP_5), std::nullopt);
	}

	TEST(translate, modifiers_of_either_side) {
		EXPECT_EQ(to_modifiers(SDL_KMOD_NONE), input::modifier::none);
		EXPECT_EQ(to_modifiers(SDL_KMOD_RSHIFT), input::modifier::shift);
		EXPECT_EQ(to_modifiers(static_cast<SDL_Keymod>(SDL_KMOD_LCTRL | SDL_KMOD_RALT | SDL_KMOD_NUM)),
		          input::modifier::ctrl | input::modifier::alt);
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
		event.key.mod = SDL_KMOD_LSHIFT;
		event.key.repeat = true;

		auto const translated = to_input_event(event);
		ASSERT_TRUE(translated);
		auto const* pressed = std::get_if<app::key_pressed>(&*translated);
		ASSERT_NE(pressed, nullptr);
		EXPECT_EQ(pressed->key, key::d);
		EXPECT_EQ(pressed->modifiers, input::modifier::shift);
		EXPECT_TRUE(pressed->repeat);

		event.key.scancode = SDL_SCANCODE_KP_5;
		EXPECT_FALSE(to_input_event(event));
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
		event.type = SDL_EVENT_WINDOW_MOVED;
		EXPECT_FALSE(to_input_event(event));
	}
}  // namespace pyxel::sdl3::testing
