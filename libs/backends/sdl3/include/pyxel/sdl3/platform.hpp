// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <functional>
#include <map>
#include <memory>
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

	private:
		static bool SDLCALL watch_events(void* self, SDL_Event* event);

		sdl_session session_;
		std::map<SDL_JoystickID, gamepad_ptr> gamepads_{};
		std::function<void()> redraw_{};
	};
}  // namespace pyxel::sdl3
