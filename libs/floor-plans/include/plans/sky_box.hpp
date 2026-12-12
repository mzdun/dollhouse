// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <filesystem>
#include <optional>
#include <plans/settings.hpp>
#include <plans/values.hpp>
#include <pyxel/io/source_file.hpp>
#include <pyxel/math/glm.hpp>
#include <pyxel/scene.hpp>
#include <pyxel/sky_builder.hpp>
#include <stdexcept>
#include <stop_token>
#include <string>
#include <utility>

namespace plans {
	// Thrown by build_sky_map(), when a picture of the sky box cannot be
	// read; the sky box is then treated as if it was not given (see Sky box
	// in plans-schema.md).
	class sky_box_error : public std::runtime_error {
	public:
		sky_box_error(std::string const& message, resource picture)
		    : std::runtime_error{message}, picture_{std::move(picture)} {}

		resource const& picture() const noexcept { return picture_; }

	private:
		resource picture_{};
	};

	// The sky map of the pictures of the sky box, with the sun found in an
	// HDR picture, as pyxel::build_sky() makes it, in the directions of the
	// default `north`. Each picture goes to `files` before it is read. Empty,
	// if stopped.
	std::optional<pyxel::built_sky> build_sky_map(sky const& box,
	                                              pyxel::io::file_list& files,
	                                              std::stop_token const& token = {},
	                                              pyxel::sky_build_options options = {});

	// A direction in the world, as the compass of the plan has it, with
	// north at `north` on the plan (see sunlight).
	struct compass_aim {
		// degrees clockwise from north, from 0 to 360
		angle yaw{};
		// degrees above the horizon
		angle pitch{};

		bool operator==(compass_aim const&) const = default;
	};

	// normalized, in the world: the plan's X and Y are its X and Z, and +Y
	// is up
	glm::vec3 direction_of(compass_aim const& aim, angle north) noexcept;
	compass_aim compass_of(glm::vec3 const& direction, angle north) noexcept;

	// The seam of the sky box faces south, unless the viewer turns it: the
	// front side of a cube, where the left and right edges of a panorama
	// meet. With the default `north`, the sides lie as they are named.
	inline constexpr angle default_seam = 180.0_deg;

	// pyxel::lighting::sky_yaw, turning the seam of the sky box to the
	// compass direction `seam`
	float sky_yaw_of(angle north, angle seam = default_seam) noexcept;

	// The light of the sky box, for the scene shader: the sun of the `sun`
	// settings, or found in the HDR picture, and the sky around it, both
	// turned with `north` and `seam`. With an HDR picture, the settings not
	// given come from the picture, scaled, so the ambience is as set, or as
	// the intensity of the sun set asks, or else the default one. The
	// exposure shows a white surface facing the sun as the viewer's own
	// sun of 1 lux does, and the background is as bright as the light of
	// the sky. A sun below the horizon lights nothing.
	pyxel::lighting light_of(sky const& box, angle north, pyxel::built_sky const& built, angle seam = default_seam);
}  // namespace plans
