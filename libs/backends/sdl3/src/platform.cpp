// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <format>
#include <memory>
#include <pyxel/sdl3/platform.hpp>
#include <stdexcept>
#include <string>
#include <utility>

#include "system_font.hpp"
#include "translate.hpp"

#if defined(__SANITIZE_THREAD__)  // GCC
#define PYXEL_TSAN 1
#elif defined(__has_feature)
#if __has_feature(thread_sanitizer)  // Clang
#define PYXEL_TSAN 1
#endif
#endif

#if defined(PYXEL_TSAN)
// SDL_Init and SDL_Quit go through libdbus, which takes two of its own
// mutexes in one order on the way up and in the other on the way down. The
// cycle is all inside the (uninstrumented) library and ThreadSanitizer
// reports it as a lock-order-inversion in every program starting SDL.
// The runtime reads this list next to the TSAN_OPTIONS suppressions file;
// it lives here, so every binary linking the SDL backend gets it.
extern "C" char const* __tsan_default_suppressions() { return "deadlock:libdbus-1.so\n"; }
#endif

namespace pyxel::sdl3 {
	void throw_error(std::string_view what) { throw std::runtime_error{std::format("{}: {}", what, SDL_GetError())}; }

	namespace {
		// A click on a window without the focus is sent, too, so it lands
		// on the panel under the pointer, not only on the window.
		sdl_session init() {
			SDL_SetHint(SDL_HINT_MOUSE_FOCUS_CLICKTHROUGH, "1");
			return sdl_session{SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)};
		}
	}  // namespace

	platform::platform() : session_{init()} {
		if (!session_) throw_error("SDL_Init");
		right_alt_is_alt_gr_ = layout_has_alt_gr();
	}

	platform::~platform() { set_live_redraw({}); }

	std::unique_ptr<sdl3::window> platform::open_window(app::window_options const& options) const {
		return std::make_unique<sdl3::window>(options);
	}

	void platform::poll(std::vector<app::event>& events) {
		SDL_Event event;
		while (SDL_PollEvent(&event)) {
			switch (event.type) {
				case SDL_EVENT_QUIT:
					events.emplace_back(app::quit_requested{});
					break;
				case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
					events.emplace_back(app::window_close_requested{.window = event.window.windowID});
					break;
				// GCOV_EXCL_START -- needs a gamepad plugged in; a pushed event
				// names no device SDL could open
				case SDL_EVENT_GAMEPAD_ADDED:
					// a gamepad SDL cannot open sends nothing; there is
					// nobody to tell
					if (gamepad_ptr pad{SDL_OpenGamepad(event.gdevice.which)})
						gamepads_.insert_or_assign(event.gdevice.which, std::move(pad));
					break;
					// GCOV_EXCL_STOP
				case SDL_EVENT_GAMEPAD_REMOVED:
					gamepads_.erase(event.gdevice.which);
					events.emplace_back(app::gamepad_removed{.gamepad = event.gdevice.which});
					break;
				case SDL_EVENT_TEXT_INPUT:
					events.emplace_back(app::text_entered{.text = event.text.text});
					break;
				case SDL_EVENT_KEYMAP_CHANGED:
					right_alt_is_alt_gr_ = layout_has_alt_gr();
					++keymaps_;
					break;
				default:
					if (auto translated = to_input_event(event, right_alt_is_alt_gr_))
						events.push_back(std::move(*translated));
					break;
			}
		}
	}

	void platform::idle() { SDL_Delay(10); }

	void platform::describe(std::vector<app::info_line>& lines) const {
		lines.push_back({.source = "SDL3", .label = "AltGr", .value = right_alt_is_alt_gr_ ? "right Alt" : "none"});
		if (fonts_) lines.push_back({.source = "SDL3", .label = "UI font", .value = ui_font_});
	}

	std::optional<app::font_file> platform::ui_font() {
		auto result = system_ui_font();
		ui_font_ = result ? std::format("{}, {} px", result->name, result->size) : "none";
		++fonts_;
		return result;
	}

	std::string platform::clipboard() const {
		std::string result{};
		if (auto text = SDL_GetClipboardText()) {
			result = text;
			SDL_free(text);
		}
		return result;
	}

	void platform::set_clipboard(std::string_view text) {
		std::string const copy{text};
		// nothing to tell, if the OS says no; the text stays where it was
		static_cast<void>(SDL_SetClipboardText(copy.c_str()));
	}

	void platform::set_live_redraw(std::function<void()> redraw) {
		if (redraw_ && !redraw) SDL_RemoveEventWatch(watch_events, this);
		if (!redraw_ && redraw) {
			if (!SDL_AddEventWatch(watch_events, this)) throw_error("SDL_AddEventWatch");
		}
		redraw_ = std::move(redraw);
	}

	// may run on any thread, except for SDL_EVENT_WINDOW_EXPOSED, which
	// comes from the main thread
	bool SDLCALL platform::watch_events(void* self, SDL_Event* event) {
		if (event->type == SDL_EVENT_WINDOW_EXPOSED && event->window.data1 != 0) {
			auto const& redraw = static_cast<platform*>(self)->redraw_;
			if (redraw) redraw();
		}
		return true;
	}
}  // namespace pyxel::sdl3
