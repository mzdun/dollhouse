// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gtest/gtest.h>
#include <pyxel/sdl3/platform.hpp>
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
}  // namespace pyxel::sdl3::testing
