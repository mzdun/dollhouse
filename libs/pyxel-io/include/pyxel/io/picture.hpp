// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <filesystem>
#include <optional>
#include <pyxel/gfx/loaded_model.hpp>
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

	// A picture file, decoded by stb_image into the RGBA of a texture, with
	// the color channels as the file has them, named after the path in
	// UTF-8. A JPEG file is turned and mirrored the way the Orientation of
	// its EXIF block shows it, as the viewers of pictures do, unlike the
	// images of a model. Empty, if it cannot be read or decoded.
	std::optional<gfx::loaded_model::image> read_image(std::filesystem::path const& path);
}  // namespace pyxel::io
