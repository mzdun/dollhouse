// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <array>
#include <cstddef>
#include <optional>
#include <pyxel/gfx/interactions.hpp>
#include <string_view>
#include <utility>

// The names docs/model-interactions.md gives to the types and the directions
// of the slots: written by the exporter, read by the parser and quoted by the
// rules, all from the one table of each, so they cannot drift apart.
namespace pyxel::io::interactions {
	// by the values of gfx::interactions::slot_type
	inline constexpr auto slot_type_names = [] {
		using namespace std::literals;
		return std::array{"float"sv, "factor"sv, "boolean"sv, "angle"sv, "length"sv, "offset"sv};
	}();

	// by the values of gfx::interactions::direction
	inline constexpr auto direction_names = [] {
		using namespace std::literals;
		return std::array{"input"sv, "output"sv, "variable"sv};
	}();

	// the value named, or nothing, for a name not in the table
	template <typename Enum, size_t Size>
	constexpr std::optional<Enum> enum_of(std::array<std::string_view, Size> const& names,
	                                      std::string_view name) noexcept {
		for (size_t index = 0; index < Size; ++index) {
			if (names[index] == name) return static_cast<Enum>(index);
		}
		return std::nullopt;
	}

	constexpr std::string_view name_of(gfx::interactions::slot_type type) noexcept {
		return slot_type_names[std::to_underlying(type)];
	}

	constexpr std::string_view name_of(gfx::interactions::direction direction) noexcept {
		return direction_names[std::to_underlying(direction)];
	}

	constexpr std::optional<gfx::interactions::slot_type> slot_type_of(std::string_view name) noexcept {
		return enum_of<gfx::interactions::slot_type>(slot_type_names, name);
	}

	constexpr std::optional<gfx::interactions::direction> direction_of(std::string_view name) noexcept {
		return enum_of<gfx::interactions::direction>(direction_names, name);
	}
}  // namespace pyxel::io::interactions
