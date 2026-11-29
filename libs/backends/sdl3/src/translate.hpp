// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <SDL3/SDL.h>
#include <optional>
#include <pyxel/app/event.hpp>

namespace pyxel::sdl3 {
	// SDL's codes turned into the engine's; empty for the ones the engine
	// does not know
	std::optional<input::key> to_key(SDL_Scancode code) noexcept;
	// the key of the US layout typing the character of the keycode; the
	// key in `place` for a character the US layout does not have, and for
	// the keys typing no character
	input::key to_label(SDL_Keycode code, input::key place) noexcept;
	input::modifier to_modifiers(SDL_Keymod mods) noexcept;
	std::optional<input::mouse_button> to_mouse_button(Uint8 button) noexcept;
	std::optional<input::gamepad_button> to_gamepad_button(Uint8 button) noexcept;
	std::optional<input::gamepad_axis> to_gamepad_axis(Uint8 axis) noexcept;
	// from -32768..32767 to -1..1, with +Y up on the sticks
	float to_axis_value(input::gamepad_axis axis, Sint16 value) noexcept;

	// the input events of SDL as the engine's, or empty, if the event is
	// something else or names a code the engine does not know
	std::optional<app::event> to_input_event(SDL_Event const& event) noexcept;
}  // namespace pyxel::sdl3
