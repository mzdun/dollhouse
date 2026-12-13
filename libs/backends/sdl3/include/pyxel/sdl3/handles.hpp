// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <SDL3/SDL.h>
#include <pyxel/handles.hpp>
#include <string_view>

namespace pyxel::sdl3 {
	using window_ptr = c_ptr<SDL_Window, SDL_DestroyWindow>;
	using gamepad_ptr = c_ptr<SDL_Gamepad, SDL_CloseGamepad>;  // GCOV_EXCL_LINE -- needs a gamepad plugged in
	// GCOV_EXCL_START -- the dummy video driver of the tests has no system cursors
	using cursor_ptr = c_ptr<SDL_Cursor, SDL_DestroyCursor>;
	// GCOV_EXCL_STOP
	using sdl_session = init_guard<SDL_Quit>;

	static_assert(sizeof(window_ptr) == sizeof(SDL_Window*));
	static_assert(sizeof(gamepad_ptr) == sizeof(SDL_Gamepad*));
	static_assert(sizeof(cursor_ptr) == sizeof(SDL_Cursor*));

	// throws std::runtime_error with "<what>: <SDL_GetError()>"
	[[noreturn]] void throw_error(std::string_view what);
}  // namespace pyxel::sdl3
