// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gtest/gtest.h>
#include <filesystem>
#include <memory>
#include <optional>
#include <plans/materials.hpp>
#include <plans/project.hpp>
#include <string>
#include <string_view>
#include <variant>

namespace plans::testing {
	namespace {
		using namespace std::literals;

		std::shared_ptr<material_library const> read(memory_file_system const& files) {
			return read_materials(read_project(files, "p/index.yaml"sv));
		}

		std::shared_ptr<material_library const> read(std::string_view text) {
			memory_file_system files{};
			files.add("p/index.yaml", std::string{text});
			return read(files);
		}

		std::filesystem::path normal(std::string_view path) { return std::filesystem::path{path}.lexically_normal(); }
	}  // namespace

	TEST(materials, none) {
		auto const result = read("version: 1\n"sv);
		ASSERT_NE(result, nullptr);
		EXPECT_TRUE(result->empty());
	}

	TEST(materials, paint) {
		auto const result = read(R"(materials:
  - name: mint paint
    type: paint
    color: "#b5e3C8"
  - name: white paint
    description: Matte white, two coats
    type: paint
    color: [250, 250, 248]
    alpha: 0.5
    roughness: 0.6
    metallic: 1
)"sv);
		ASSERT_EQ(result->size(), 2u);

		auto const& mint = result->at("mint paint");
		EXPECT_EQ(mint.name, "mint paint"s);
		EXPECT_EQ(mint.description, ""s);
		EXPECT_EQ(mint.where.line, 2u);
		EXPECT_EQ(mint.look, (std::variant<paint, tiles>{paint{.color = {0xb5, 0xe3, 0xc8}}}));

		EXPECT_EQ(result->at("white paint").description, "Matte white, two coats"s);
		EXPECT_EQ(result->at("white paint").look,
		          (std::variant<paint, tiles>{
		              paint{.color = {250, 250, 248}, .alpha = 0.5, .roughness = 0.6, .metallic = 1.0}}));
	}

	TEST(materials, tiles) {
		memory_file_system files{};
		files.add("p/index.yaml", "include: [looks/materials.yaml]\n").add("p/looks/materials.yaml", R"(materials:
  - name: white tiles
    type: tiles
    size: [30, 60]
    base: tiles/white-glazed.png
    roughness: 0.2
    grout:
      width: 0.3
      color: "#d8d8d8"
  - name: red brick
    description: Hand-made, from the old barn
    type: tiles
    size: [25, 6.5]
    base: tiles\brick.png
    bump map: ../bumps/brick.png
    max depth: 0.4
    roughness map: ../maps/brick-roughness.png
    metallic: 0.25
    offset.x: 12.5
    grout:
      width: 1
      color: [190, 185, 175]
      depth: 0.5
  - name: no grout
    type: tiles
    size: [10, 10]
    base: a.png
    offset.y: -2
    grout:
      width: 0.05
      color: "#000000"
)");

		auto const result = read(files);
		ASSERT_EQ(result->size(), 3u);

		auto const* white = std::get_if<tiles>(&result->at("white tiles").look);
		ASSERT_NE(white, nullptr);
		EXPECT_EQ(white->size, (size_2d{.width = 30_cm, .height = 60_cm}));
		EXPECT_EQ(white->base.path, normal("p/looks/tiles/white-glazed.png"));
		EXPECT_EQ(white->bump_map, std::nullopt);
		EXPECT_EQ(white->max_depth, std::nullopt);
		EXPECT_EQ(white->roughness, fraction_or_map{0.2});
		EXPECT_EQ(white->metallic, fraction_or_map{0.0});
		EXPECT_EQ(white->offset_x, std::nullopt);
		EXPECT_EQ(white->offset_y, std::nullopt);
		EXPECT_EQ(white->grout, (grout{.width = 0.3_cm, .color = {0xd8, 0xd8, 0xd8}, .depth = grout::default_depth}));

		auto const* brick = std::get_if<tiles>(&result->at("red brick").look);
		ASSERT_NE(brick, nullptr);
		EXPECT_EQ(result->at("red brick").description, "Hand-made, from the old barn"s);
		EXPECT_EQ(brick->base.path, normal("p/looks/tiles/brick.png"));
		ASSERT_TRUE(brick->bump_map);
		EXPECT_EQ(brick->bump_map->path, normal("p/bumps/brick.png"));
		EXPECT_EQ(brick->max_depth, 0.4_cm);
		auto const* roughness = std::get_if<resource>(&brick->roughness);
		ASSERT_NE(roughness, nullptr);
		EXPECT_EQ(roughness->path, normal("p/maps/brick-roughness.png"));
		EXPECT_EQ(brick->metallic, fraction_or_map{0.25});
		EXPECT_EQ(brick->offset_x, 12.5_cm);
		EXPECT_EQ(brick->grout, (grout{.width = 1_cm, .color = {190, 185, 175}, .depth = 0.5_cm}));

		auto const* plain = std::get_if<tiles>(&result->at("no grout").look);
		ASSERT_NE(plain, nullptr);
		EXPECT_EQ(plain->offset_y, -2_cm);
		// narrower than 1 millimeter
		EXPECT_EQ(plain->grout, std::nullopt);

		// tiles are equal to their copy only
		auto changed = *brick;
		EXPECT_EQ(changed, *brick);
		changed.offset_y = 1_cm;
		EXPECT_NE(changed, *brick);
		EXPECT_NE(*plain, *brick);
	}

	TEST(materials, replaced_by_name) {
		memory_file_system files{};
		files
		    .add("p/index.yaml", R"(include: [base.yaml]
materials:
  - {name: wall, type: paint, color: "#ff0000"}
)")
		    .add("p/base.yaml", R"(materials:
  - {name: wall, type: paint, color: "#00ff00"}
  - {name: floor, type: paint, color: "#0000ff"}
)");

		auto const result = read(files);
		ASSERT_EQ(result->size(), 2u);
		EXPECT_EQ(std::get<paint>(result->at("wall").look).color, (color{255, 0, 0}));
		EXPECT_EQ(std::get<paint>(result->at("floor").look).color, (color{0, 0, 255}));
	}

	TEST(materials, wrong_shapes_are_left_out) {
		auto const result = read(R"(materials:
  - {type: paint, color: "#ffffff"}
  - {name: no type, color: "#ffffff"}
  - {name: other type, type: glass, color: "#ffffff"}
  - {name: no color, type: paint}
  - {name: short hex, type: paint, color: "#fff"}
  - {name: not hex, type: paint, color: "#ggffff"}
  - {name: signed hex, type: paint, color: "#+fffff"}
  - {name: big byte, type: paint, color: [256, 0, 0]}
  - {name: real byte, type: paint, color: [1.5, 0, 0]}
  - {name: two bytes, type: paint, color: [1, 0]}
  - {name: rough, type: paint, color: "#ffffff", roughness: 2}
  - {name: alpha, type: paint, color: "#ffffff", alpha: -1}
  - {name: no texture, type: tiles, size: [1, 1]}
  - {name: no size, type: tiles, base: a.png}
  - {name: flat size, type: tiles, size: [1, 0], base: a.png}
  - {name: absolute, type: tiles, size: [1, 1], base: /a.png}
  - {name: both offsets, type: tiles, size: [1, 1], base: a.png, offset.x: 1, offset.y: 1}
  - {name: grout color, type: tiles, size: [1, 1], base: a.png, grout: {width: 1}}
  - {name: grout depth, type: tiles, size: [1, 1], base: a.png, grout: {width: 1, color: "#000000", depth: -1}}
  - {name: bumps, type: tiles, size: [1, 1], base: a.png, bump map: "", max depth: 1}
  - {name: no depth, type: tiles, size: [1, 1], base: a.png, bump map: b.png}
  - {name: flat depth, type: tiles, size: [1, 1], base: a.png, bump map: b.png, max depth: 0}
  - {name: deep, type: tiles, size: [1, 1], base: a.png, bump map: b.png, max depth: -1}
  - {name: depth only, type: tiles, size: [1, 1], base: a.png, max depth: 1}
  - {name: rough map, type: tiles, size: [1, 1], base: a.png, roughness map: ""}
  - {name: both roughness, type: tiles, size: [1, 1], base: a.png, roughness: 0.5, roughness map: r.png}
  - {name: both metallic, type: tiles, size: [1, 1], base: a.png, metallic: 0.5, metallic map: m.png}
  - {name: old texture, type: tiles, size: [1, 1], texture: a.png}
  - {name: description, description: [a, b], type: paint, color: "#ffffff"}
  - {name: valid, type: paint, color: "#ffffff"}
)"sv);
		ASSERT_EQ(result->size(), 1u);
		EXPECT_TRUE(result->contains("valid"sv));
	}
}  // namespace plans::testing
