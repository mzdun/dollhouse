// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include "system_font.hpp"

#ifdef _WIN32
#define NOMINMAX
#include <Windows.h>

#include <cwchar>
#include <memory>
#include <string>
#include <type_traits>
#endif

#include <cstdint>
#include <vector>

namespace pyxel::sdl3 {
#ifdef _WIN32
	namespace {
		// GDI answers with this, not with an HRESULT or a NULL
		inline constexpr DWORD gdi_error = GDI_ERROR;
		// the tag of the header of a TrueType collection, in the order
		// GetFontData() takes it
		inline constexpr DWORD ttc_tag = 0x66637474;  // "ttcf"

		std::string to_utf8(wchar_t const* text) {
			auto const length = static_cast<int>(std::wcslen(text));
			auto const size = WideCharToMultiByte(CP_UTF8, 0, text, length, nullptr, 0, nullptr, nullptr);
			std::string result(static_cast<size_t>(size), '\0');
			WideCharToMultiByte(CP_UTF8, 0, text, length, result.data(), size, nullptr, nullptr);
			return result;
		}

		struct release_dc {
			void operator()(HDC dc) const noexcept { ReleaseDC(nullptr, dc); }
		};
		struct delete_object {
			void operator()(HFONT font) const noexcept { DeleteObject(font); }
		};
		using screen_dc = std::unique_ptr<std::remove_pointer_t<HDC>, release_dc>;
		using font_handle = std::unique_ptr<std::remove_pointer_t<HFONT>, delete_object>;
	}  // namespace

	std::optional<app::font_file> system_ui_font() {
		// the metrics for 96 DPI, the scale of 1.0; the UI scales them for
		// the display itself
		NONCLIENTMETRICSW metrics{};
		metrics.cbSize = sizeof(metrics);
		if (!SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS, sizeof(metrics), &metrics, 0, USER_DEFAULT_SCREEN_DPI))
			return std::nullopt;

		screen_dc dc{GetDC(nullptr)};
		font_handle font{CreateFontIndirectW(&metrics.lfMessageFont)};
		if (!dc || !font) return std::nullopt;
		auto const previous = SelectObject(dc.get(), font.get());
		struct reselect {
			HDC dc;
			HGDIOBJ previous;
			~reselect() { SelectObject(dc, previous); }
		} const restore{dc.get(), previous};

		// a font of a collection starts at its own offset in the file
		if (GetFontData(dc.get(), ttc_tag, 0, nullptr, 0) != gdi_error) return std::nullopt;

		auto const size = GetFontData(dc.get(), 0, 0, nullptr, 0);
		if (size == gdi_error || size == 0) return std::nullopt;

		TEXTMETRICW text{};
		if (!GetTextMetricsW(dc.get(), &text)) return std::nullopt;

		app::font_file result{
		    .name = to_utf8(metrics.lfMessageFont.lfFaceName),
		    .data = std::vector<std::uint8_t>(size),
		    .size = static_cast<float>(text.tmHeight),
		};
		if (GetFontData(dc.get(), 0, 0, result.data.data(), size) != size) return std::nullopt;
		return result;
	}
#else
	std::optional<app::font_file> system_ui_font() { return std::nullopt; }
#endif
}  // namespace pyxel::sdl3
