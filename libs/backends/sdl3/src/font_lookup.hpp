// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

// The parts of looking up the UI font of a Linux desktop, which do not talk
// to the system: what the desktop settings say, and what the font file
// says. Built everywhere, so they are tested everywhere.
namespace pyxel::sdl3::fonts {
	// the font the desktop asks for
	struct request {
		// the first family of the list
		std::string family{};
		// the size in points, at 96 DPI (as both GNOME and KDE count them)
		double points{};
		// OpenType weight: 400 regular, 700 bold
		int weight{400};
		bool italic{false};

		bool operator==(request const&) const = default;
	};

	// The size of the font, when the desktop does not tell (the default
	// of KDE; close to the 13 px of the font embedded in Dear ImGui).
	inline constexpr double default_points = 10.0;

	// A font description of Pango, as GNOME keeps it in the `font-name` key
	// of `org.gnome.desktop.interface`: "[FAMILY-LIST] [STYLE-OPTIONS]
	// [SIZE]", e.g. "Cantarell 11" or "DejaVu Sans Bold Italic 12px".
	std::optional<request> from_pango(std::string_view description);

	// The font string of Qt (QFont::toString), as KDE keeps it in the
	// `font` key of the `General` group of kdeglobals: "family,points,
	// pixels,style hint,weight,style,...", with the weight in the scale of
	// Qt 5 (50 regular, 75 bold) or of OpenType (Qt 6).
	std::optional<request> from_qt(std::string_view description);

	// The value of a key of a group of an INI file, as KDE writes them;
	// the "[$i]" markers on the keys are skipped.
	std::optional<std::string> ini_value(std::string_view text, std::string_view group, std::string_view key);

	// What Dear ImGui needs from a TrueType or OpenType file.
	struct metrics {
		std::uint16_t units_per_em{};
		// from `hhea`, as stb_truetype reads them
		std::int16_t ascent{};
		std::int16_t descent{};

		bool operator==(metrics const&) const = default;
	};

	// The metrics of the font at `index` of the file (0 for a file with
	// one font); empty, if the file is broken, or stb_truetype, which Dear
	// ImGui draws with, cannot draw it (no `glyf` or `CFF ` outlines, e.g.
	// a font with `CFF2` outlines only).
	std::optional<metrics> read_metrics(std::span<std::uint8_t const> data, std::uint32_t index);

	// The size Dear ImGui takes (the ascent and the descent, in pixels at
	// the scale of 1.0) of a font of `points` points (an em), multiplied by
	// `scale`.
	float imgui_size(metrics const& font, double points, double scale = 1.0);
}  // namespace pyxel::sdl3::fonts
