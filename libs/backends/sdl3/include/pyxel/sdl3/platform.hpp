// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <pyxel/app/backends.hpp>
#include <pyxel/sdl3/handles.hpp>
#include <pyxel/sdl3/window.hpp>
#include <string>
#include <string_view>
#include <vector>

namespace pyxel::sdl3 {
	// SDL itself: initialized in the constructor, quit in the destructor, so
	// it has to outlive every window. Opens each gamepad SDL finds, also the
	// ones connected before the start, and closes it once it is gone.
	class platform : public app::platform {
	public:
		platform();
		~platform() override;

		platform(platform const&) = delete;
		platform& operator=(platform const&) = delete;

		std::unique_ptr<sdl3::window> open_window(app::window_options const& options) const;

		void poll(std::vector<app::event>& events) override;
		void idle() override;
		// through SDL_EVENT_WINDOW_EXPOSED with data1 set, which SDL sends
		// while the user resizes a window (Windows only, the others do not
		// hold the event queue then)
		void set_live_redraw(std::function<void()> redraw) override;

		std::string clipboard() const override;
		void set_clipboard(std::string_view text) override;
		// Windows: the font of the message boxes; elsewhere: none, yet
		std::optional<app::font_file> ui_font() override;

		// how the right Alt is taken, as "[SDL3] AltGr: ...", and the UI
		// font, once it was asked for
		void describe(std::vector<app::info_line>& lines) const override;
		std::uint64_t revision() const noexcept override { return keymaps_ + fonts_; }

	private:
		static bool SDLCALL watch_events(void* self, SDL_Event* event);

		sdl_session session_;
		std::map<SDL_JoystickID, gamepad_ptr> gamepads_{};
		// the layout of the keyboard types with AltGr, which Windows sends
		// as the right Alt; checked again each time the layout changes
		bool right_alt_is_alt_gr_{};
		std::uint64_t keymaps_{};
		// what ui_font() found, for describe()
		std::string ui_font_{};
		std::uint64_t fonts_{};
		std::function<void()> redraw_{};
	};
}  // namespace pyxel::sdl3
