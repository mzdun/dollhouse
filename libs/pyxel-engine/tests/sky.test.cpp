// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gtest/gtest.h>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <pyxel/sky.hpp>
#include <vector>

namespace pyxel::testing {
	namespace {
		void append(std::vector<std::byte>& bytes, void const* data, size_t size) {
			// not through insert(): inlined at -O2 and up, its reallocation
			// trips GCC's -Wstringop-overflow inside <bits/stl_algobase.h>
			auto const offset = bytes.size();
			bytes.resize(offset + size);
			std::memcpy(bytes.data() + offset, data, size);
		}

		template <typename Value>
		void append(std::vector<std::byte>& bytes, Value value) {
			append(bytes, &value, sizeof(value));
		}

		// a sky as tools/prepare_sky.py writes it; every texel holds the
		// number of its level, face and index, as 0xLLFFIIII
		std::vector<std::byte> sky_file(std::uint32_t size, std::uint32_t levels, float median = 0.375f) {
			std::vector<std::byte> bytes;
			append(bytes, "SKY1", 4);
			append(bytes, size);
			append(bytes, levels);
			append(bytes, median);
			for (unsigned index = 0; index < sky_map::harmonics; ++index) {
				auto const value = static_cast<float>(index);
				append(bytes, value);
				append(bytes, value + 0.25f);
				append(bytes, value + 0.5f);
				append(bytes, 0.0f);
			}
			for (std::uint32_t level = 0; level < levels; ++level) {
				auto const side = size >> level;
				for (std::uint32_t face = 0; face < sky_map::faces; ++face) {
					for (std::uint32_t index = 0; index < side * side; ++index)
						append(bytes, level << 24 | face << 16 | index);
				}
			}
			return bytes;
		}

		std::uint32_t texel_of(std::span<std::byte const> bytes, size_t index) {
			std::uint32_t value{};
			std::memcpy(&value, bytes.data() + index * 4, 4);
			return value;
		}

		TEST(sky_map, reads_the_header) {
			auto const bytes = sky_file(4, 3);
			auto const sky = read_sky_map(bytes);
			ASSERT_TRUE(sky);
			EXPECT_EQ(sky->size, 4u);
			EXPECT_EQ(sky->levels, 3u);
			EXPECT_EQ(sky->median, 0.375f);
			EXPECT_EQ(sky->irradiance[0], glm::vec3(0.0f, 0.25f, 0.5f));
			EXPECT_EQ(sky->irradiance[8], glm::vec3(8.0f, 8.25f, 8.5f));
			// 6 faces of 16, 4 and 1 texels
			EXPECT_EQ(sky->texels.size(), 6u * (16 + 4 + 1) * 4);
		}

		TEST(sky_map, finds_the_faces) {
			auto const bytes = sky_file(4, 3);
			auto const sky = read_sky_map(bytes);
			ASSERT_TRUE(sky);

			auto const first = sky->face(0, 0);
			EXPECT_EQ(first.size(), 16u * 4);
			EXPECT_EQ(texel_of(first, 0), 0x00000000u);
			EXPECT_EQ(texel_of(first, 15), 0x0000000Fu);

			auto const middle = sky->face(1, 3);
			EXPECT_EQ(middle.size(), 4u * 4);
			EXPECT_EQ(texel_of(middle, 0), 0x01030000u);
			EXPECT_EQ(texel_of(middle, 3), 0x01030003u);

			auto const last = sky->face(2, 5);
			EXPECT_EQ(last.size(), 4u);
			EXPECT_EQ(texel_of(last, 0), 0x02050000u);
			EXPECT_EQ(last.data() + last.size(), sky->texels.data() + sky->texels.size());
		}

		TEST(sky_map, takes_a_single_texel) {
			auto const sky = read_sky_map(sky_file(1, 1));
			ASSERT_TRUE(sky);
			EXPECT_EQ(sky->face(0, 5).size(), 4u);
		}

		TEST(sky_map, rejects_another_file) {
			auto bytes = sky_file(4, 3);
			bytes[0] = std::byte{'X'};
			EXPECT_FALSE(read_sky_map(bytes));
			EXPECT_FALSE(read_sky_map({}));
		}

		TEST(sky_map, rejects_missing_or_extra_texels) {
			auto bytes = sky_file(4, 3);
			auto shorter = bytes;
			shorter.pop_back();
			EXPECT_FALSE(read_sky_map(shorter));
			bytes.push_back(std::byte{});
			EXPECT_FALSE(read_sky_map(bytes));
			// the header alone
			bytes.resize(16 + 9 * 16);
			EXPECT_FALSE(read_sky_map(bytes));
		}

		TEST(sky_map, rejects_impossible_levels) {
			// a level smaller than a texel
			EXPECT_FALSE(read_sky_map(sky_file(4, 4)));
			// no level at all
			EXPECT_FALSE(read_sky_map(sky_file(4, 0)));
			// faces, which do not halve evenly
			EXPECT_FALSE(read_sky_map(sky_file(3, 1)));
			EXPECT_FALSE(read_sky_map(sky_file(0, 1)));
		}

		TEST(sky_map, rejects_a_median_it_cannot_divide_by) {
			EXPECT_FALSE(read_sky_map(sky_file(2, 2, 0.0f)));
			EXPECT_FALSE(read_sky_map(sky_file(2, 2, -1.0f)));
			EXPECT_FALSE(read_sky_map(sky_file(2, 2, NAN)));
			EXPECT_FALSE(read_sky_map(sky_file(2, 2, INFINITY)));
		}
	}  // namespace
}  // namespace pyxel::testing
