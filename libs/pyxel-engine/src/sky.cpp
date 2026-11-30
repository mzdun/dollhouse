// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <bit>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <optional>
#include <pyxel/sky.hpp>
#include <span>

namespace pyxel {
	namespace {
		// the file is little-endian, as is every machine it runs on
		static_assert(std::endian::native == std::endian::little);

		constexpr size_t texel_bytes = 4;
		// "SKY1", the size, the levels, the median, then the harmonics as
		// RGB + 0
		constexpr size_t header_bytes = 16 + sky_map::harmonics * 16;

		template <typename Value>
		Value read(std::span<std::byte const> bytes, size_t offset) noexcept {
			Value value{};
			std::memcpy(&value, bytes.data() + offset, sizeof(value));
			return value;
		}

		// the bytes of the faces of the levels before `level`
		size_t level_offset(unsigned size, unsigned level) noexcept {
			size_t offset = 0;
			for (unsigned index = 0; index < level; ++index) {
				auto const side = static_cast<size_t>(size >> index);
				offset += sky_map::faces * side * side * texel_bytes;
			}
			return offset;
		}
	}  // namespace

	std::span<std::byte const> sky_map::face(unsigned level, unsigned index) const noexcept {
		auto const side = static_cast<size_t>(size >> level);
		auto const face_bytes = side * side * texel_bytes;
		return texels.subspan(level_offset(size, level) + index * face_bytes, face_bytes);
	}

	std::optional<sky_map> read_sky_map(std::span<std::byte const> bytes) noexcept {
		if (bytes.size() < header_bytes || std::memcmp(bytes.data(), "SKY1", 4) != 0) return std::nullopt;

		sky_map result{};
		result.size = read<std::uint32_t>(bytes, 4);
		result.levels = read<std::uint32_t>(bytes, 8);
		result.median = read<float>(bytes, 12);
		// every level halves the one before, down to a single texel at most
		if (result.levels == 0 || result.levels > 16 || !std::has_single_bit(result.size) ||
		    (result.size >> (result.levels - 1)) == 0)
			return std::nullopt;
		// the background is divided by it
		if (!std::isfinite(result.median) || result.median <= 0.0f) return std::nullopt;

		for (unsigned index = 0; index < sky_map::harmonics; ++index) {
			auto const offset = 16 + index * 16;
			result.irradiance[index] = {read<float>(bytes, offset), read<float>(bytes, offset + 4),
			                            read<float>(bytes, offset + 8)};
		}

		auto const texels = bytes.subspan(header_bytes);
		if (texels.size() != level_offset(result.size, result.levels)) return std::nullopt;
		result.texels = texels;
		return result;
	}
}  // namespace pyxel
