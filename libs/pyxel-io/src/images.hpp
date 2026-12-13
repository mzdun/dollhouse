// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <filesystem>
#include <optional>
#include <pyxel/gfx/loaded_model.hpp>
#include <span>
#include <string>

struct aiTexture;

// The images of the textures, decoded into the RGBA of loaded_model::image
// by stb_image: PNG and JPEG, which glTF 2 has, and the BMP, TGA, GIF, PSD,
// HDR and PNM other formats may point at. Every function is empty for the
// data it cannot decode.
namespace pyxel::io::images {
	using image = gfx::loaded_model::image;

	// an image file, as it is kept in a file or in a glb
	std::optional<image> decode(std::span<unsigned char const> bytes, std::string name);
	std::optional<image> read(std::filesystem::path const& path, std::string name);
	// An image Assimp keeps in the scene: compressed, as a glb has it, or as
	// the BGRA texels of another format.
	std::optional<image> from_embedded(aiTexture const& texture, std::string name);

	// The Orientation of the EXIF block of a JPEG file, 1 to 8, as TIFF
	// has it; 1, the picture as it is kept, for any other file, or for
	// a tag missing or out of the range.
	unsigned exif_orientation(std::span<unsigned char const> bytes);
}  // namespace pyxel::io::images
