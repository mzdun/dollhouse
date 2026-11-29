// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <optional>
#include <pyxel/app/backends.hpp>

namespace pyxel::sdl3 {
	// Windows: the font of the message boxes (Segoe UI on Windows 10 and 11),
	// at its size for 96 DPI, read whole from GDI; empty for a font in a
	// TrueType collection, which would need its index in the file.
	// Elsewhere: empty, until the native fonts are looked up there
	// (fontconfig, Core Text).
	std::optional<app::font_file> system_ui_font();
}  // namespace pyxel::sdl3
