// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gtest/gtest.h>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <optional>
#include <pyxel/io/picture.hpp>
#include <span>
#include <string>
#include <vector>

#include "images.hpp"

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

	TEST(read_image, picture_keeps_its_texels_and_path) {
		auto const png = png_of(2, 1, 3, {10, 128, 188, 255, 0, 64});
		auto const path = std::filesystem::temp_directory_path() / "pyxel-io-read-image.png";
		{
			std::ofstream file{path, std::ios::binary};
			file.write(reinterpret_cast<char const*>(png.data()), static_cast<std::streamsize>(png.size()));
		}
		auto const image = read_image(path);
		std::filesystem::remove(path);
		ASSERT_TRUE(image);
		auto const name = path.generic_u8string();
		EXPECT_EQ(image->name, (std::string{name.begin(), name.end()}));
		EXPECT_EQ(image->width, 2u);
		EXPECT_EQ(image->height, 1u);
		EXPECT_EQ(image->pixels, (std::vector<std::uint8_t>{10, 128, 188, 255, 255, 0, 64, 255}));
	}

	TEST(read_image, missing_picture_reads_as_nothing) {
		EXPECT_FALSE(read_image(std::filesystem::temp_directory_path() / "pyxel-io-no-such-picture.png"));
	}

	namespace {
		// A JPEG file of 16 by 24 pixels: 2 by 3 blocks of 8 by 8, each one
		// gray, from 20 at the top left, row by row, by 40, so that every
		// block comes out of the compression as it went in; with an EXIF
		// block with the given Orientation, in the byte order of Motorola or
		// of Intel.
		std::vector<unsigned char> jpeg_of(std::optional<unsigned char> orientation, bool little = false) {
			std::vector<unsigned char> pixels(16 * 24);
			for (size_t y = 0; y < 24; ++y) {
				for (size_t x = 0; x < 16; ++x) {
					pixels[y * 16 + x] = static_cast<unsigned char>(20 + 40 * ((y / 8) * 2 + x / 8));
				}
			}
			std::vector<unsigned char> result{};
			stbi_write_jpg_to_func(
			    [](void* context, void* data, int size) {
				    auto* bytes = static_cast<unsigned char const*>(data);
				    static_cast<std::vector<unsigned char>*>(context)->insert(
				        static_cast<std::vector<unsigned char>*>(context)->end(), bytes, bytes + size);
			    },
			    &result, 16, 24, 1, pixels.data(), 100);
			if (!orientation) return result;

			// a TIFF header, the first IFD at 8, with the Orientation alone,
			// a SHORT, and no IFD after it
			std::vector<unsigned char> const motorola{
			    'M', 'M',  0, 42, 0, 0, 0, 8,                         //
			    0,   1,                                               //
			    1,   0x12, 0, 3,  0, 0, 0, 1, 0, *orientation, 0, 0,  //
			    0,   0,    0, 0,
			};
			std::vector<unsigned char> const intel{
			    'I',  'I', 42, 0, 8, 0, 0, 0,                         //
			    1,    0,                                              //
			    0x12, 1,   3,  0, 1, 0, 0, 0, *orientation, 0, 0, 0,  //
			    0,    0,   0,  0,
			};
			auto const& tiff = little ? intel : motorola;
			std::vector<unsigned char> segment{0xFF, 0xE1, 0, 0, 'E', 'x', 'i', 'f', 0, 0};
			segment.insert(segment.end(), tiff.begin(), tiff.end());
			auto const length = segment.size() - 2;
			segment[2] = static_cast<unsigned char>(length >> 8);
			segment[3] = static_cast<unsigned char>(length & 0xFF);
			// right after the start of the image
			result.insert(result.begin() + 2, segment.begin(), segment.end());
			return result;
		}

		std::optional<gfx::loaded_model::image> read_jpeg(std::vector<unsigned char> const& jpeg) {
			auto const path = std::filesystem::temp_directory_path() / "pyxel-io-read-image.jpg";
			{
				std::ofstream file{path, std::ios::binary};
				file.write(reinterpret_cast<char const*>(jpeg.data()), static_cast<std::streamsize>(jpeg.size()));
			}
			auto result = read_image(path);
			std::filesystem::remove(path);
			return result;
		}

		// the gray of the block, in the middle of it
		int gray_at(gfx::loaded_model::image const& image, unsigned x, unsigned y) {
			return image.pixels[(static_cast<size_t>(y) * image.width + x) * 4];
		}

		struct upright_case {
			unsigned char orientation;
			unsigned width;
			unsigned height;
			// the blocks at the top left and at the top right
			int top_left;
			int top_right;
		};
	}  // namespace

	TEST(read_image, jpeg_is_turned_as_its_exif_says) {
		// the blocks, as kept: 20 60 / 100 140 / 180 220
		for (auto const& [orientation, width, height, top_left, top_right] : {
		         upright_case{1, 16, 24, 20, 60},
		         upright_case{2, 16, 24, 60, 20},
		         upright_case{3, 16, 24, 220, 180},
		         upright_case{4, 16, 24, 180, 220},
		         upright_case{5, 24, 16, 20, 180},
		         upright_case{6, 24, 16, 180, 20},
		         upright_case{7, 24, 16, 220, 60},
		         upright_case{8, 24, 16, 60, 220},
		     }) {
			for (auto const little : {false, true}) {
				auto const image = read_jpeg(jpeg_of(orientation, little));
				ASSERT_TRUE(image);
				EXPECT_EQ(image->width, width) << int{orientation};
				EXPECT_EQ(image->height, height) << int{orientation};
				EXPECT_NEAR(gray_at(*image, 4, 4), top_left, 3) << int{orientation} << (little ? " II" : " MM");
				EXPECT_NEAR(gray_at(*image, width - 4, 4), top_right, 3)
				    << int{orientation} << (little ? " II" : " MM");
			}
		}
	}

	TEST(read_image, jpeg_without_orientation_is_kept_as_it_is) {
		for (auto const& jpeg : {jpeg_of(std::nullopt), jpeg_of(std::uint8_t{0}), jpeg_of(std::uint8_t{9})}) {
			auto const image = read_jpeg(jpeg);
			ASSERT_TRUE(image);
			EXPECT_EQ(image->width, 16u);
			EXPECT_EQ(image->height, 24u);
			EXPECT_NEAR(gray_at(*image, 4, 4), 20, 3);
			EXPECT_NEAR(gray_at(*image, 12, 4), 60, 3);
		}
	}

	namespace {
		using bytes = std::vector<unsigned char>;

		// a segment with its marker and its length
		bytes segment(unsigned char marker, bytes const& payload) {
			auto const length = payload.size() + 2;
			bytes result{0xFF, marker, static_cast<unsigned char>(length >> 8),
			             static_cast<unsigned char>(length & 0xFF)};
			result.insert(result.end(), payload.begin(), payload.end());
			return result;
		}

		bytes exif(bytes const& tiff) {
			bytes payload{'E', 'x', 'i', 'f', 0, 0};
			payload.insert(payload.end(), tiff.begin(), tiff.end());
			return segment(0xE1, payload);
		}

		// Motorola order, the first IFD at 8, with one SHORT entry
		bytes tiff_with(std::uint16_t tag, unsigned char value) {
			return {'M',
			        'M',
			        0,
			        42,
			        0,
			        0,
			        0,
			        8,  //
			        0,
			        1,  //
			        static_cast<unsigned char>(tag >> 8),
			        static_cast<unsigned char>(tag & 0xFF),
			        0,
			        3,  //
			        0,
			        0,
			        0,
			        1,
			        0,
			        value,
			        0,
			        0,  //
			        0,
			        0,
			        0,
			        0};
		}

		// the start of the image, the parts, then the start of the scan
		template <typename... Parts>
		bytes jpeg(Parts const&... parts) {
			bytes result{0xFF, 0xD8};
			(result.insert(result.end(), parts.begin(), parts.end()), ...);
			for (unsigned char const byte : {0xFF, 0xDA, 0x00, 0x02})
				result.push_back(byte);
			return result;
		}

		unsigned orientation_of(bytes const& data) { return images::exif_orientation(data); }
	}  // namespace

	TEST(exif_orientation, read_from_the_first_exif_block) {
		EXPECT_EQ(orientation_of(jpeg(exif(tiff_with(0x0112, 6)))), 6u);
		// after another segment
		EXPECT_EQ(orientation_of(jpeg(segment(0xE0, {'J', 'F', 'I', 'F', 0}), exif(tiff_with(0x0112, 3)))), 3u);
	}

	TEST(exif_orientation, fill_bytes_before_a_marker_are_skipped) {
		EXPECT_EQ(orientation_of(jpeg(bytes{0xFF, 0xFF}, exif(tiff_with(0x0112, 8)))), 8u);
	}

	TEST(exif_orientation, exif_without_the_tag_keeps_the_picture) {
		EXPECT_EQ(orientation_of(jpeg(exif(tiff_with(0x0110, 6)))), 1u);
	}

	TEST(exif_orientation, segments_running_out_keep_the_picture) {
		// no start of the scan, nor the end of the image, after the block
		auto data = jpeg(segment(0xE0, {'J', 'F', 'I', 'F', 0}));
		data.resize(data.size() - 4);
		EXPECT_EQ(orientation_of(data), 1u);
	}

	TEST(exif_orientation, anything_else_keeps_the_picture) {
		// not a JPEG
		EXPECT_EQ(orientation_of({0x89, 'P', 'N', 'G'}), 1u);
		EXPECT_EQ(orientation_of({0xFF, 0xD8}), 1u);
		// no marker where one should be
		EXPECT_EQ(orientation_of({0xFF, 0xD8, 0x00, 0xE1, 0, 2}), 1u);
		// the end of the image first
		EXPECT_EQ(orientation_of({0xFF, 0xD8, 0xFF, 0xD9, 0, 0}), 1u);
		// a length too short, or past the end
		EXPECT_EQ(orientation_of({0xFF, 0xD8, 0xFF, 0xE1, 0, 1}), 1u);
		EXPECT_EQ(orientation_of({0xFF, 0xD8, 0xFF, 0xE1, 0, 9}), 1u);
		// an APP1, which is not EXIF
		EXPECT_EQ(
		    orientation_of(jpeg(segment(0xE1, {'h', 't', 't', 'p', ':', '/', '/', 'n', 's', '.', 'x', 'm', 'p'}))), 1u);
		// neither Intel nor Motorola
		auto tiff = tiff_with(0x0112, 6);
		tiff[0] = tiff[1] = 'X';
		EXPECT_EQ(orientation_of(jpeg(exif(tiff))), 1u);
		// the IFD past the end of the block
		tiff = tiff_with(0x0112, 6);
		tiff[7] = 0x40;
		EXPECT_EQ(orientation_of(jpeg(exif(tiff))), 1u);
		// more entries than the block has
		tiff = tiff_with(0x0110, 6);
		tiff[9] = 3;
		EXPECT_EQ(orientation_of(jpeg(exif(tiff))), 1u);
		// a value out of the range
		EXPECT_EQ(orientation_of(jpeg(exif(tiff_with(0x0112, 9)))), 1u);
	}
}  // namespace pyxel::io::testing
