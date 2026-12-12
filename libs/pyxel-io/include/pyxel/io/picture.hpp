// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <filesystem>
#include <optional>
#include <pyxel/math/glm.hpp>
#include <span>
#include <vector>

namespace pyxel::io {
	// A picture, as the light it shows: linear RGB, row by row from the
	// top, each row from the left.
	struct radiance_picture {
		unsigned width{};
		unsigned height{};
		std::vector<glm::vec3> texels{};
		// a Radiance HDR picture, with the light as it was taken; any other
		// picture is an ordinary one, from black to white
		bool hdr{};

		glm::vec3 const& at(unsigned x, unsigned y) const noexcept {
			return texels[static_cast<size_t>(y) * width + x];
		}
	};

	// A picture file, decoded by stb_image: a Radiance HDR picture as it
	// is, any other one (PNG, JPEG, ...) from sRGB; the alpha is dropped.
	// Empty for the data it cannot decode.
	std::optional<radiance_picture> decode_radiance(std::span<unsigned char const> bytes);
	// the same, for a file; empty, if it cannot be read, too
	std::optional<radiance_picture> read_radiance(std::filesystem::path const& path);
}  // namespace pyxel::io
