// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include <filesystem>
#include <format>
#include <optional>
#include <plans/project.hpp>
#include <plans/settings.hpp>
#include <string>
#include <string_view>
#include <vector>

namespace plans::testing {
	using ::testing::ElementsAre;

	namespace {
		using namespace std::literals;

		settings read(memory_file_system const& files, std::string_view root = "p/index.yaml"sv) {
			auto const project = read_project(files, root);
			return read_settings(project, read_materials(project));
		}

		settings read(std::string_view text) {
			memory_file_system files{};
			files.add("p/index.yaml", std::string{text});
			return read(files);
		}

		std::filesystem::path normal(std::string_view path) { return std::filesystem::path{path}.lexically_normal(); }
	}  // namespace

	TEST(settings, nothing_given) {
		auto const result = read("version: 1\n"sv);
		ASSERT_NE(result.materials, nullptr);
		EXPECT_TRUE(result.materials->empty());
		EXPECT_EQ(result, settings{.materials = result.materials});
		EXPECT_EQ(result.north, -90.0_deg);
	}

	TEST(settings, top_and_defaults) {
		auto const result = read(R"(version: 1
title: Flat 107
north: -10
defaults:
  wall-width: 8
  wall-height: 260.5
  materials:
    floor: oak
    ceiling: white paint
  plinth:
    profile:
      - [1.5, 0]
      - [1.2, 7.6]
      - [0, 8.6]
    material: oak
  molding:
    profile: [2, 10]
)"sv);

		EXPECT_EQ(result.title, "Flat 107"s);
		EXPECT_EQ(result.north, -10.0_deg);
		EXPECT_EQ(result.defaults.wall_width, 8.0_cm);
		EXPECT_EQ(result.defaults.wall_height, 260.5_cm);
		EXPECT_EQ(result.defaults.materials,
		          (face_materials{.floor = "oak"s, .walls = std::nullopt, .ceiling = "white paint"s}));

		ASSERT_TRUE(result.defaults.plinth);
		EXPECT_THAT(
		    result.defaults.plinth->profile,
		    ElementsAre(profile_point{1.5_cm, 0_cm}, profile_point{1.2_cm, 7.6_cm}, profile_point{0_cm, 8.6_cm}));
		EXPECT_EQ(result.defaults.plinth->material, "oak"s);

		// the rectangle, closed to the wall by the rules of the outline
		ASSERT_TRUE(result.defaults.molding);
		EXPECT_THAT(result.defaults.molding->profile,
		            ElementsAre(profile_point{2_cm, 0_cm}, profile_point{2_cm, 10_cm}, profile_point{0_cm, 10_cm}));
		EXPECT_EQ(result.defaults.molding->material, std::nullopt);
		EXPECT_EQ(result.sky_box, std::nullopt);
	}

	TEST(settings, profiles_are_closed) {
		auto const result = read(R"(defaults:
  plinth:
    profile: [[1.5, 2], [1, 8]]
  molding:
    profile: [[3, 0], [0, 4]]
)"sv);

		// from the surface to the first point, and from the last one to the wall
		ASSERT_TRUE(result.defaults.plinth);
		EXPECT_THAT(result.defaults.plinth->profile,
		            ElementsAre(profile_point{1.5_cm, 0_cm}, profile_point{1.5_cm, 2_cm}, profile_point{1_cm, 8_cm},
		                        profile_point{0_cm, 8_cm}));

		// closed already
		ASSERT_TRUE(result.defaults.molding);
		EXPECT_THAT(result.defaults.molding->profile,
		            ElementsAre(profile_point{3_cm, 0_cm}, profile_point{0_cm, 4_cm}));
	}

	TEST(settings, read_last) {
		memory_file_system files{};
		files
		    .add("p/index.yaml", R"(include: [parts/base.yaml]
title: Root
defaults:
  materials: {walls: mint paint}
  plinth: none
)")
		    .add("p/parts/base.yaml", R"(title: Base
north: 15
defaults:
  wall-width: 12
  materials: {floor: oak}
  plinth: {profile: [1, 8]}
)");

		auto const result = read(files);
		EXPECT_EQ(result.title, "Root"s);
		EXPECT_EQ(result.north, 15.0_deg);
		EXPECT_EQ(result.defaults.wall_width, 12.0_cm);
		// each key of `defaults` is replaced as a whole
		EXPECT_EQ(result.defaults.materials, (face_materials{.walls = "mint paint"s}));
		EXPECT_EQ(result.defaults.plinth, std::nullopt);
	}

	TEST(settings, wrong_shapes_are_skipped) {
		auto const result = read(R"(title: 12
north: east
defaults:
  wall-width: -8
  wall-height: [260]
  materials: {floor: '', walls: 3}
  plinth: {profile: [[1, -2]]}
  molding: {profile: [0, 10]}
)"sv);
		EXPECT_EQ(result, settings{.materials = result.materials});
	}

	TEST(settings, sky_box_cube) {
		memory_file_system files{};
		files.add("p/index.yaml", "include: [sky/sky.yaml]\n").add("p/sky/sky.yaml", R"(sky-box:
  cube:
    left: cube/l.png
    right: cube\r.png
    back: ./cube/b.png
    front: ../front.png
    down: cube/d.png
    up: cube/u.png
  sun:
    yaw: SSE
    pitch: 35
    intensity: 70000
)");

		auto const result = read(files);
		ASSERT_TRUE(result.sky_box);
		auto const& sky_box = *result.sky_box;
		EXPECT_EQ(sky_box.kind, sky::layout::cube);
		ASSERT_EQ(sky_box.pictures.size(), 6u);
		EXPECT_EQ(sky_box.side(cube_side::left).path, normal("p/sky/cube/l.png"));
		EXPECT_EQ(sky_box.side(cube_side::right).path, normal("p/sky/cube/r.png"));
		EXPECT_EQ(sky_box.side(cube_side::back).path, normal("p/sky/cube/b.png"));
		EXPECT_EQ(sky_box.side(cube_side::front).path, normal("p/front.png"));
		EXPECT_EQ(sky_box.side(cube_side::down).path, normal("p/sky/cube/d.png"));
		EXPECT_EQ(sky_box.side(cube_side::up).path, normal("p/sky/cube/u.png"));
		EXPECT_EQ(sky_box.side(cube_side::left).where.line, 3u);

		EXPECT_EQ(sky_box.sun, (sunlight{.yaw = 157.5_deg, .pitch = 35.0_deg, .intensity = 70000.0}));

		// a sky box is equal to its copy only
		auto changed = sky_box;
		EXPECT_EQ(changed, sky_box);
		changed.pictures[0].path = "other.png";
		EXPECT_NE(changed, sky_box);
		EXPECT_NE(changed.pictures[0], sky_box.pictures[0]);
	}

	TEST(settings, sky_box_pictures) {
		struct expected {
			std::string_view key;
			sky::layout kind;
		};
		for (auto const& [key, kind] : {
		         expected{"cross"sv, sky::layout::cross},
		         expected{"panorama"sv, sky::layout::panorama},
		         expected{"hdri"sv, sky::layout::hdri},
		     }) {
			SCOPED_TRACE(key);
			auto const result = read(std::format("sky-box:\n  {}: sky/a.png\n", key));
			ASSERT_TRUE(result.sky_box);
			EXPECT_EQ(result.sky_box->kind, kind);
			ASSERT_EQ(result.sky_box->pictures.size(), 1u);
			EXPECT_EQ(result.sky_box->pictures.front().path, normal("p/sky/a.png"));
			// not set: the defaults, or what an HDR picture says
			EXPECT_EQ(result.sky_box->sun, sunlight{});
		}
	}

	TEST(settings, sky_box_refused) {
		for (auto const text : {
		         "sky-box: sky.png\n"sv,
		         "sky-box: {}\n"sv,
		         "sky-box: {sun: {pitch: 10}}\n"sv,
		         "sky-box: {cross: a.png, hdri: b.hdr}\n"sv,
		         "sky-box: {cross: /sky/a.png}\n"sv,
		         "sky-box: {cross: 'C:\\sky\\a.png'}\n"sv,
		         "sky-box: {cross: 'https://example.com/a.png'}\n"sv,
		         "sky-box: {cross: ''}\n"sv,
		         "sky-box: {cross: [a.png]}\n"sv,
		         "sky-box: {cube: {left: l.png}}\n"sv,
		         "sky-box: {cross: a.png, sun: SW}\n"sv,
		     }) {
			SCOPED_TRACE(text);
			EXPECT_EQ(read(text).sky_box, std::nullopt);
		}
	}

	TEST(settings, sun_values) {
		auto const sun = [](std::string_view text) {
			auto const result = read(std::format("sky-box:\n  cross: a.png\n  sun: {}\n", text));
			return result.sky_box ? result.sky_box->sun : sunlight{.yaw = -1.0_deg};
		};

		EXPECT_EQ(sun("{yaw: 100.5, ambience: 0}"sv), (sunlight{.yaw = 100.5_deg, .ambience = 0.0}));
		EXPECT_EQ(sun("{yaw: N}"sv), (sunlight{.yaw = 0.0_deg}));
		EXPECT_EQ(sun("{yaw: NNW}"sv), (sunlight{.yaw = 337.5_deg}));
		EXPECT_EQ(sun("{pitch: -90}"sv), (sunlight{.pitch = -90.0_deg}));
		// out of range or of a wrong shape: not set
		EXPECT_EQ(sun("{yaw: EN}"sv), sunlight{});
		EXPECT_EQ(sun("{yaw: sw}"sv), sunlight{});
		EXPECT_EQ(sun("{pitch: 91}"sv), sunlight{});
		EXPECT_EQ(sun("{intensity: -1}"sv), sunlight{});
		EXPECT_EQ(sun("{ambience: '15000'}"sv), sunlight{});
	}

	TEST(settings, cameras) {
		auto const result = read(R"(cameras:
  - name: Front door
    room: hallway
    offset: [40, 120]
    yaw: -90
  - name: From above
    offset: [500, 400]
    elevation: 1200
    pitch: -90
    roll: 5
    fovy: 45
  - name: No offset
  - offset: [1, 2]
  - name: Wrong fovy
    offset: [0, 0]
    fovy: 180
    pitch: 91
)"sv);

		ASSERT_EQ(result.cameras.size(), 3u);
		auto const& front = result.cameras[0];
		EXPECT_EQ(front.name, "Front door"s);
		EXPECT_EQ(front.where.line, 2u);
		EXPECT_EQ(front.room, "hallway"s);
		EXPECT_EQ(front.offset, (point_2d{.x = 40_cm, .y = 120_cm}));
		EXPECT_EQ(front.elevation, camera::default_elevation);
		EXPECT_EQ(front.yaw, -90.0_deg);
		EXPECT_EQ(front.pitch, 0.0_deg);
		EXPECT_EQ(front.fovy, camera::default_fovy);

		auto const& above = result.cameras[1];
		EXPECT_EQ(above.room, std::nullopt);
		EXPECT_EQ(above.elevation, 1200.0_cm);
		EXPECT_EQ(above.pitch, -90.0_deg);
		EXPECT_EQ(above.roll, 5.0_deg);
		EXPECT_EQ(above.fovy, 45.0_deg);

		// out of range: the defaults
		EXPECT_EQ(result.cameras[2].name, "Wrong fovy"s);
		EXPECT_EQ(result.cameras[2].fovy, camera::default_fovy);
		EXPECT_EQ(result.cameras[2].pitch, 0.0_deg);

		// a camera is equal to its copy only
		auto changed = front;
		EXPECT_EQ(changed, front);
		changed.roll = 1.0_deg;
		EXPECT_NE(changed, front);
		EXPECT_NE(above, front);
	}

	TEST(settings, materials_are_shared) {
		memory_file_system files{};
		files.add("p/index.yaml", "materials: [{name: white, type: paint, color: '#ffffff'}]\n");
		auto const project = read_project(files, "p/index.yaml"sv);
		auto const materials = read_materials(project);
		auto const result = read_settings(project, materials);
		EXPECT_EQ(result.materials, materials);
		EXPECT_TRUE(result.materials->contains("white"sv));
		// nothing given: an empty library, never null
		EXPECT_NE(read_settings(project, nullptr).materials, nullptr);
	}
}  // namespace plans::testing
