// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include "images.hpp"

#include <assimp/texture.h>
#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <memory>
#include <optional>
#include <pyxel/io/picture.hpp>
#include <span>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

// the files are read here, so stb_image needs no stdio; static, so its
// functions cannot clash with the copy Assimp may link in
#define STBI_NO_STDIO
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
// stb_image reads the callbacks of its context only for the callback
// loaders; GCC, inlining stbi_load_from_memory, cannot see that
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmaybe-uninitialized"
#endif
#include <stb_image.h>
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic pop
#endif

namespace pyxel::io::images {
	namespace {
		struct stbi_free {
			void operator()(stbi_uc* pixels) const noexcept { stbi_image_free(pixels); }
		};
		using pixels_ptr = std::unique_ptr<stbi_uc, stbi_free>;
		static_assert(sizeof(pixels_ptr) == sizeof(stbi_uc*));

		struct stbi_free_float {
			void operator()(float* pixels) const noexcept { stbi_image_free(pixels); }
		};
		using float_pixels_ptr = std::unique_ptr<float, stbi_free_float>;
		static_assert(sizeof(float_pixels_ptr) == sizeof(float*));

		std::optional<std::vector<unsigned char>> bytes_of(std::filesystem::path const& path) {
			std::ifstream file{path, std::ios::binary};
			if (!file) return std::nullopt;
			// not through std::istreambuf_iterator: inlined at -O2 and up, it
			// trips GCC's -Wnull-dereference inside <streambuf>
			std::ostringstream buffer{};
			buffer << file.rdbuf();
			auto const text = std::move(buffer).str();
			return std::vector<unsigned char>{text.begin(), text.end()};
		}

		// The Orientation of the EXIF block of a JPEG file, 1 to 8, as TIFF
		// has it; 1, the picture as it is kept, for any other file, or for
		// a tag missing or out of the range.
		unsigned exif_orientation(std::span<unsigned char const> bytes) {
			auto const big = [](std::span<unsigned char const> at) {
				return static_cast<unsigned>(at[0] << 8 | at[1]);
			};
			if (bytes.size() < 4 || bytes[0] != 0xFF || bytes[1] != 0xD8) return 1;

			size_t index = 2;
			while (index + 4 <= bytes.size()) {
				if (bytes[index] != 0xFF) return 1;
				auto const marker = bytes[index + 1];
				// a fill byte before the marker
				if (marker == 0xFF) {
					++index;
					continue;
				}
				// the picture starts, or the file ends, with no EXIF block
				if (marker == 0xDA || marker == 0xD9) return 1;
				auto const length = big(bytes.subspan(index + 2));
				if (length < 2 || index + 2 + length > bytes.size()) return 1;
				auto const segment = bytes.subspan(index + 4, length - 2);
				index += 2 + length;

				static constexpr std::array<unsigned char, 6> exif{'E', 'x', 'i', 'f', 0, 0};
				if (marker != 0xE1 || segment.size() < exif.size() + 8 ||
				    !std::ranges::equal(segment.first(exif.size()), exif))
					continue;

				auto const tiff = segment.subspan(exif.size());
				auto const little = tiff[0] == 'I' && tiff[1] == 'I';
				if (!little && (tiff[0] != 'M' || tiff[1] != 'M')) return 1;
				auto const read16 = [&](size_t at) -> std::optional<unsigned> {
					if (at + 2 > tiff.size()) return std::nullopt;
					return little ? static_cast<unsigned>(tiff[at] | tiff[at + 1] << 8) : big(tiff.subspan(at));
				};
				auto const read32 = [&](size_t at) -> std::optional<size_t> {
					auto const first = read16(at);
					auto const second = read16(at + 2);
					if (!first || !second) return std::nullopt;
					return little ? size_t{*second} << 16 | *first : size_t{*first} << 16 | *second;
				};

				auto const ifd = read32(4);
				auto const count = ifd ? read16(*ifd) : std::nullopt;
				if (!count) return 1;
				for (size_t entry = 0; entry < *count; ++entry) {
					auto const at = *ifd + 2 + entry * 12;
					auto const tag = read16(at);
					if (!tag) return 1;
					// a SHORT, kept in the entry itself
					if (*tag != 0x0112) continue;
					auto const value = read16(at + 8);
					return value && *value >= 1 && *value <= 8 ? *value : 1;
				}
				return 1;
			}
			return 1;
		}

		// The picture turned and mirrored the way the EXIF Orientation shows
		// it: the pixel of the result at (x, y) comes from the one at
		// (from_x, from_y) of the picture as it is kept.
		void upright(image& picture, unsigned orientation) {
			if (orientation <= 1 || orientation > 8) return;
			auto const width = picture.width;
			auto const height = picture.height;
			auto const swapped = orientation >= 5;
			auto const result_width = swapped ? height : width;
			auto const result_height = swapped ? width : height;

			std::vector<std::uint8_t> pixels(picture.pixels.size());
			for (unsigned y = 0; y < result_height; ++y) {
				for (unsigned x = 0; x < result_width; ++x) {
					auto const [from_x, from_y] = [&]() -> std::pair<unsigned, unsigned> {
						switch (orientation) {
							case 2:  // mirrored left to right
								return {width - 1 - x, y};
							case 3:  // turned by 180 degrees
								return {width - 1 - x, height - 1 - y};
							case 4:  // mirrored top to bottom
								return {x, height - 1 - y};
							case 5:  // mirrored along the diagonal from the top left
								return {y, x};
							case 6:  // turned clockwise by 90 degrees
								return {y, height - 1 - x};
							case 7:  // mirrored along the diagonal from the top right
								return {width - 1 - y, height - 1 - x};
							default:  // 8: turned counter-clockwise by 90 degrees
								return {width - 1 - y, x};
						}
					}();
					auto const from = (static_cast<size_t>(from_y) * width + from_x) * 4;
					auto const to = (static_cast<size_t>(y) * result_width + x) * 4;
					std::copy_n(picture.pixels.begin() + static_cast<std::ptrdiff_t>(from), 4,
					            pixels.begin() + static_cast<std::ptrdiff_t>(to));
				}
			}
			picture.width = result_width;
			picture.height = result_height;
			picture.pixels = std::move(pixels);
		}

		// the sRGB transfer function, undone, for every 8-bit value
		std::array<float, 256> const& srgb_to_linear() {
			static auto const table = [] {
				std::array<float, 256> result{};
				for (size_t index = 0; index < result.size(); ++index) {
					auto const value = static_cast<double>(index) / 255.0;
					result[index] =
					    static_cast<float>(value <= 0.04045 ? value / 12.92 : std::pow((value + 0.055) / 1.055, 2.4));
				}
				return result;
			}();
			return table;
		}
	}  // namespace

	std::optional<image> decode(std::span<unsigned char const> bytes, std::string name) {
		if (bytes.empty() || bytes.size() > static_cast<size_t>(INT_MAX)) return std::nullopt;

		int width{};
		int height{};
		int channels{};
		pixels_ptr const pixels{
		    stbi_load_from_memory(bytes.data(), static_cast<int>(bytes.size()), &width, &height, &channels, 4)};
		if (!pixels || width <= 0 || height <= 0) return std::nullopt;

		auto const size = static_cast<size_t>(width) * static_cast<size_t>(height) * 4;
		return image{
		    .name = std::move(name),
		    .width = static_cast<unsigned>(width),
		    .height = static_cast<unsigned>(height),
		    .pixels = {pixels.get(), pixels.get() + size},
		};
	}

	std::optional<image> read(std::filesystem::path const& path, std::string name) {
		auto const bytes = bytes_of(path);
		if (!bytes) return std::nullopt;
		return decode(*bytes, std::move(name));
	}

	std::optional<image> from_embedded(aiTexture const& texture, std::string name) {
		// a height of zero: the bytes of a file, mWidth of them
		if (texture.mHeight == 0) {
			auto const* bytes = reinterpret_cast<unsigned char const*>(texture.pcData);
			return decode({bytes, texture.mWidth}, std::move(name));
		}

		image result{.name = std::move(name), .width = texture.mWidth, .height = texture.mHeight};
		auto const count = static_cast<size_t>(texture.mWidth) * texture.mHeight;
		result.pixels.reserve(count * 4);
		for (size_t index = 0; index < count; ++index) {
			auto const& texel = texture.pcData[index];
			result.pixels.insert(result.pixels.end(), {texel.r, texel.g, texel.b, texel.a});
		}
		return result;
	}
}  // namespace pyxel::io::images

namespace pyxel::io {
	std::optional<radiance_picture> decode_radiance(std::span<unsigned char const> bytes) {
		if (bytes.empty() || bytes.size() > static_cast<size_t>(INT_MAX)) return std::nullopt;
		auto const length = static_cast<int>(bytes.size());

		int width{};
		int height{};
		int channels{};
		radiance_picture result{.hdr = stbi_is_hdr_from_memory(bytes.data(), length) != 0};
		if (result.hdr) {
			images::float_pixels_ptr const pixels{
			    stbi_loadf_from_memory(bytes.data(), length, &width, &height, &channels, 3)};
			if (!pixels || width <= 0 || height <= 0) return std::nullopt;
			auto const count = static_cast<size_t>(width) * static_cast<size_t>(height);
			result.texels.reserve(count);
			for (size_t index = 0; index < count; ++index) {
				auto const* texel = pixels.get() + index * 3;
				// a negative or a broken value lights nothing
				auto const clean = [](float value) { return std::isfinite(value) ? std::max(value, 0.0f) : 0.0f; };
				result.texels.emplace_back(clean(texel[0]), clean(texel[1]), clean(texel[2]));
			}
		} else {
			images::pixels_ptr const pixels{stbi_load_from_memory(bytes.data(), length, &width, &height, &channels, 3)};
			if (!pixels || width <= 0 || height <= 0) return std::nullopt;
			auto const& linear = images::srgb_to_linear();
			auto const count = static_cast<size_t>(width) * static_cast<size_t>(height);
			result.texels.reserve(count);
			for (size_t index = 0; index < count; ++index) {
				auto const* texel = pixels.get() + index * 3;
				result.texels.emplace_back(linear[texel[0]], linear[texel[1]], linear[texel[2]]);
			}
		}
		result.width = static_cast<unsigned>(width);
		result.height = static_cast<unsigned>(height);
		return result;
	}

	std::optional<radiance_picture> read_radiance(std::filesystem::path const& path) {
		auto const bytes = images::bytes_of(path);
		if (!bytes) return std::nullopt;
		return decode_radiance(*bytes);
	}

	std::optional<gfx::loaded_model::image> read_image(std::filesystem::path const& path) {
		auto const bytes = images::bytes_of(path);
		if (!bytes) return std::nullopt;
		auto const name = path.generic_u8string();
		auto result = images::decode(*bytes, {name.begin(), name.end()});
		if (result) images::upright(*result, images::exif_orientation(*bytes));
		return result;
	}
}  // namespace pyxel::io
