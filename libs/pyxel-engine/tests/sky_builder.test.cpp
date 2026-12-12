// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gtest/gtest.h>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <numbers>
#include <pyxel/sky.hpp>
#include <pyxel/sky_builder.hpp>
#include <stop_token>

namespace pyxel::testing {
	namespace {
		constexpr float pi = std::numbers::pi_v<float>;
		// small, so the tests stay quick
		constexpr sky_build_options small{.size = 16, .levels = 3, .samples = 16};

		std::uint32_t texel(sky_map const& map, unsigned level, unsigned face, size_t index) {
			std::uint32_t value{};
			std::memcpy(&value, map.face(level, face).data() + index * 4, sizeof(value));
			return value;
		}

		// 1 as R11G11B10_UFLOAT
		constexpr std::uint32_t one = 0x3C0u | (0x3C0u << 11) | (0x1E0u << 22);

		// one 11-bit channel of R11G11B10_UFLOAT, 5 bits of the exponent
		// and 6 of the mantissa
		float unpack11(std::uint32_t bits) {
			auto const exponent = static_cast<int>((bits >> 6) & 0x1Fu);
			auto const mantissa = static_cast<float>(bits & 0x3Fu);
			if (exponent == 0) return std::ldexp(mantissa, -20);
			return std::ldexp(1.0f + mantissa / 64.0f, exponent - 15);
		}
	}  // namespace

	TEST(build_sky, even_sky_is_one_everywhere) {
		auto const built = build_sky([](glm::vec3 const&) { return glm::vec3{2.5f}; }, small);
		ASSERT_TRUE(built);
		EXPECT_FLOAT_EQ(built->scale, 2.5f);
		EXPECT_FALSE(built->sun);

		auto const map = read_sky_map(built->bytes);
		ASSERT_TRUE(map);
		EXPECT_EQ(map->size, 16u);
		EXPECT_EQ(map->levels, 3u);
		EXPECT_NEAR(map->median, 1.0f, 1e-5f);
		for (unsigned level = 0; level < map->levels; ++level) {
			for (unsigned face = 0; face < sky_map::faces; ++face) {
				EXPECT_EQ(texel(*map, level, face, 0), one) << "level " << level << ", face " << face;
			}
		}
		for (auto const& normal : {glm::vec3{0, 1, 0}, glm::vec3{1, 0, 0}, glm::vec3{0, 0, -1}}) {
			auto const irradiance = irradiance_at(*map, normal);
			EXPECT_NEAR(irradiance.r, pi, 1e-2f);
			EXPECT_NEAR(irradiance.b, pi, 1e-2f);
		}
	}

	TEST(build_sky, sky_brighter_above_lights_the_top_more) {
		auto const built =
		    build_sky([](glm::vec3 const& direction) { return glm::vec3{direction.y > 0.0f ? 3.0f : 1.0f}; }, small);
		ASSERT_TRUE(built);
		EXPECT_NEAR(built->scale, 2.0f, 1e-3f);
		auto const map = read_sky_map(built->bytes);
		ASSERT_TRUE(map);
		// 1.5 above, 0.5 below: π * 1.5 on top, π * 0.5 at the bottom, and
		// halfway on the sides
		EXPECT_NEAR(irradiance_at(*map, {0, 1, 0}).g, pi * 1.5f, 0.1f);
		EXPECT_NEAR(irradiance_at(*map, {0, -1, 0}).g, pi * 0.5f, 0.1f);
		EXPECT_NEAR(irradiance_at(*map, {1, 0, 0}).g, pi, 0.05f);
	}

	TEST(build_sky, finds_the_sun_and_takes_it_out) {
		// a disc of 2 degrees, 10000 times brighter than the sky
		auto const towards = glm::normalize(glm::vec3{1.0f, 1.0f, -1.0f});
		auto const radius = 2.0f * pi / 180.0f;
		auto const source = [&](glm::vec3 const& direction) {
			return glm::dot(direction, towards) >= std::cos(radius) ? glm::vec3{10000.0f} : glm::vec3{1.0f};
		};
		auto options = small;
		options.size = 128;
		options.find_sun = true;
		auto const built = build_sky(source, options);
		ASSERT_TRUE(built);
		ASSERT_TRUE(built->sun);
		EXPECT_GT(glm::dot(built->sun->towards, towards), 0.9999f);

		// the disc, less the part of it as bright as the cut, which stays;
		// the texels on its edge are only partly in it
		auto const disc = 2.0f * pi * (1.0f - std::cos(radius));
		EXPECT_NEAR(built->sun->illuminance.g, (10000.0f - 64.0f) * disc, 0.1f * 10000.0f * disc);
		// what stays of the sky is about as bright as the sky around it
		EXPECT_LT(built->scale, 1.5f);
	}

	TEST(build_sky, finds_no_sun_in_an_even_sky) {
		auto options = small;
		options.find_sun = true;
		auto const built = build_sky([](glm::vec3 const&) { return glm::vec3{1.0f}; }, options);
		ASSERT_TRUE(built);
		EXPECT_FALSE(built->sun);
	}

	TEST(build_sky, black_picture_becomes_an_even_sky) {
		auto const built = build_sky([](glm::vec3 const&) { return glm::vec3{}; }, small);
		ASSERT_TRUE(built);
		EXPECT_EQ(built->scale, 0.0f);
		auto const map = read_sky_map(built->bytes);
		ASSERT_TRUE(map);
		EXPECT_EQ(texel(*map, 0, 0, 0), one);
	}

	TEST(build_sky, keeps_dim_channels_as_subnormals) {
		// green ends up below the smallest normal half, 2^-14
		constexpr float dim = 1e-5f;
		auto const built = build_sky([](glm::vec3 const&) { return glm::vec3{1.0f, dim, 1.0f}; }, small);
		ASSERT_TRUE(built);
		auto const map = read_sky_map(built->bytes);
		ASSERT_TRUE(map);
		auto const value = texel(*map, 0, 0, 0);
		auto const red = unpack11(value & 0x7FFu);
		auto const green = unpack11((value >> 11) & 0x7FFu);
		EXPECT_EQ((value >> 17) & 0x1Fu, 0u) << "green is not subnormal";
		EXPECT_LT(green, std::ldexp(1.0f, -14));
		// a subnormal step is 2^-20; red brings its own 6 bits of error
		EXPECT_NEAR(green, red * dim, std::ldexp(1.0f, -20) + red * dim / 64.0f);
	}

	TEST(build_sky, drops_channels_below_the_half_range) {
		// green ends up below 2^-25, half of the smallest subnormal half
		constexpr float dim = 5e-9f;
		auto const built = build_sky([](glm::vec3 const&) { return glm::vec3{1.0f, dim, 1.0f}; }, small);
		ASSERT_TRUE(built);
		auto const map = read_sky_map(built->bytes);
		ASSERT_TRUE(map);
		auto const value = texel(*map, 0, 0, 0);
		EXPECT_NE(value & 0x7FFu, 0u);
		EXPECT_EQ((value >> 11) & 0x7FFu, 0u);
	}

	TEST(build_sky, stops_when_asked) {
		std::stop_source stop{};
		stop.request_stop();
		EXPECT_FALSE(build_sky([](glm::vec3 const&) { return glm::vec3{1.0f}; }, small, stop.get_token()));
	}

	TEST(build_sky, keeps_the_levels_to_the_size) {
		auto options = small;
		options.size = 12;
		options.levels = 10;
		auto const built = build_sky([](glm::vec3 const&) { return glm::vec3{1.0f}; }, options);
		ASSERT_TRUE(built);
		auto const map = read_sky_map(built->bytes);
		ASSERT_TRUE(map);
		EXPECT_EQ(map->size, 8u);
		EXPECT_EQ(map->levels, 4u);
	}
}  // namespace pyxel::testing
