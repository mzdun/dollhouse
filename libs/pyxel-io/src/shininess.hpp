// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <algorithm>
#include <cmath>

// The Phong shininess of the formats without the metallic/roughness
// materials (OBJ, FBX, 3DS, Collada), against the roughness of glTF 2, as
// Assimp's glTF 2 exporter turns one into the other: roughness =
// 1 - sqrt(shininess / 1000), for a shininess of 0 to 1000, the range of Ns
// in an MTL file. Paints are written with both, so the exporter and the
// importers of either kind read the same surface.
namespace pyxel::io::shininess {
	inline constexpr float max = 1000.0f;

	// a roughness out of [0, 1] is clamped first
	inline float from_roughness(float roughness) noexcept {
		auto const smoothness = 1.0f - std::clamp(roughness, 0.0f, 1.0f);
		return max * smoothness * smoothness;
	}

	// a shininess out of [0, max] is clamped first
	inline float to_roughness(float shininess) noexcept {
		return 1.0f - std::sqrt(std::clamp(shininess, 0.0f, max) / max);
	}
}  // namespace pyxel::io::shininess
