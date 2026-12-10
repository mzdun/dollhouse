// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <array>
#include <optional>
#include <pyxel/app/window.hpp>
#include <pyxel/sdl3/handles.hpp>
#include <string>

namespace pyxel::sdl3 {
	// An SDL window, opened hidden; show() it once it has something to draw.
	// With a state in the options, it opens where it was left, fitted on the
	// displays there are now (see app::fit_on_displays()).
	class window : public app::window {
	public:
		// SDL has to be initialized; use platform::open_window()
		explicit window(app::window_options const& options);
		~window() override;

		window(window const&) = delete;
		window& operator=(window const&) = delete;

		app::window_id id() const noexcept override;
		app::extent size() const noexcept override;
		app::extent pixel_size() const noexcept override;
		float content_scale() const noexcept override;
		bool minimized() const noexcept override;
		void show() override;
		void set_title(std::string const& title) override;
		// SDL_RaiseWindow(), then SDL_FlashWindow() until it has the focus,
		// for the systems, which keep the focus where it was
		void raise() override;
		void set_cursor(app::cursor shape) override;
		// SDL_SetWindowRelativeMouseMode()
		void lock_mouse(bool locked) override;
		void text_input(std::optional<app::text_area> const& area) override;
		std::optional<app::window_state> state() const override { return state_; }
		// SDL_ShowOpenFileDialog(), modal to this window
		void open_file(app::open_file_options const& options, app::open_file_callback done) override;

		SDL_Window* native() const noexcept { return ptr_.get(); }

	private:
		// follows the moves and the sizes of the window, as SDL sends them
		static bool SDLCALL watch_events(void* self, SDL_Event* event);

		window_ptr ptr_;
		app::window_state state_{};
		// the system cursors, created the first time they are shown; one
		// per app::cursor but the hidden one
		std::array<cursor_ptr, static_cast<size_t>(app::cursor::hidden)> cursors_{};
		app::cursor cursor_{app::cursor::arrow};
		std::optional<app::text_area> text_area_{};
	};
}  // namespace pyxel::sdl3
