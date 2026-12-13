// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <plans/diagnostics.hpp>
#include <plans/project.hpp>
#include <plans/values.hpp>
#include <string>
#include <variant>

namespace plans {
	// see Paint in plans-schema.md
	struct paint {
		plans::color color{};
		double alpha{1.0};
		double roughness{1.0};
		double metallic{0.0};

		bool operator==(paint const&) const = default;
	};

	struct grout {
		static constexpr length default_depth = 0.2_cm;

		length width{};
		plans::color color{};
		length depth{default_depth};

		bool operator==(grout const&) const = default;
	};

	// A fraction in [0, 1] for the whole tile, or a grayscale picture of
	// a single tile giving it for every texel.
	using fraction_or_map = std::variant<double, resource>;

	// see Tiles in plans-schema.md
	struct tiles {
		// of a single tile, without the grout
		size_2d size{};
		// `base`
		resource base{};
		// `bump map`
		std::optional<resource> bump_map{};
		// `max depth`, given exactly when the `bump_map` is
		std::optional<length> max_depth{};
		// `roughness` or `roughness map`
		fraction_or_map roughness{1.0};
		// `metallic` or `metallic map`
		fraction_or_map metallic{0.0};
		// `offset.x` and `offset.y`; one of them at most
		std::optional<length> offset_x{};
		std::optional<length> offset_y{};
		// nothing also for a grout narrower than 1 millimeter, which is
		// treated as if it was not used
		std::optional<plans::grout> grout{};

		bool operator==(tiles const&) const = default;
	};

	struct material {
		std::string name{};
		// empty, when the material has no `description`
		std::string description{};
		location where{};
		std::variant<paint, tiles> look{};

		bool operator==(material const&) const = default;
	};

	// the `materials` of a project, by name
	using material_library = std::map<std::string, material, std::less<>>;

	// Reads the combined `materials` of a project read by read_project().
	// A material the JSON Schema refuses is left out, as if it was not
	// there, and left for verify_project() to report; a face naming it
	// then gets the deliberately distinct material.
	std::shared_ptr<material_library const> read_materials(project const& project);
}  // namespace plans
