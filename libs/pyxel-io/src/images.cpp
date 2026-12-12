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
#include <pyxel/io/picture.hpp>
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
}  // namespace pyxel::io
