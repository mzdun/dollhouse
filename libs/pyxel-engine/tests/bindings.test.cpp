// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gtest/gtest.h>
#include <chrono>
#include <pyxel/input/bindings.hpp>
#include <vector>

namespace pyxel::input::testing {
	using namespace std::literals;
	using app::seconds;

	namespace {
		constexpr action_command reload{"reload"};
		constexpr action_command save{"save"};
		constexpr axis_command turn_right{"turn-right"};
		constexpr axis_command turn_left{"turn-left"};
		constexpr axis_command zoom_in{"zoom-in"};

		constexpr seconds frame{0.5f};
	}  // namespace

	TEST(bindings, action_runs_on_press) {
		bindings input{};
		int runs = 0;
		input.add_mappings(key::f5 >> reload, gamepad_button::start >> reload);
		input.add_listener(reload, [&] { ++runs; });

		input.handle(app::key_pressed{.key = key::f5});
		input.handle(app::key_pressed{.key = key::f5, .repeat = true});
		input.handle(app::key_released{.key = key::f5});
		EXPECT_EQ(runs, 1);

		input.handle(app::gamepad_button_pressed{.gamepad = 1, .button = gamepad_button::start});
		EXPECT_EQ(runs, 2);
		input.handle(app::key_pressed{.key = key::f6});
		EXPECT_EQ(runs, 2);
	}

	TEST(bindings, chord_needs_exactly_its_modifiers) {
		bindings input{};
		int reloads = 0;
		int saves = 0;
		input.add_mappings(key::s >> reload, (modifier::ctrl + key::s) >> save);
		input.add_listener(reload, [&] { ++reloads; });
		input.add_listener(save, [&] { ++saves; });

		input.handle(app::key_pressed{.key = key::s, .modifiers = modifier::ctrl});
		EXPECT_EQ(reloads, 0);
		EXPECT_EQ(saves, 1);

		input.handle(app::key_pressed{.key = key::s, .modifiers = modifier::ctrl | modifier::shift});
		input.handle(app::key_pressed{.key = key::s});
		EXPECT_EQ(reloads, 1);
		EXPECT_EQ(saves, 1);
	}

	TEST(bindings, double_click_runs_on_the_second_click) {
		bindings input{};
		int selects = 0;
		int reloads = 0;
		input.add_cmd_mappings(save, mouse_button::left);
		input.add_cmd_mappings(reload, mouse_double_click{mouse_button::left});
		input.add_listener(save, [&] { ++selects; });
		input.add_listener(reload, [&] { ++reloads; });

		auto const click = [&](mouse_button button, unsigned clicks) {
			input.handle(app::mouse_button_pressed{.button = button, .clicks = clicks});
			input.handle(app::mouse_button_released{.button = button});
		};

		click(mouse_button::left, 1);
		EXPECT_EQ(selects, 1);
		EXPECT_EQ(reloads, 0);

		click(mouse_button::left, 2);
		EXPECT_EQ(selects, 2);
		EXPECT_EQ(reloads, 1);

		// a triple click is not another double one, a fourth click is
		click(mouse_button::left, 3);
		EXPECT_EQ(reloads, 1);
		click(mouse_button::left, 4);
		EXPECT_EQ(reloads, 2);

		// only the button of the mapping
		click(mouse_button::right, 2);
		EXPECT_EQ(reloads, 2);
	}

	TEST(bindings, held_key_counts_the_time) {
		bindings input{};
		input.add_mappings(key::right >> turn_right, key::d >> turn_right);

		EXPECT_EQ(input.value(turn_right, frame), axis_value{});
		input.handle(app::key_pressed{.key = key::right});
		EXPECT_EQ(input.value(turn_right, frame), axis_value{.held = 0.5f});
		// two inputs held at once do not go twice as fast
		input.handle(app::key_pressed{.key = key::d});
		EXPECT_EQ(input.value(turn_right, frame), axis_value{.held = 0.5f});

		input.handle(app::key_released{.key = key::right});
		input.handle(app::key_released{.key = key::d});
		EXPECT_EQ(input.value(turn_right, frame), axis_value{});
	}

	TEST(bindings, stick_has_a_dead_zone_and_two_ways) {
		bindings input{};
		input.add_mappings(+gamepad_axis::left_x >> turn_right, -gamepad_axis::left_x >> turn_left);

		input.handle(app::gamepad_axis_moved{.gamepad = 1, .axis = gamepad_axis::left_x, .value = 0.1f});
		EXPECT_EQ(input.value(turn_right, frame), axis_value{});

		input.handle(app::gamepad_axis_moved{.gamepad = 1, .axis = gamepad_axis::left_x, .value = 0.6f});
		EXPECT_FLOAT_EQ(input.value(turn_right, frame).held, 0.25f);  // halfway past the dead zone
		EXPECT_EQ(input.value(turn_left, frame), axis_value{});

		input.handle(app::gamepad_axis_moved{.gamepad = 1, .axis = gamepad_axis::left_x, .value = -1.0f});
		EXPECT_EQ(input.value(turn_right, frame), axis_value{});
		EXPECT_FLOAT_EQ(input.value(turn_left, frame).held, 0.5f);

		input.handle(app::gamepad_removed{.gamepad = 1});
		EXPECT_EQ(input.value(turn_left, frame), axis_value{});
	}

	TEST(bindings, drag_needs_its_button) {
		bindings input{};
		input.add_mappings((mouse_button::left + mouse_move::right) >> turn_right,
		                   (mouse_button::left + mouse_move::left) >> turn_left);

		input.handle(app::mouse_moved{.dx = 10.0f});
		EXPECT_EQ(input.value(turn_right, frame), axis_value{});

		input.handle(app::mouse_button_pressed{.button = mouse_button::left});
		input.handle(app::mouse_moved{.dx = 7.0f, .dy = 3.0f});
		input.handle(app::mouse_moved{.dx = -2.0f});
		EXPECT_EQ(input.value(turn_right, frame), axis_value{.moved = 5.0f});
		EXPECT_EQ(input.value(turn_left, frame), axis_value{});

		input.handle(app::mouse_button_released{.button = mouse_button::left});
		input.handle(app::mouse_moved{.dx = 10.0f});
		EXPECT_EQ(input.value(turn_right, frame), axis_value{.moved = 5.0f});  // until the frame ends
	}

	TEST(bindings, look_needs_the_mouse_locked) {
		bindings input{};
		input.add_mappings(mouse_look::right >> turn_right, mouse_look::left >> turn_left);

		input.handle(app::mouse_moved{.dx = 10.0f});
		EXPECT_EQ(input.value(turn_right, frame), axis_value{});

		input.lock_mouse(true);
		EXPECT_TRUE(input.mouse_locked());
		input.handle(app::mouse_moved{.dx = 7.0f, .dy = 3.0f});
		input.handle(app::mouse_moved{.dx = -2.0f});
		EXPECT_EQ(input.value(turn_right, frame), axis_value{.moved = 5.0f});
		EXPECT_EQ(input.value(turn_left, frame), axis_value{});

		input.lock_mouse(false);
		input.handle(app::mouse_moved{.dx = 10.0f});
		EXPECT_EQ(input.value(turn_right, frame), axis_value{.moved = 5.0f});  // until the frame ends
		input.update(frame);
		EXPECT_EQ(input.value(turn_right, frame), axis_value{});
	}

	TEST(bindings, look_goes_four_ways) {
		constexpr axis_command up{"up"};
		constexpr axis_command down{"down"};
		bindings input{};
		input.add_mappings(mouse_look::up >> up, mouse_look::down >> down, mouse_look::left >> turn_left);

		input.lock_mouse(true);
		input.handle(app::mouse_moved{.dx = -4.0f, .dy = -3.0f});
		EXPECT_EQ(input.value(up, frame), axis_value{.moved = 3.0f});
		EXPECT_EQ(input.value(down, frame), axis_value{});
		EXPECT_EQ(input.value(turn_left, frame), axis_value{.moved = 4.0f});

		input.handle(app::mouse_moved{.dy = 5.0f});
		EXPECT_EQ(input.value(up, frame), axis_value{});
		EXPECT_EQ(input.value(down, frame), axis_value{.moved = 2.0f});
	}

	TEST(bindings, wheel_up_is_away_from_the_user) {
		bindings input{};
		input.add_mappings(mouse_wheel::down >> zoom_in);

		input.handle(app::mouse_wheel_scrolled{.dy = 2.0f});
		EXPECT_EQ(input.value(zoom_in, frame), axis_value{});
		input.handle(app::mouse_wheel_scrolled{.dy = -3.0f});
		EXPECT_EQ(input.value(zoom_in, frame), axis_value{.moved = 1.0f});
	}

	TEST(bindings, wheel_goes_sideways) {
		bindings input{};
		input.add_cmd_mappings(turn_right, mouse_wheel::right);
		input.add_cmd_mappings(turn_left, mouse_wheel::left);

		input.handle(app::mouse_wheel_scrolled{.dx = 2.0f});
		EXPECT_EQ(input.value(turn_right, frame), axis_value{.moved = 2.0f});
		EXPECT_EQ(input.value(turn_left, frame), axis_value{});
		input.handle(app::mouse_wheel_scrolled{.dx = -5.0f});
		EXPECT_EQ(input.value(turn_right, frame), axis_value{});
		EXPECT_EQ(input.value(turn_left, frame), axis_value{.moved = 3.0f});
	}

	TEST(bindings, held_gamepad_button_counts_the_time) {
		bindings input{};
		input.add_cmd_mappings(zoom_in, gamepad_button::south, key::z);

		EXPECT_EQ(input.value(zoom_in, frame), axis_value{});
		input.handle(app::gamepad_button_pressed{.gamepad = 1, .button = gamepad_button::south});
		EXPECT_EQ(input.value(zoom_in, frame), axis_value{.held = 0.5f});
		input.handle(app::gamepad_button_released{.gamepad = 1, .button = gamepad_button::south});
		EXPECT_EQ(input.value(zoom_in, frame), axis_value{});

		input.handle(app::key_pressed{.key = key::z});
		EXPECT_EQ(input.value(zoom_in, frame), axis_value{.held = 0.5f});
	}

	TEST(bindings, update_calls_the_listeners_and_forgets_the_motion) {
		bindings input{};
		std::vector<axis_value> seen{};
		input.add_mappings(key::right >> turn_right, mouse_wheel::up >> turn_right, key::left >> turn_left);
		input.add_listener(turn_right, [&](axis_value value) { seen.push_back(value); });

		input.update(frame);
		EXPECT_TRUE(seen.empty());  // nothing to tell

		input.handle(app::key_pressed{.key = key::right});
		input.handle(app::mouse_wheel_scrolled{.dy = 1.0f});
		input.update(frame);
		input.update(frame);
		ASSERT_EQ(seen.size(), 2u);
		EXPECT_EQ(seen[0], (axis_value{.held = 0.5f, .moved = 1.0f}));
		EXPECT_EQ(seen[1], (axis_value{.held = 0.5f}));
	}

	TEST(bindings, focus_lost_lets_go) {
		bindings input{};
		input.add_mappings(key::right >> turn_right, +gamepad_axis::right_trigger >> zoom_in,
		                   (mouse_button::left + mouse_move::left) >> turn_left);

		input.handle(app::key_pressed{.key = key::right});
		input.handle(app::gamepad_axis_moved{.gamepad = 1, .axis = gamepad_axis::right_trigger, .value = 1.0f});
		input.handle(app::mouse_button_pressed{.button = mouse_button::left});
		input.handle(app::window_focus_lost{});
		input.handle(app::mouse_moved{.dx = -4.0f});

		EXPECT_EQ(input.value(turn_right, frame), axis_value{});
		EXPECT_EQ(input.value(zoom_in, frame), axis_value{});
		EXPECT_EQ(input.value(turn_left, frame), axis_value{});
	}
}  // namespace pyxel::input::testing
