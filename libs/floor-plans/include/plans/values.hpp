// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <plans/diagnostics.hpp>
#include <pyxel/math/glm.hpp>
#include <pyxel/math/value.hpp>
#include <string>
#include <vector>

// The values shared by the settings, the materials and the floor plan.
namespace plans {
	using pyxel::math::operator""_cm;
	using pyxel::math::operator""_deg;
	using length = pyxel::math::centimeters_f;
	using angle = pyxel::math::degrees;

	constexpr inline angle as_deg(double value) { return angle{value}; }
	constexpr inline length as_cm(double value) { return length{value}; }

	// Aggregates, so that a single length does not turn into a point or a
	// size with the other side silently left at zero.
	struct point_2d {
		length x{};
		length y{};

		constexpr bool operator==(point_2d const&) const noexcept = default;

		glm::vec2 to_glm() const noexcept {
			return glm::vec2{static_cast<float>(x.count()), static_cast<float>(y.count())};
		}

		point_2d& operator+=(point_2d const& rhs) noexcept {
			x += rhs.x;
			y += rhs.y;
			return *this;
		}
		point_2d& operator-=(point_2d const& rhs) noexcept {
			x -= rhs.x;
			y -= rhs.y;
			return *this;
		}
		friend point_2d operator+(point_2d const& lhs, point_2d const& rhs) noexcept { return point_2d{lhs} += rhs; }
		friend point_2d operator-(point_2d const& lhs, point_2d const& rhs) noexcept { return point_2d{lhs} -= rhs; }
	};

	struct size_2d {
		length width{};
		length height{};

		constexpr bool operator==(size_2d const&) const noexcept = default;
	};

	// A file the project names: a picture, a texture or a model, against
	// the directory of the file naming it (see Paths in plans-schema.md).
	// Nothing checks here that it exists.
	struct resource {
		std::filesystem::path path{};
		location where{};

		bool operator==(resource const&) const = default;
	};

	// sRGB, from "#rrggbb" or [<r>, <g>, <b>]
	struct color {
		std::uint8_t r{};
		std::uint8_t g{};
		std::uint8_t b{};

		bool operator==(color const&) const = default;
	};

	// A point of the profile of a plinth or a molding, in centimeters
	// (see Plinths and moldings in plans-schema.md).
	struct profile_point {
		// from the wall
		length depth{};
		// from the floor (plinth) or the ceiling (molding)
		length height{};

		bool operator==(profile_point const&) const = default;
	};

	struct strip {
		// closed as Plinths and moldings in plans-schema.md says: starting
		// on the floor or the ceiling and ending on the wall; a
		// `[<depth>, <height>]` rectangle is the points (depth, 0),
		// (depth, height) and (0, height)
		std::vector<profile_point> profile{};
		std::optional<std::string> material{};

		bool operator==(strip const&) const = default;
	};

	// The plinth or the molding of a room or a face override: not given,
	// so the one it falls back on is used; `none`, which removes that one;
	// or its own.
	struct strip_override {
		enum class mode { inherit, none, own };

		mode use{mode::inherit};
		// with mode::own
		strip own{};

		bool operator==(strip_override const&) const = default;
	};

	// the materials of the floor, the walls and the ceiling, by name
	struct face_materials {
		std::optional<std::string> floor{};
		std::optional<std::string> walls{};
		std::optional<std::string> ceiling{};

		bool operator==(face_materials const&) const = default;
	};
}  // namespace plans
