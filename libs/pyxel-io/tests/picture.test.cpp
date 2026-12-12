// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gtest/gtest.h>
#include <pyxel/io/picture.hpp>
#include <span>
#include <vector>

// PNGs for the tests; static, so it cannot clash with any other copy
#define STBI_WRITE_NO_STDIO
#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>

namespace pyxel::io::testing {
	namespace {
		std::vector<unsigned char> png_of(int width,
		                                  int height,
		                                  int channels,
		                                  std::vector<unsigned char> const& pixels) {
			std::vector<unsigned char> result{};
			stbi_write_png_to_func(
			    [](void* context, void* data, int size) {
				    auto* bytes = static_cast<unsigned char const*>(data);
				    static_cast<std::vector<unsigned char>*>(context)->insert(
				        static_cast<std::vector<unsigned char>*>(context)->end(), bytes, bytes + size);
			    },
			    &result, width, height, channels, pixels.data(), width * channels);
			return result;
		}

		bool near(glm::vec3 const& lhs, glm::vec3 const& rhs) {
			return glm::all(glm::lessThanEqual(glm::abs(lhs - rhs), glm::vec3{1e-6f}));
		}
	}  // namespace

	TEST(decode_radiance, ordinary_picture_comes_from_srgb) {
		// 2 by 2: a dark value in the linear part of sRGB, then the
		// ends of the range, a middle gray and white
		std::vector<unsigned char> const pixels{
		    10,  128, 188, 0,   255, 128,  //
		    128, 128, 128, 255, 255, 255,
		};
		auto const png = png_of(2, 2, 3, pixels);
		auto const picture = decode_radiance(png);
		ASSERT_TRUE(picture);
		EXPECT_FALSE(picture->hdr);
		EXPECT_EQ(picture->width, 2u);
		EXPECT_EQ(picture->height, 2u);
		ASSERT_EQ(picture->texels.size(), 4u);

		EXPECT_TRUE(near(picture->at(0, 0), {0.0030353f, 0.2158605f, 0.5028865f}));
		EXPECT_TRUE(near(picture->at(1, 0), {0.0f, 1.0f, 0.2158605f}));
		EXPECT_TRUE(near(picture->at(0, 1), glm::vec3{0.2158605f}));
		EXPECT_TRUE(near(picture->at(1, 1), glm::vec3{1.0f}));
	}

	TEST(decode_radiance, alpha_is_dropped) {
		// a white texel, all but transparent, stays white
		auto const png = png_of(1, 1, 4, {255, 255, 255, 1});
		auto const picture = decode_radiance(png);
		ASSERT_TRUE(picture);
		EXPECT_FALSE(picture->hdr);
		ASSERT_EQ(picture->texels.size(), 1u);
		EXPECT_TRUE(near(picture->texels.front(), glm::vec3{1.0f}));
	}

	TEST(decode_radiance, broken_picture_decodes_to_nothing) {
		auto png = png_of(1, 1, 3, {255, 255, 255});
		png.resize(png.size() / 2);
		EXPECT_FALSE(decode_radiance(png));
		EXPECT_FALSE(decode_radiance(std::span<unsigned char const>{}));
	}
}  // namespace pyxel::io::testing
