// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gtest/gtest.h>
#include <cstdint>
#include <plans/relief.hpp>
#include <string>
#include <vector>

namespace plans::testing {
	namespace {
		using image = pyxel::gfx::loaded_model::image;
		using namespace std::literals;

		// an image of the grays, row after row
		image gray(unsigned width, unsigned height, std::vector<std::uint8_t> const& grays) {
			image result{.name = "bumps.png", .width = width, .height = height};
			for (auto const value : grays) {
				result.pixels.insert(result.pixels.end(), {value, value, value, 255});
			}
			return result;
		}

		// the pixels of the normals, all the same
		std::vector<std::uint8_t> repeated(size_t count, std::vector<std::uint8_t> const& pixel) {
			std::vector<std::uint8_t> result{};
			for (size_t index = 0; index < count; ++index) {
				result.insert(result.end(), pixel.begin(), pixel.end());
			}
			return result;
		}
	}  // namespace

	TEST(relief, flat) {
		auto const result = normals_of(gray(2, 2, {90, 90, 90, 90}), {.width = 1_cm, .height = 1_cm}, 1_cm);
		EXPECT_EQ(result.name, "bumps.png#normals"s);
		EXPECT_EQ(result.width, 2u);
		EXPECT_EQ(result.height, 2u);
		EXPECT_EQ(result.pixels, repeated(4, {128, 128, 255, 255}));
	}

	TEST(relief, rising_to_the_right) {
		// 0.2 cm up every centimeter: the normal leans to the left, the
		// edges measured against their one neighbor
		auto const result = normals_of(gray(3, 1, {0, 51, 102}), {.width = 3_cm, .height = 1_cm}, 1_cm);
		EXPECT_EQ(result.pixels, repeated(3, {102, 128, 253, 255}));
	}

	TEST(relief, rising_down_the_picture) {
		// the rows go down, the green up: the normal leans up the picture
		auto const result = normals_of(gray(1, 3, {0, 51, 102}), {.width = 1_cm, .height = 3_cm}, 1_cm);
		EXPECT_EQ(result.pixels, repeated(3, {128, 153, 253, 255}));
	}

	TEST(relief, stretched_to_the_tile) {
		// pixels 2 cm wide, half as steep as the ones above, and the same
		// with half of the depth
		auto const wide = normals_of(gray(3, 1, {0, 51, 102}), {.width = 6_cm, .height = 1_cm}, 1_cm);
		auto const shallow = normals_of(gray(3, 1, {0, 51, 102}), {.width = 3_cm, .height = 1_cm}, 0.5_cm);
		EXPECT_EQ(wide.pixels, repeated(3, {115, 128, 254, 255}));
		EXPECT_EQ(shallow.pixels, wide.pixels);
	}

	TEST(relief, colors_are_grays) {
		// the mean of the channels: (255 + 0 + 51) / 3 is 102
		image colored{.name = "c", .width = 2, .height = 1, .pixels = {0, 0, 0, 255, 255, 0, 51, 255}};
		auto const result = normals_of(colored, {.width = 2_cm, .height = 1_cm}, 1_cm);
		EXPECT_EQ(result.pixels, repeated(2, {80, 128, 246, 255}));
	}

	TEST(relief, nothing_to_read) {
		auto const empty = normals_of(image{.name = "e"}, {.width = 1_cm, .height = 1_cm}, 1_cm);
		EXPECT_EQ(empty.width, 0u);
		EXPECT_TRUE(empty.pixels.empty());

		auto const short_one = normals_of(image{.name = "s", .width = 2, .height = 2, .pixels = {1, 2, 3, 4}},
		                                  {.width = 1_cm, .height = 1_cm}, 1_cm);
		EXPECT_EQ(short_one.width, 0u);
		EXPECT_EQ(short_one.height, 0u);
		EXPECT_TRUE(short_one.pixels.empty());
	}
}  // namespace plans::testing
