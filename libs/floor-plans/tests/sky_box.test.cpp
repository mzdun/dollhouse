// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gtest/gtest.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <functional>
#include <numbers>
#include <plans/sky_box.hpp>
#include <pyxel/sky.hpp>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace plans::testing {
	namespace {
		constexpr float pi = std::numbers::pi_v<float>;
		// small, so the tests stay quick
		constexpr pyxel::sky_build_options small{.size = 16, .levels = 3, .samples = 16};

		using texel_of = std::function<glm::vec3(unsigned x, unsigned y)>;

		// a directory of its own for each test, removed afterwards
		class sky_files : public ::testing::Test {
		protected:
			void SetUp() override {
				auto const* info = ::testing::UnitTest::GetInstance()->current_test_info();
				auto const stamp = std::chrono::steady_clock::now().time_since_epoch().count();
				dir_ = std::filesystem::weakly_canonical(std::filesystem::temp_directory_path()) /
				       std::format("floor-plans-sky-{}-{}", info->name(), stamp);
				std::filesystem::create_directories(dir_);
			}

			void TearDown() override {
				std::error_code ec{};
				std::filesystem::remove_all(dir_, ec);
			}

			// A Radiance HDR picture; narrower than 8 texels, so its rows are
			// flat, with no run-length encoding.
			resource hdr(std::string_view name, unsigned width, unsigned height, texel_of const& texel) const {
				auto const path = dir_ / name;
				std::ofstream file{path, std::ios::binary};
				file << std::format("#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y {} +X {}\n", height, width);
				for (unsigned y = 0; y < height; ++y) {
					for (unsigned x = 0; x < width; ++x) {
						auto const color = texel(x, y);
						auto const brightest = std::max({color.r, color.g, color.b});
						if (brightest < 1e-32f) {
							file.write("\0\0\0\0", 4);
							continue;
						}
						int exponent{};
						auto const mantissa = std::frexp(brightest, &exponent);
						auto const scale = mantissa * 256.0f / brightest;
						char const rgbe[] = {
						    static_cast<char>(static_cast<std::uint8_t>(color.r * scale)),
						    static_cast<char>(static_cast<std::uint8_t>(color.g * scale)),
						    static_cast<char>(static_cast<std::uint8_t>(color.b * scale)),
						    static_cast<char>(static_cast<std::uint8_t>(exponent + 128)),
						};
						file.write(rgbe, 4);
					}
				}
				return {.path = path};
			}

			resource even(std::string_view name, float value, unsigned size = 2) const {
				return hdr(name, size, size, [value](unsigned, unsigned) { return glm::vec3{value}; });
			}

			std::filesystem::path dir_{};
		};

		pyxel::sky_map map_of(pyxel::built_sky const& built) {
			auto const map = pyxel::read_sky_map(built.bytes);
			EXPECT_TRUE(map);
			return map.value_or(pyxel::sky_map{});
		}

		glm::vec3 irradiance(pyxel::sky_map const& map, glm::vec3 const& normal) {
			return pyxel::irradiance_at(map, normal);
		}

		constexpr glm::vec3 up{0, 1, 0};
		constexpr glm::vec3 down{0, -1, 0};
		constexpr glm::vec3 to_x{1, 0, 0};
		constexpr glm::vec3 from_x{-1, 0, 0};
		constexpr glm::vec3 to_z{0, 0, 1};
		constexpr glm::vec3 from_z{0, 0, -1};

		pyxel::built_sky even_sky() {
			return pyxel::build_sky([](glm::vec3 const&) { return glm::vec3{1.0f}; }, small).value();
		}

		bool near(glm::vec3 const& lhs, glm::vec3 const& rhs, float epsilon = 1e-3f) {
			return glm::all(glm::lessThanEqual(glm::abs(lhs - rhs), glm::vec3{epsilon}));
		}
	}  // namespace

	TEST_F(sky_files, hdri_keeps_its_light) {
		auto const box = sky{.kind = sky::layout::hdri, .pictures = {even("sky.hdr", 2.0f, 4)}};
		pyxel::io::file_list files{};
		auto const built = build_sky_map(box, files, {}, small);
		ASSERT_TRUE(built);
		EXPECT_FLOAT_EQ(built->scale, 2.0f);
		EXPECT_FALSE(built->sun);

		auto const read = std::move(files).take();
		ASSERT_EQ(read.size(), 1u);
		EXPECT_EQ(read.front().path.filename(), "sky.hdr");
		EXPECT_TRUE(read.front().exists);
		EXPECT_TRUE(read.front().stats);
	}

	TEST_F(sky_files, missing_picture_is_an_error) {
		auto const box = sky{.kind = sky::layout::cross, .pictures = {{.path = dir_ / "missing.png"}}};
		pyxel::io::file_list files{};
		try {
			build_sky_map(box, files, {}, small);
			FAIL() << "no error";
		} catch (sky_box_error const& error) {
			EXPECT_EQ(error.picture().path, dir_ / "missing.png");
			EXPECT_NE(std::string_view{error.what()}.find("missing.png"), std::string_view::npos);
		}
		auto const read = std::move(files).take();
		ASSERT_EQ(read.size(), 1u);
		EXPECT_FALSE(read.front().exists);
	}

	TEST_F(sky_files, cube_needs_six_pictures) {
		auto const box = sky{.kind = sky::layout::cube, .pictures = {even("one.hdr", 1.0f)}};
		pyxel::io::file_list files{};
		EXPECT_THROW(build_sky_map(box, files, {}, small), sky_box_error);
	}

	TEST_F(sky_files, cross_has_its_sides_where_they_belong) {
		// the `up` square is brighter, the `right` one red, the `back` one
		// blue
		auto const picture = hdr("cross.hdr", 4, 3, [](unsigned x, unsigned y) {
			if (x == 1 && y == 0) return glm::vec3{4.0f};
			if (x == 2 && y == 1) return glm::vec3{2.0f, 0.0f, 0.0f};
			if (x == 1 && y == 1) return glm::vec3{0.0f, 0.0f, 2.0f};
			return glm::vec3{1.0f};
		});
		pyxel::io::file_list files{};
		auto const built = build_sky_map({.kind = sky::layout::cross, .pictures = {picture}}, files, {}, small);
		ASSERT_TRUE(built);
		auto const map = map_of(*built);
		EXPECT_GT(irradiance(map, up).g, 1.5f * irradiance(map, down).g);
		EXPECT_GT(irradiance(map, to_x).r, 1.2f * irradiance(map, from_x).r);
		EXPECT_GT(irradiance(map, from_z).b, 1.2f * irradiance(map, to_z).b);
	}

	TEST_F(sky_files, cube_has_its_sides_where_they_belong) {
		// in the order of cube_side: left, right, back, front, down, up
		std::vector<resource> pictures{};
		for (auto const& [name, color] : std::vector<std::pair<std::string_view, glm::vec3>>{
		         {"left.hdr", glm::vec3{1.0f}},
		         {"right.hdr", glm::vec3{1.0f}},
		         {"back.hdr", glm::vec3{1.0f}},
		         {"front.hdr", glm::vec3{2.0f, 0.0f, 0.0f}},
		         {"down.hdr", glm::vec3{1.0f}},
		         {"up.hdr", glm::vec3{4.0f}},
		     }) {
			pictures.push_back(hdr(name, 2, 2, [color](unsigned, unsigned) { return color; }));
		}
		pyxel::io::file_list files{};
		auto const built = build_sky_map({.kind = sky::layout::cube, .pictures = pictures}, files, {}, small);
		ASSERT_TRUE(built);
		auto const map = map_of(*built);
		EXPECT_GT(irradiance(map, up).g, 1.5f * irradiance(map, down).g);
		EXPECT_GT(irradiance(map, to_z).r, 1.2f * irradiance(map, from_z).r);
		EXPECT_EQ(std::move(files).take().size(), 6u);
	}

	TEST_F(sky_files, panorama_looks_back_from_its_middle) {
		// brighter at the top, blue in the middle columns
		auto const picture = hdr("panorama.hdr", 4, 2, [](unsigned x, unsigned y) {
			auto const base = y == 0 ? 4.0f : 1.0f;
			return x == 1 || x == 2 ? glm::vec3{0.0f, 0.0f, base} : glm::vec3{base};
		});
		pyxel::io::file_list files{};
		auto const built = build_sky_map({.kind = sky::layout::panorama, .pictures = {picture}}, files, {}, small);
		ASSERT_TRUE(built);
		auto const map = map_of(*built);
		EXPECT_GT(irradiance(map, up).b, 1.5f * irradiance(map, down).b);
		EXPECT_LT(irradiance(map, from_z).r, 0.75f * irradiance(map, to_z).r);
	}

	TEST(compass, finds_its_way_back) {
		for (auto const north : {settings::default_north, 0.0_deg, 30.0_deg}) {
			for (auto const yaw : {0.0, 45.0, 157.5, 270.0, 359.0}) {
				auto const aim = compass_aim{.yaw = as_deg(yaw), .pitch = 20.0_deg};
				auto const back = compass_of(direction_of(aim, north), north);
				EXPECT_GE(back.yaw.count(), 0.0);
				EXPECT_LT(back.yaw.count(), 360.0);
				// 0 may come back as 359.99999
				EXPECT_NEAR(std::remainder(back.yaw.count() - yaw, 360.0), 0.0, 1e-3);
				EXPECT_NEAR(back.pitch.count(), 20.0, 1e-3);
			}
		}
	}

	TEST(compass, north_is_where_the_plan_says) {
		// north up on the screen is -Y of the plan, -Z of the world
		EXPECT_TRUE(near(direction_of({}, settings::default_north), {0.0f, 0.0f, -1.0f}));
		// east, to the right of it
		EXPECT_TRUE(near(direction_of({.yaw = 90.0_deg}, settings::default_north), {1.0f, 0.0f, 0.0f}));
		EXPECT_TRUE(near(direction_of({.pitch = 90.0_deg}, 0.0_deg), {0.0f, 1.0f, 0.0f}));
		// straight up has no yaw of its own
		EXPECT_EQ(compass_of({0.0f, 2.0f, 0.0f}, 30.0_deg), (compass_aim{.pitch = 90.0_deg}));
	}

	TEST(compass, seam_faces_south) {
		// the seam is +Z of the map; the scene shader looks the map up
		// turned by the yaw
		auto const seam_of = [](float yaw) { return glm::vec3{std::sin(yaw), 0.0f, std::cos(yaw)}; };
		for (auto const north : {settings::default_north, 0.0_deg, 30.0_deg, 135.0_deg}) {
			auto const south = direction_of({.yaw = 180.0_deg}, north);
			EXPECT_TRUE(near(seam_of(sky_yaw_of(north)), south));
			auto const west = direction_of({.yaw = 270.0_deg}, north);
			EXPECT_TRUE(near(seam_of(sky_yaw_of(north, 270.0_deg)), west));
		}
		EXPECT_EQ(sky_yaw_of(settings::default_north), 0.0f);
	}

	TEST(light_of, ordinary_picture_takes_the_defaults) {
		auto const light = light_of({.kind = sky::layout::cross}, settings::default_north, even_sky());
		EXPECT_EQ(light.sky_yaw, 0.0f);
		// south-west, 45 degrees up: -X and +Z on the plan seen with north up
		EXPECT_TRUE(near(light.towards_sun, {-0.5f, std::sqrt(0.5f), 0.5f}));
		EXPECT_TRUE(near(light.sun_illuminance, glm::vec3{80000.0f}, 1.0f));
		// an even sky lights the ground with π
		EXPECT_NEAR(light.ambient_illuminance.g, 15000.0f, 150.0f);
		EXPECT_NEAR(light.exposure, 1.2f / 95000.0f, 1e-9f);
		EXPECT_NEAR(light.emissive_luminance * light.exposure, 1.0f / pi, 1e-6f);
		// the median of 1, under the ambience / π, against 18% of the sun / π
		EXPECT_NEAR(light.background_stops, std::log2(light.ambient_illuminance.g / (0.18f * 80000.0f)), 1e-4f);
	}

	TEST(light_of, sun_and_sky_turn_with_north) {
		auto box = sky{.kind = sky::layout::cross};
		box.sun.yaw = 0.0_deg;
		box.sun.pitch = 30.0_deg;
		box.sun.intensity = 50000.0;
		box.sun.ambience = 10000.0;
		// north to the right of the plan
		auto const light = light_of(box, 0.0_deg, even_sky());
		EXPECT_NEAR(light.sky_yaw, -pi / 2, 1e-6f);
		EXPECT_TRUE(near(light.towards_sun, {std::sqrt(0.75f), 0.5f, 0.0f}));
		EXPECT_TRUE(near(light.sun_illuminance, glm::vec3{50000.0f}, 1.0f));
		EXPECT_NEAR(light.ambient_illuminance.g, 10000.0f, 100.0f);
	}

	TEST(light_of, sun_below_the_horizon_lights_nothing) {
		auto box = sky{.kind = sky::layout::cross};
		box.sun.pitch = -10.0_deg;
		auto const light = light_of(box, settings::default_north, even_sky());
		EXPECT_LT(light.sun_illuminance.g, 1.0f);
		EXPECT_GT(light.sun_illuminance.g, 0.0f);
		EXPECT_NEAR(light.ambient_illuminance.g, 15000.0f, 150.0f);
		EXPECT_NEAR(light.exposure, 1.2f / 15000.0f, 1e-7f);
	}

	TEST(light_of, hdri_brings_its_own_sun) {
		// a disc 10000 times brighter than the sky, 30 degrees up, on -X:
		// west, with north up
		auto const towards = glm::vec3{-std::sqrt(0.75f), 0.5f, 0.0f};
		auto const radius = 2.0f * pi / 180.0f;
		auto const source = [&](glm::vec3 const& direction) {
			return glm::dot(direction, towards) >= std::cos(radius) ? glm::vec3{10000.0f} : glm::vec3{1.0f};
		};
		auto options = small;
		options.size = 128;
		options.find_sun = true;
		auto const built = pyxel::build_sky(source, options).value();
		ASSERT_TRUE(built.sun);

		auto box = sky{.kind = sky::layout::hdri};
		auto const light = light_of(box, settings::default_north, built);
		EXPECT_GT(glm::dot(light.towards_sun, towards), 0.9999f);
		// the sky lights the ground with the default ambience, the sun as
		// much brighter as it is in the picture
		auto const sky_up = irradiance(map_of(built), up).g * built.scale;
		auto const ratio = glm::dot(built.sun->illuminance, glm::vec3{0.2126f, 0.7152f, 0.0722f}) / sky_up;
		EXPECT_NEAR(light.sun_illuminance.g, 15000.0f * ratio, 15.0f * ratio);

		// a setting overrides the picture: the ambience scales the sun, too
		box.sun.ambience = 10000.0;
		box.sun.pitch = 15.0_deg;
		auto const evening = light_of(box, settings::default_north, built);
		EXPECT_NEAR(evening.sun_illuminance.g, 10000.0f * ratio, 10.0f * ratio);
		EXPECT_NEAR(evening.towards_sun.y, std::sin(15.0f * pi / 180.0f), 1e-4f);
		EXPECT_LT(evening.towards_sun.x, -0.9f);

		// with the sun's intensity alone, the intensity scales the sky
		box.sun = {};
		box.sun.intensity = 50000.0;
		auto const bright = light_of(box, settings::default_north, built);
		EXPECT_NEAR(bright.sun_illuminance.g, 50000.0f, 50.0f);
		// the sky as much darker as it is in the picture; the ambient light
		// is the ambience over the light of the map from above, times π
		auto const ambience = 50000.0f / ratio;
		EXPECT_NEAR(bright.exposure, 1.2f / (50000.0f + ambience), 1e-3f * 1.2f / (50000.0f + ambience));
		EXPECT_NEAR(bright.ambient_illuminance.g, ambience * pi / irradiance(map_of(built), up).g, ambience * 1e-3f);

		// turned with north, the sun of the picture turns, too
		box.sun = {};
		auto const turned = light_of(box, 0.0_deg, built);
		EXPECT_GT(glm::dot(turned.towards_sun, glm::vec3{0.0f, 0.5f, -std::sqrt(0.75f)}), 0.9999f);

		// so it does with the seam: from the south to the west, the west
		// goes north
		auto const seam = light_of(box, settings::default_north, built, 270.0_deg);
		EXPECT_NEAR(seam.sky_yaw, -pi / 2, 1e-6f);
		EXPECT_GT(glm::dot(seam.towards_sun, glm::vec3{0.0f, 0.5f, -std::sqrt(0.75f)}), 0.9999f);
	}
}  // namespace plans::testing
