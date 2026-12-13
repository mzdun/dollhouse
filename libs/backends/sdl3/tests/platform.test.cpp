// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gtest/gtest.h>
#include <pyxel/sdl3/platform.hpp>
#include <stdexcept>
#include <variant>
#include <vector>

namespace pyxel::sdl3::testing {
	namespace {
		// no display needed
		struct dummy_video : ::testing::Test {
			void SetUp() override { SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy"); }
		};

		void push(SDL_EventType type, SDL_WindowID window = 0) {
			SDL_Event event{};
			event.type = type;
			event.window.windowID = window;
			ASSERT_TRUE(SDL_PushEvent(&event)) << SDL_GetError();
		}

		void push_exposed(Sint32 live_resize) {
			SDL_Event event{};
			event.type = SDL_EVENT_WINDOW_EXPOSED;
			event.window.data1 = live_resize;
			ASSERT_TRUE(SDL_PushEvent(&event)) << SDL_GetError();
		}
	}  // namespace

	using platform_test = dummy_video;

	TEST_F(platform_test, translates_events) {
		platform sdl{};
		std::vector<app::event> drained{};
		sdl.poll(drained);

		push(SDL_EVENT_WINDOW_CLOSE_REQUESTED, 42);
		push(SDL_EVENT_DISPLAY_ADDED);
		push(SDL_EVENT_QUIT);
		{
			SDL_Event event{};
			event.type = SDL_EVENT_TEXT_INPUT;
			event.text.text = "\xC5\xBC\xC3\xB3\xC5\x82w";  // "zolw", with the Polish letters
			ASSERT_TRUE(SDL_PushEvent(&event)) << SDL_GetError();
		}

		std::vector<app::event> events{};
		sdl.poll(events);
		ASSERT_EQ(3u, events.size());
		ASSERT_TRUE(std::holds_alternative<app::window_close_requested>(events[0]));
		EXPECT_EQ(42u, std::get<app::window_close_requested>(events[0]).window);
		EXPECT_TRUE(std::holds_alternative<app::quit_requested>(events[1]));
		ASSERT_TRUE(std::holds_alternative<app::text_entered>(events[2]));
		EXPECT_EQ("\xC5\xBC\xC3\xB3\xC5\x82w", std::get<app::text_entered>(events[2]).text);

		sdl.idle();
	}

	TEST_F(platform_test, live_redraw_on_live_resize_expose) {
		platform sdl{};
		std::vector<app::event> drained{};
		sdl.poll(drained);

		int redraws{};
		sdl.set_live_redraw([&redraws] { ++redraws; });

		// event watchers see a pushed event right away, without a poll
		push_exposed(1);
		EXPECT_EQ(1, redraws);
		push_exposed(0);
		EXPECT_EQ(1, redraws);

		sdl.set_live_redraw({});
		push_exposed(1);
		EXPECT_EQ(1, redraws);

		std::vector<app::event> events{};
		sdl.poll(events);
		EXPECT_TRUE(events.empty());
	}

	TEST_F(platform_test, ui_font) {
		platform sdl{};
		auto const font = sdl.ui_font();
#if defined(_WIN32)
		ASSERT_TRUE(font);
#elif defined(__linux__)
		// without fontconfig, or with no font it can find, there is none
		if (!font) GTEST_SKIP() << "no fontconfig, or no font in it";
#else
		EXPECT_FALSE(font);
#endif
		if (font) {
			EXPECT_FALSE(font->name.empty());
			EXPECT_GT(font->size, 0.0f);
			// a TrueType or an OpenType file, or a collection of them
			ASSERT_GE(font->data.size(), 4u);
			auto const* head = font->data.data();
			EXPECT_TRUE((head[0] == 0 && head[1] == 1) || (head[0] == 'O' && head[1] == 'T') ||
			            (head[0] == 't' && head[1] == 't'));
		}
		std::vector<app::info_line> lines{};
		sdl.describe(lines);
		ASSERT_EQ(lines.size(), 2u);
		EXPECT_EQ(lines[1].label, "UI font");
	}

	TEST_F(platform_test, opens_window) {
		platform sdl{};
		auto window = sdl.open_window({.title = "test", .size = {320, 200}});
		ASSERT_NE(nullptr, window);
		ASSERT_NE(nullptr, window->native());

		EXPECT_NE(0u, window->id());
		auto const size = window->size();
		EXPECT_GT(size.width, 0);
		EXPECT_GT(size.height, 0);
		auto const pixels = window->pixel_size();
		EXPECT_GE(pixels.width, size.width);
		EXPECT_GE(pixels.height, size.height);
		EXPECT_GT(window->content_scale(), 0.0f);
		EXPECT_FALSE(window->minimized());
		window->show();

		// whatever the video driver can do with them, they go through
		window->set_cursor(app::cursor::text);
		window->set_cursor(app::cursor::hidden);
		window->set_cursor(app::cursor::arrow);
		window->text_input(app::text_area{.x = 10, .y = 20, .width = 1, .height = 16});
		window->text_input(std::nullopt);
	}

	TEST_F(platform_test, opens_window_where_it_was_left) {
		platform sdl{};
		app::window_state const kept{
		    .normal = {.x = 40, .y = 30, .width = 320, .height = 200},
		    .maximized = app::rect{.x = 0, .y = 0, .width = 640, .height = 480},
		    .mode = app::window_mode::maximized,
		};
		auto window = sdl.open_window({.title = "test", .state = kept});
		ASSERT_NE(nullptr, window);

		auto const state = window->state();
		ASSERT_TRUE(state);
		EXPECT_EQ(state->mode, app::window_mode::maximized);
		EXPECT_EQ(state->maximized, kept.maximized);
		// fitted on the display of the dummy driver
		EXPECT_GT(state->normal.width, 0);
		EXPECT_GT(state->normal.height, 0);
	}

	TEST_F(platform_test, window_calls_go_through) {
		platform sdl{};
		auto window = sdl.open_window({.title = "test", .size = {320, 200}});
		ASSERT_NE(nullptr, window);

		window->set_title("another title");
		EXPECT_STREQ("another title", SDL_GetWindowTitle(window->native()));

		// whatever the video driver can do with them, they go through
		window->raise();
		window->lock_mouse(true);
		window->lock_mouse(false);
		for (auto shape = static_cast<int>(app::cursor::arrow); shape <= static_cast<int>(app::cursor::hidden);
		     ++shape) {
			window->set_cursor(static_cast<app::cursor>(shape));
		}
		// the same one twice is nothing new
		window->set_cursor(app::cursor::hidden);
		window->set_cursor(app::cursor::arrow);
		// the area changes, or stays
		window->text_input(app::text_area{.x = 10, .y = 20, .width = 1, .height = 16});
		window->text_input(app::text_area{.x = 10, .y = 20, .width = 1, .height = 16});
		window->text_input(app::text_area{.x = 12, .y = 20, .width = 1, .height = 16});
		window->text_input(std::nullopt);
		window->text_input(std::nullopt);
	}

	TEST_F(platform_test, clipboard) {
		platform sdl{};
		sdl.set_clipboard("\xC5\xBC\xC3\xB3\xC5\x82w");
		EXPECT_EQ("\xC5\xBC\xC3\xB3\xC5\x82w", sdl.clipboard());
	}

	TEST_F(platform_test, keymap_change_is_a_new_revision) {
		platform sdl{};
		std::vector<app::event> drained{};
		sdl.poll(drained);

		auto const before = sdl.revision();
		push(SDL_EVENT_KEYMAP_CHANGED);
		std::vector<app::event> events{};
		sdl.poll(events);
		EXPECT_TRUE(events.empty());
		EXPECT_EQ(before + 1, sdl.revision());

		std::vector<app::info_line> lines{};
		sdl.describe(lines);
		ASSERT_FALSE(lines.empty());
		EXPECT_EQ(lines[0].label, "AltGr");
	}

	TEST_F(platform_test, gamepad_removed) {
		platform sdl{};
		std::vector<app::event> drained{};
		sdl.poll(drained);

		SDL_Event event{};
		event.type = SDL_EVENT_GAMEPAD_REMOVED;
		event.gdevice.which = 9;
		ASSERT_TRUE(SDL_PushEvent(&event)) << SDL_GetError();

		std::vector<app::event> events{};
		sdl.poll(events);
		ASSERT_EQ(1u, events.size());
		ASSERT_TRUE(std::holds_alternative<app::gamepad_removed>(events[0]));
		EXPECT_EQ(9u, std::get<app::gamepad_removed>(events[0]).gamepad);
	}

	TEST(sdl_error, names_the_call) {
		SDL_SetError("it broke");
		try {
			throw_error("SDL_Something");
		} catch (std::runtime_error const& error) {
			EXPECT_STREQ("SDL_Something: it broke", error.what());
			return;
		}
		FAIL() << "throw_error() returned";
	}
}  // namespace pyxel::sdl3::testing
