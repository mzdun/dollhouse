// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <array>
#include <cstddef>
#include <optional>
#include <pyxel/math/glm.hpp>
#include <span>

namespace pyxel {
	// The sky around the scene, made by tools/prepare_sky.py: the light
	// coming from every direction, which takes the place of the uniform
	// ambient light. Its radiance is 1 on average; the scene shader
	// multiplies it by the ambient illuminance / π, so a sky of 1
	// everywhere lights the scene as the uniform ambient light does.
	struct sky_map {
		static constexpr unsigned faces = 6;
		// the irradiance from the spherical harmonics in `irradiance`
		static constexpr unsigned harmonics = 9;

		// the faces of the first level are size by size texels
		unsigned size{};
		// level n is size >> n wide, and is the reflection off a surface of
		// a perceptual roughness of n / (levels - 1)
		unsigned levels{};
		// The median luminance of the radiance, by solid angle: what most
		// of the sky is like, without the few bright lights, which make up
		// most of its average of 1. The background is shown relative to it
		// (see lighting::background_stops).
		float median{1.0f};
		// The irradiance on a surface, as the coefficients of the real
		// spherical harmonics, in the order 00, 1-1, 10, 11, 2-2, 2-1, 20,
		// 21, 22, with the convolution with the cosine in them; π on
		// average, over every direction.
		std::array<glm::vec3, harmonics> irradiance{};
		// The texels, as R11G11B10_UFLOAT, little-endian: level by level,
		// face by face (+X, -X, +Y, -Y, +Z, -Z, as the cube maps of D3D and
		// Vulkan have them), row by row.
		std::span<std::byte const> texels{};

		// the bytes of one face of one level, which has to be in the sky
		std::span<std::byte const> face(unsigned level, unsigned index) const noexcept;
	};

	// The sky in `bytes`, written by tools/prepare_sky.py, pointing into
	// them; none, if they are not one.
	std::optional<sky_map> read_sky_map(std::span<std::byte const> bytes) noexcept;
}  // namespace pyxel
