// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <SDL3/SDL.h>
#include <optional>
#include <pyxel/app/event.hpp>
#include <pyxel/app/window.hpp>

namespace pyxel::sdl3 {
	// SDL's codes turned into the engine's; empty for the ones the engine
	// does not know
	std::optional<input::key> to_key(SDL_Scancode code) noexcept;
	// the key of the US layout typing the character of the keycode; the
	// key in `place` for a character the US layout does not have, and for
	// the keys typing no character
	input::key to_label(SDL_Keycode code, input::key place) noexcept;
	// SDL_KMOD_MODE is the AltGr of Linux; Windows sends AltGr as the right
	// Alt, which is AltGr only on some layouts (see layout_has_alt_gr())
	input::modifier to_modifiers(SDL_Keymod mods, bool right_alt_is_alt_gr = false) noexcept;
	// The keyboard layout types characters with AltGr: some key gives a
	// character with SDL_KMOD_MODE. SDL fills that level of its keymap
	// from the layout of the OS; it needs the video subsystem.
	bool layout_has_alt_gr() noexcept;
	std::optional<input::mouse_button> to_mouse_button(Uint8 button) noexcept;
	std::optional<input::gamepad_button> to_gamepad_button(Uint8 button) noexcept;
	std::optional<input::gamepad_axis> to_gamepad_axis(Uint8 axis) noexcept;
	// from -32768..32767 to -1..1, with +Y up on the sticks
	float to_axis_value(input::gamepad_axis axis, Sint16 value) noexcept;

	// Follows the state of a window through one of its events, with the
	// flags the window has, as the event is sent (SDL sets them first, and
	// sends the change of the mode before the move and the new size). The
	// moves and the sizes of a maximized window go to `maximized`, of a
	// normal one to `normal`; a minimized one keeps both, and its mode is
	// normal.
	void follow_window_state(app::window_state& state, SDL_WindowEvent const& event, SDL_WindowFlags flags) noexcept;

	// the input events of SDL as the engine's, or empty, if the event is
	// something else or names a code the engine does not know
	std::optional<app::event> to_input_event(SDL_Event const& event, bool right_alt_is_alt_gr = false) noexcept;
}  // namespace pyxel::sdl3
