// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include "system_font.hpp"

namespace pyxel::sdl3 {
	// no lookup of the native fonts here yet (Core Text, on macOS)
	std::optional<app::font_file> system_ui_font() { return std::nullopt; }
}  // namespace pyxel::sdl3
