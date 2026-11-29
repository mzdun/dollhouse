// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <optional>
#include <pyxel/app/backends.hpp>

namespace pyxel::sdl3 {
	// Windows: the font of the message boxes (Segoe UI on Windows 10 and 11),
	// at its size for 96 DPI, read whole from GDI; empty for a font in a
	// TrueType collection, which would need its index in the file.
	// Linux: the font of the desktop, as the XDG Desktop Portal tells it
	// (GNOME or KDE settings), or kdeglobals without the portal, matched
	// to a file by fontconfig; the sans serif font of fontconfig, when the
	// desktop does not tell. Empty without fontconfig, or for a font
	// stb_truetype cannot draw.
	// Elsewhere: empty, until the native fonts are looked up there
	// (Core Text).
	std::optional<app::font_file> system_ui_font();
}  // namespace pyxel::sdl3
