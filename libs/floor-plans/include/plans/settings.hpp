// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <cstddef>
#include <memory>
#include <optional>
#include <plans/diagnostics.hpp>
#include <plans/materials.hpp>
#include <plans/project.hpp>
#include <plans/values.hpp>
#include <string>
#include <vector>

namespace plans {
	struct house_defaults {
		std::optional<length> wall_width{};
		std::optional<length> wall_height{};
		face_materials materials{};
		// `none` and no value alike: a room without its own has none
		std::optional<strip> plinth{};
		std::optional<strip> molding{};

		bool operator==(house_defaults const&) const = default;
	};

	// The sun of the sky box. A property not set is the default with an
	// ordinary picture, and the value found in the picture with an HDR one.
	struct sunlight {
		static constexpr angle default_yaw = 225.0_deg;  // SW
		static constexpr angle default_pitch = 45.0_deg;
		static constexpr double default_intensity = 80000.0;
		static constexpr double default_ambience = 15000.0;

		// degrees clockwise from north; a point of the compass rose is
		// turned into its degrees
		std::optional<angle> yaw{};
		// degrees above the horizon
		std::optional<angle> pitch{};
		// lux
		std::optional<double> intensity{};
		std::optional<double> ambience{};

		bool operator==(sunlight const&) const = default;
	};

	// the sides of a `cube`, in the order of sky::pictures
	enum class cube_side : std::size_t { left, right, back, front, down, up };

	struct sky {
		enum class layout { cube, cross, panorama, hdri };

		layout kind{layout::cross};
		// six for a cube, in the order of cube_side; one otherwise
		std::vector<resource> pictures{};
		sunlight sun{};

		resource const& side(cube_side which) const { return pictures.at(static_cast<std::size_t>(which)); }

		bool operator==(sky const&) const = default;
	};

	// see Cameras in plans-schema.md
	struct camera {
		static constexpr length default_elevation = 160.0_cm;
		static constexpr angle default_fovy = 60.0_deg;

		std::string name{};
		location where{};
		// with a room, `offset` is measured from its origin; without one,
		// from the origin of the plan
		std::optional<std::string> room{};
		// on the plan, in centimeters
		point_2d offset{};
		length elevation{default_elevation};
		// degrees on the plan, as the direction of a wall
		angle yaw{};
		angle pitch{};
		angle roll{};
		angle fovy{default_fovy};

		bool operator==(camera const&) const = default;
	};

	// The general properties of a project: the top of the files, the
	// `defaults`, the `sky-box` and the `cameras`, combined as Combining
	// files in plans-schema.md says, and the materials they name.
	struct settings {
		static constexpr angle default_north = -90.0_deg;

		std::optional<std::string> title{};
		// degrees on the plan
		angle north{default_north};
		house_defaults defaults{};
		// nothing without a `sky-box`, or with one the JSON Schema refuses
		std::optional<sky> sky_box{};
		// the first one is the camera to start with
		std::vector<camera> cameras{};
		// shared with the floor plan; never null after read_settings()
		std::shared_ptr<material_library const> materials{};

		bool operator==(settings const&) const = default;
	};

	// Reads the settings from a project read by read_project(), with the
	// materials from read_materials(). A value of another shape than the
	// JSON Schema allows is skipped, as if it was not there, and left for
	// verify_project() to report; so is a sky box with a picture of a wrong
	// path, or without a picture, and a camera without a `name` or an
	// `offset`.
	settings read_settings(project const& project, std::shared_ptr<material_library const> materials);
}  // namespace plans
