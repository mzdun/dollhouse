// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gtest/gtest.h>
#include <pyxel/app/window.hpp>
#include <vector>

namespace pyxel::app::testing {
	namespace {
		// two displays side by side, the primary one on the left; the
		// task bar takes the bottom 40 pixels of each
		std::vector<rect> const two_displays{
		    {.x = 0, .y = 0, .width = 1920, .height = 1040},
		    {.x = 1920, .y = 0, .width = 1280, .height = 984},
		};

		frame_size const frame{.top = 30, .left = 8, .bottom = 8, .right = 8};

		window_state normal_at(int x, int y, int width = 800, int height = 600) {
			return {.normal = {.x = x, .y = y, .width = width, .height = height}};
		}
	}  // namespace

	TEST(rect, overlap) {
		rect const area{.x = 0, .y = 0, .width = 10, .height = 10};
		EXPECT_EQ(100, area.overlap(area));
		EXPECT_EQ(25, area.overlap({.x = 5, .y = 5, .width = 10, .height = 10}));
		EXPECT_EQ(0, area.overlap({.x = 10, .y = 0, .width = 10, .height = 10}));
		EXPECT_EQ(0, area.overlap({.x = -20, .y = -20, .width = 5, .height = 5}));
		EXPECT_TRUE(area.contains({.x = 1, .y = 1, .width = 9, .height = 9}));
		EXPECT_FALSE(area.contains({.x = 1, .y = 1, .width = 10, .height = 9}));
		EXPECT_TRUE((rect{.width = 0, .height = 5}).empty());
	}

	TEST(text_area, equality) {
		text_area const area{.x = 1, .y = 2, .width = 3, .height = 4};
		EXPECT_EQ(area, (text_area{.x = 1, .y = 2, .width = 3, .height = 4}));
		EXPECT_NE(area, (text_area{.x = 0, .y = 2, .width = 3, .height = 4}));
		EXPECT_NE(area, (text_area{.x = 1, .y = 2, .width = 3, .height = 5}));
	}

	TEST(fit_on_displays, stays_inside_a_display) {
		auto const on_primary = normal_at(100, 100);
		EXPECT_EQ(on_primary, fit_on_displays(on_primary, frame, two_displays));
		auto const on_secondary = normal_at(2000, 200);
		EXPECT_EQ(on_secondary, fit_on_displays(on_secondary, frame, two_displays));
	}

	TEST(fit_on_displays, nothing_to_fit_on) {
		auto const far_away = normal_at(10000, 10000);
		EXPECT_EQ(far_away, fit_on_displays(far_away, frame, {}));
		window_state const no_size{};
		EXPECT_EQ(no_size, fit_on_displays(no_size, frame, two_displays));
	}

	TEST(fit_on_displays, title_bar_above_the_display) {
		// the inside of the window is on the display, the title bar is not
		auto const fitted = fit_on_displays(normal_at(100, 10), frame, two_displays);
		EXPECT_EQ((rect{.x = 100, .y = 30, .width = 800, .height = 600}), fitted.normal);
	}

	TEST(fit_on_displays, across_two_displays) {
		// more of it on the secondary display
		auto const fitted = fit_on_displays(normal_at(1600, 100), frame, two_displays);
		EXPECT_EQ((rect{.x = 1928, .y = 100, .width = 800, .height = 600}), fitted.normal);
	}

	TEST(fit_on_displays, display_gone) {
		// where a third display used to be
		auto const fitted = fit_on_displays(normal_at(4000, 100), frame, two_displays);
		EXPECT_EQ((rect{.x = (1920 - 816) / 2 + 8, .y = (1040 - 638) / 2 + 30, .width = 800, .height = 600}),
		          fitted.normal);
	}

	TEST(fit_on_displays, too_large) {
		auto const fitted = fit_on_displays(normal_at(2000, 100, 1500, 1000), frame, two_displays);
		EXPECT_EQ((rect{.x = 1928, .y = 30, .width = 1280 - 16, .height = 984 - 38}), fitted.normal);
	}

	TEST(fit_on_displays, maximized_on_another_display) {
		auto state = normal_at(100, 100);
		state.mode = window_mode::maximized;
		state.maximized = rect{.x = 1912, .y = -8, .width = 1296, .height = 1000};

		auto const fitted = fit_on_displays(state, frame, two_displays);
		EXPECT_EQ(window_mode::maximized, fitted.mode);
		EXPECT_EQ(state.maximized, fitted.maximized);
		// in the middle of the secondary display
		EXPECT_EQ((rect{.x = 1920 + (1280 - 816) / 2 + 8, .y = (984 - 638) / 2 + 30, .width = 800, .height = 600}),
		          fitted.normal);

		// the secondary display is gone: maximized on the one it is on
		auto const alone = fit_on_displays(state, frame, {two_displays.front()});
		EXPECT_EQ(state, alone);

		// as a normal window, the maximized place does not matter
		state.mode = window_mode::normal;
		EXPECT_EQ(state, fit_on_displays(state, frame, two_displays));
	}
}  // namespace pyxel::app::testing
