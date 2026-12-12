// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <cstddef>
#include <functional>
#include <optional>
#include <pyxel/math/glm.hpp>
#include <pyxel/sky.hpp>
#include <stop_token>
#include <vector>

namespace pyxel {
	// The radiance of a picture of the sky, looking along a unit direction,
	// in the space of the sky: +Y up, the middle of an equirectangular
	// picture along -Z (see tools/prepare_sky.py).
	using sky_source = std::function<glm::vec3(glm::vec3 const& direction)>;

	struct sky_build_options {
		// the faces of the first level; a power of two
		unsigned size{512};
		// level n is the reflection off a surface of a perceptual roughness
		// of n / (levels - 1); at most as many as halve the size down to 1
		unsigned levels{6};
		// the directions each texel of a rough level is filtered from
		unsigned samples{128};
		// The brightest spot of the picture is the sun: cut out of the sky
		// (see built_sky::sun), so it does not light the scene twice, once
		// as the sun and once as the sky. For the HDR pictures; an ordinary
		// one cannot hold the light of the sun.
		bool find_sun{false};
	};

	// The sun found in the picture, in the units of the picture.
	struct found_sun {
		// towards the sun, in the space of the sky; normalized
		glm::vec3 towards{0.0f, 1.0f, 0.0f};
		// on a surface facing the sun
		glm::vec3 illuminance{};
	};

	struct built_sky {
		// as tools/prepare_sky.py writes them, for read_sky_map()
		std::vector<std::byte> bytes{};
		// the luminance of the picture, which is 1 in the sky map: its
		// average over the whole sphere, without the sun found in it; 0
		// for a black picture, which becomes a sky of 1 everywhere
		float scale{};
		std::optional<found_sun> sun{};
	};

	// The sky of the scene shader, made from the picture, as
	// tools/prepare_sky.py makes it from an HDR file: a cube map of the
	// reflections off ever rougher surfaces, and the spherical harmonics of
	// the light the picture casts on a diffuse surface. Uses every core.
	// Empty, if stopped.
	std::optional<built_sky> build_sky(sky_source const& source,
	                                   sky_build_options const& options = {},
	                                   std::stop_token const& token = {});

	// The irradiance of the sky on a surface facing `normal`, in the space
	// of the sky, from the spherical harmonics of the map: π everywhere,
	// for a sky of 1 everywhere, as the scene shader has it.
	glm::vec3 irradiance_at(sky_map const& map, glm::vec3 const& normal) noexcept;
}  // namespace pyxel
