// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <pyxel/sdl3/window.hpp>
#include <string>
#include <vector>

#include "translate.hpp"

namespace pyxel::sdl3 {
	namespace {
		float usable_scale(float scale) noexcept { return scale > 0.0f ? scale : 1.0f; }

		int scaled(int size, float scale) noexcept {
			return static_cast<int>(static_cast<float>(size) * usable_scale(scale));
		}

		SDL_SystemCursor to_system(app::cursor shape) noexcept {
			switch (shape) {
				case app::cursor::text:
					return SDL_SYSTEM_CURSOR_TEXT;
				case app::cursor::move:
					return SDL_SYSTEM_CURSOR_MOVE;
				case app::cursor::resize_ns:
					return SDL_SYSTEM_CURSOR_NS_RESIZE;
				case app::cursor::resize_ew:
					return SDL_SYSTEM_CURSOR_EW_RESIZE;
				case app::cursor::resize_nesw:
					return SDL_SYSTEM_CURSOR_NESW_RESIZE;
				case app::cursor::resize_nwse:
					return SDL_SYSTEM_CURSOR_NWSE_RESIZE;
				case app::cursor::pointer:
					return SDL_SYSTEM_CURSOR_POINTER;
				case app::cursor::wait:
					return SDL_SYSTEM_CURSOR_WAIT;
				case app::cursor::progress:
					return SDL_SYSTEM_CURSOR_PROGRESS;
				case app::cursor::not_allowed:
					return SDL_SYSTEM_CURSOR_NOT_ALLOWED;
				default:
					return SDL_SYSTEM_CURSOR_DEFAULT;
			}
		}

		window_ptr create(app::window_options const& options) {
			auto const scale = SDL_GetDisplayContentScale(SDL_GetPrimaryDisplay());
			auto const size = options.state
			                      ? app::extent{options.state->normal.width, options.state->normal.height}
			                      : app::extent{scaled(options.size.width, scale), scaled(options.size.height, scale)};
			window_ptr result{
			    SDL_CreateWindow(options.title.c_str(), size.width, size.height,
			                     SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIDDEN | SDL_WINDOW_HIGH_PIXEL_DENSITY)};
			if (!result) throw_error("SDL_CreateWindow");
			return result;
		}

		// the areas the displays leave for the windows, the primary one
		// first
		std::vector<app::rect> usable_displays() {
			std::vector<app::rect> result{};
			auto const primary = SDL_GetPrimaryDisplay();
			auto const add = [&](SDL_DisplayID display) {
				SDL_Rect bounds{};
				if (SDL_GetDisplayUsableBounds(display, &bounds))
					result.push_back({.x = bounds.x, .y = bounds.y, .width = bounds.w, .height = bounds.h});
			};
			if (primary) add(primary);

			int count = 0;
			if (auto* displays = SDL_GetDisplays(&count)) {
				for (int index = 0; index < count; ++index) {
					if (displays[index] != primary) add(displays[index]);
				}
				SDL_free(displays);
			}
			return result;
		}

		// Moves the hidden window where it was left, and maximizes it, if
		// it was; SDL maximizes it, once it is shown. Nothing to do about
		// the failures: the window stays where SDL put it.
		void restore(SDL_Window* native, app::window_state const& kept) {
			app::frame_size frame{};
			if (!SDL_GetWindowBordersSize(native, &frame.top, &frame.left, &frame.bottom, &frame.right)) frame = {};

			auto const fitted = app::fit_on_displays(kept, frame, usable_displays());
			static_cast<void>(SDL_SetWindowSize(native, fitted.normal.width, fitted.normal.height));
			static_cast<void>(SDL_SetWindowPosition(native, fitted.normal.x, fitted.normal.y));
			if (fitted.mode == app::window_mode::maximized) static_cast<void>(SDL_MaximizeWindow(native));
		}
	}  // namespace

	window::window(app::window_options const& options) : ptr_{create(options)} {
		auto* native = ptr_.get();
		if (options.state) {
			restore(native, *options.state);
			state_.maximized = options.state->maximized;
			state_.mode = options.state->mode;
		}

		// where SDL put it, until it moves
		SDL_GetWindowPosition(native, &state_.normal.x, &state_.normal.y);
		SDL_GetWindowSize(native, &state_.normal.width, &state_.normal.height);
		if (!SDL_AddEventWatch(watch_events, this)) throw_error("SDL_AddEventWatch");
	}

	window::~window() { SDL_RemoveEventWatch(watch_events, this); }

	// called for every event, on the thread sending it; the events of the
	// window come from the main thread
	bool SDLCALL window::watch_events(void* self, SDL_Event* event) {
		if (event->type < SDL_EVENT_WINDOW_FIRST || event->type > SDL_EVENT_WINDOW_LAST) return true;

		auto* that = static_cast<window*>(self);
		auto* native = that->ptr_.get();
		if (event->window.windowID != SDL_GetWindowID(native)) return true;

		follow_window_state(that->state_, event->window, SDL_GetWindowFlags(native));
		return true;
	}

	app::window_id window::id() const noexcept { return SDL_GetWindowID(ptr_.get()); }

	app::extent window::size() const noexcept {
		app::extent result{};
		SDL_GetWindowSize(ptr_.get(), &result.width, &result.height);
		return result;
	}

	app::extent window::pixel_size() const noexcept {
		app::extent result{};
		SDL_GetWindowSizeInPixels(ptr_.get(), &result.width, &result.height);
		return result;
	}

	float window::content_scale() const noexcept {
		return usable_scale(SDL_GetDisplayContentScale(SDL_GetDisplayForWindow(ptr_.get())));
	}

	bool window::minimized() const noexcept { return (SDL_GetWindowFlags(ptr_.get()) & SDL_WINDOW_MINIMIZED) != 0; }

	void window::show() {
		if (!SDL_ShowWindow(ptr_.get())) throw_error("SDL_ShowWindow");
	}

	void window::set_title(std::string const& title) {
		if (!SDL_SetWindowTitle(ptr_.get(), title.c_str())) throw_error("SDL_SetWindowTitle");
	}

	// SDL has one cursor for the whole application; with one window, it is
	// the cursor of that window. A cursor SDL cannot make leaves the one
	// shown before.
	void window::set_cursor(app::cursor shape) {
		if (shape == cursor_) return;
		cursor_ = shape;
		if (shape == app::cursor::hidden) {
			SDL_HideCursor();
			return;
		}

		auto& cursor = cursors_[static_cast<size_t>(shape)];
		if (!cursor) cursor.reset(SDL_CreateSystemCursor(to_system(shape)));
		if (cursor) SDL_SetCursor(cursor.get());
		SDL_ShowCursor();
	}

	// SDL takes the area in the coordinates of the window, as the engine
	// does; the failures leave the text input as it was, which is all there
	// is to do about them
	void window::text_input(std::optional<app::text_area> const& area) {
		auto* native = ptr_.get();
		if (!area) {
			if (SDL_TextInputActive(native)) static_cast<void>(SDL_StopTextInput(native));
			text_area_.reset();
			return;
		}

		if (area != text_area_) {
			SDL_Rect const rect{.x = area->x, .y = area->y, .w = area->width, .h = area->height};
			static_cast<void>(SDL_SetTextInputArea(native, &rect, 0));
			text_area_ = area;
		}
		if (!SDL_TextInputActive(native)) static_cast<void>(SDL_StartTextInput(native));
	}
}  // namespace pyxel::sdl3
