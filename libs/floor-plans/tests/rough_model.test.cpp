// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gtest/gtest.h>
#include <cmath>
#include <cstddef>
#include <glm/gtc/epsilon.hpp>
#include <optional>
#include <plans/blueprint.hpp>
#include <plans/floor_layout.hpp>
#include <plans/rough_model.hpp>
#include <string>
#include <utility>
#include <vector>

namespace plans::testing {
	namespace {
		constexpr float near = 1e-4f;

		point_2d pt(double x, double y) { return {.x = as_cm(x), .y = as_cm(y)}; }

		wall at(std::string name,
		        double x,
		        double y,
		        double degrees,
		        double length,
		        std::optional<double> height = {}) {
			wall result{
			    .name = std::move(name), .origin = pt(x, y), .direction = as_deg(degrees), .length = as_cm(length)};
			if (height) result.height = as_cm(*height);
			return result;
		}

		// `offset` from the start of the right side of the wall
		wall with_opening(wall result, double offset, double width, double height, double elevation = 0) {
			result.openings.push_back({
			    .offset = as_cm(offset),
			    .width = as_cm(width),
			    .height = as_cm(height),
			    .elevation = as_cm(elevation),
			});
			return result;
		}

		wall invisible(std::string name, double x, double y, double degrees, double length) {
			auto result = at(std::move(name), x, y, degrees, length);
			result.invisible = true;
			return result;
		}

		// walls 20 cm wide and 250 cm tall, unless they say otherwise
		pyxel::gfx::loaded_model model_of(std::vector<wall> walls) {
			blueprint bp{};
			bp.settings.defaults.wall_width = as_cm(20);
			bp.settings.defaults.wall_height = as_cm(250);
			bp.floor_plan.walls = std::move(walls);
			return rough_model(lay_out(bp));
		}

		std::vector<wall> square_room() {
			return {
			    at("north", -10, 0, 0, 220),
			    at("east", 200, -10, 90, 220),
			    at("south", 210, 200, 180, 220),
			    at("west", 0, 210, 270, 220),
			};
		}

		struct quad {
			glm::vec3 low_A;
			glm::vec3 high_B;
			glm::vec3 normal;
		};

		std::vector<quad> quads_of(pyxel::gfx::loaded_model const& model) {
			std::vector<quad> result{};
			if (model.meshes.empty()) return result;
			auto const& mesh = model.meshes.front();
			for (size_t first = 0; first + 3 < mesh.positions.size(); first += 4) {
				result.push_back({mesh.positions[first], mesh.positions[first + 3], mesh.normals[first]});
			}
			return result;
		}

		bool same(glm::vec3 const& lhs, glm::vec3 const& rhs) { return glm::all(glm::epsilonEqual(lhs, rhs, near)); }

		constexpr glm::vec3 up{0.0f, 1.0f, 0.0f};
		constexpr glm::vec3 down{0.0f, -1.0f, 0.0f};

		// the area, in square meters, of the flat triangles lying at the given
		// height and looking the given way
		float area_of(pyxel::gfx::loaded_model::mesh const& mesh, float height, glm::vec3 const& normal) {
			auto result = 0.0f;
			for (size_t index = 0; index + 2 < mesh.indices.size(); index += 3) {
				auto const& a = mesh.positions[mesh.indices[index]];
				auto const& b = mesh.positions[mesh.indices[index + 1]];
				auto const& c = mesh.positions[mesh.indices[index + 2]];
				if (std::abs(a.y - height) > near || std::abs(b.y - height) > near || std::abs(c.y - height) > near)
					continue;
				auto const cross = glm::cross(b - a, c - a);
				if (glm::dot(cross, normal) <= 0.0f) continue;
				result += glm::length(cross) / 2;
			}
			return result;
		}

		// the area, in square meters, of the triangles looking the given way,
		// at any height
		float area_facing(pyxel::gfx::loaded_model::mesh const& mesh, glm::vec3 const& normal) {
			auto result = 0.0f;
			for (size_t index = 0; index + 2 < mesh.indices.size(); index += 3) {
				auto const& a = mesh.positions[mesh.indices[index]];
				auto const& b = mesh.positions[mesh.indices[index + 1]];
				auto const& c = mesh.positions[mesh.indices[index + 2]];
				auto const cross = glm::cross(b - a, c - a);
				auto const size = glm::length(cross);
				if (size <= 0.0f || glm::dot(cross / size, normal) < 1.0f - near) continue;
				result += size / 2;
			}
			return result;
		}

		void expect_windings_follow_normals(pyxel::gfx::loaded_model const& model) {
			for (auto const& mesh : model.meshes) {
				ASSERT_EQ(mesh.indices.size() % 3, 0u);
				ASSERT_EQ(mesh.normals.size(), mesh.positions.size());
				for (size_t index = 0; index < mesh.indices.size(); index += 3) {
					auto const& a = mesh.positions[mesh.indices[index]];
					auto const& b = mesh.positions[mesh.indices[index + 1]];
					auto const& c = mesh.positions[mesh.indices[index + 2]];
					auto const winding = glm::normalize(glm::cross(b - a, c - a));
					EXPECT_TRUE(same(winding, mesh.normals[mesh.indices[index]]))
					    << "material " << mesh.material << ", triangle #" << index / 3;
				}
			}
		}

		constexpr glm::vec3 to_x{1.0f, 0.0f, 0.0f};
		constexpr glm::vec3 from_x{-1.0f, 0.0f, 0.0f};
		constexpr glm::vec3 to_z{0.0f, 0.0f, 1.0f};
		constexpr glm::vec3 from_z{0.0f, 0.0f, -1.0f};

		std::optional<quad> find(std::vector<quad> const& quads, glm::vec3 const& low_A, glm::vec3 const& high_B) {
			for (auto const& item : quads) {
				if (same(item.low_A, low_A) && same(item.high_B, high_B)) return item;
			}
			return std::nullopt;
		}
	}  // namespace

	TEST(rough_model, lone_wall_is_a_box_plugged_from_both_ends) {
		auto const model = model_of({at("lone", 0, 0, 0, 100)});
		ASSERT_EQ(model.nodes.size(), 1u);
		ASSERT_EQ(model.meshes.size(), 2u);
		ASSERT_EQ(model.materials.size(), 3u);
		EXPECT_EQ(model.nodes.front().meshes, (std::vector<size_t>{0, 1}));
		EXPECT_EQ(model.meshes[1].material, 1u);
		EXPECT_EQ(model.materials[1].base_color, (glm::vec4{0.0f, 0.0f, 0.0f, 1.0f}));
		EXPECT_EQ(model.materials[2].base_color, (glm::vec4{1.0f, 1.0f, 1.0f, 1.0f}));

		auto const& mesh = model.meshes.front();
		EXPECT_EQ(mesh.positions.size(), 16u);
		EXPECT_EQ(mesh.normals.size(), 16u);
		EXPECT_EQ(mesh.indices.size(), 24u);

		auto const box = model.bounds();
		EXPECT_TRUE(same(box.min, {0.0f, 0.0f, -0.1f}));
		EXPECT_TRUE(same(box.max, {1.0f, 2.5f, 0.1f}));

		// the face along the top of the plan looks up the plan, to -Z
		auto const quads = quads_of(model);
		auto const top = find(quads, {0.0f, 0.0f, -0.1f}, {1.0f, 2.5f, -0.1f});
		ASSERT_TRUE(top);
		EXPECT_TRUE(same(top->normal, {0.0f, 0.0f, -1.0f}));

		// the whole footprint, at the top and at the bottom
		EXPECT_NEAR(area_of(model.meshes[1], 2.5f, up), 0.2f, near);
		EXPECT_NEAR(area_of(model.meshes[1], 0.0f, down), 0.2f, near);
	}

	TEST(rough_model, triangles_face_where_the_normals_look) {
		auto walls = square_room();
		walls.push_back(at("frame", 80, 20, 0, 40, 120));
		auto const model = model_of(std::move(walls));
		ASSERT_EQ(model.meshes.size(), 3u);
		expect_windings_follow_normals(model);
	}

	TEST(rough_model, plugs_close_the_walls_around_the_room) {
		// 220 by 220 around, 180 by 180 inside
		auto const model = model_of(square_room());
		ASSERT_EQ(model.meshes.size(), 3u);
		auto const& plugs = model.meshes[1];
		EXPECT_NEAR(area_of(plugs, 2.5f, up), 1.6f, near);
		EXPECT_NEAR(area_of(plugs, 0.0f, down), 1.6f, near);
		EXPECT_NEAR(area_of(plugs, 2.5f, down) + area_of(plugs, 0.0f, up), 0.0f, near);

		// no wall is lower than the others, so there are no lids
		EXPECT_NEAR(area_of(model.meshes.front(), 2.5f, up), 0.0f, near);
	}

	TEST(rough_model, lower_wall_has_a_lid_and_no_plug_on_top) {
		auto walls = square_room();
		walls.push_back(at("frame", 80, 20, 0, 40, 120));
		auto const model = model_of(std::move(walls));
		ASSERT_EQ(model.meshes.size(), 3u);

		// the frame, 40 by 20, closed at its own height
		auto const& wall_mesh = model.meshes.front();
		EXPECT_NEAR(area_of(wall_mesh, 1.2f, up), 0.08f, near);
		auto const lid = find(quads_of(model), {0.8f, 1.2f, 0.1f}, {0.8f, 1.2f, 0.3f});
		ASSERT_TRUE(lid);
		EXPECT_TRUE(same(lid->normal, up));

		// the plug on top leaves the frame out, the one at the bottom has it
		auto const& plugs = model.meshes[1];
		EXPECT_NEAR(area_of(plugs, 2.5f, up), 1.6f, near);
		EXPECT_NEAR(area_of(plugs, 1.2f, up), 0.0f, near);
		EXPECT_NEAR(area_of(plugs, 0.0f, down), 1.68f, near);
	}

	TEST(rough_model, room_has_a_white_floor_and_ceiling) {
		// 180 by 180 inside
		auto const model = model_of(square_room());
		ASSERT_EQ(model.meshes.size(), 3u);
		auto const& rooms = model.meshes[2];
		EXPECT_EQ(rooms.material, 2u);
		EXPECT_NEAR(area_of(rooms, 0.0f, up), 3.24f, near);
		EXPECT_NEAR(area_of(rooms, 2.5f, down), 3.24f, near);
		EXPECT_NEAR(area_of(rooms, 0.0f, down) + area_of(rooms, 2.5f, up), 0.0f, near);
	}

	TEST(rough_model, structures_cut_holes_in_the_floor_and_ceiling) {
		auto walls = square_room();
		// a pillar up to the ceiling, 40 by 20, and a frame, 40 by 20, below it
		walls.push_back(at("pillar", 40, 100, 0, 40));
		walls.push_back(at("frame", 120, 100, 0, 40, 120));
		auto const model = model_of(std::move(walls));
		ASSERT_EQ(model.meshes.size(), 3u);
		auto const& rooms = model.meshes[2];
		EXPECT_NEAR(area_of(rooms, 0.0f, up), 3.24f - 0.16f, near);
		EXPECT_NEAR(area_of(rooms, 2.5f, down), 3.24f - 0.08f, near);
	}

	TEST(rough_model, open_room_has_a_floor_and_no_ceiling) {
		// the south wall is lower than the others
		auto walls = square_room();
		walls[2].height = as_cm(120);
		auto const model = model_of(std::move(walls));
		ASSERT_EQ(model.meshes.size(), 3u);
		auto const& rooms = model.meshes[2];
		EXPECT_GT(area_of(rooms, 0.0f, up), 3.0f);
		EXPECT_NEAR(area_of(rooms, 2.5f, down), 0.0f, near);
	}

	TEST(rough_model, face_behind_a_lower_wall_starts_above_it) {
		auto walls = square_room();
		walls.push_back(at("frame", 80, 20, 0, 40, 120));
		auto const quads = quads_of(model_of(std::move(walls)));

		// the north wall above the frame, looking into the room
		auto const above = find(quads, {1.2f, 1.2f, 0.1f}, {0.8f, 2.5f, 0.1f});
		ASSERT_TRUE(above);
		EXPECT_TRUE(same(above->normal, {0.0f, 0.0f, 1.0f}));

		// the front of the frame, as tall as the frame
		EXPECT_TRUE(find(quads, {1.2f, 0.0f, 0.3f}, {0.8f, 1.2f, 0.3f}));
		// and no face behind it
		EXPECT_FALSE(find(quads, {1.2f, 0.0f, 0.1f}, {0.8f, 2.5f, 0.1f}));
		EXPECT_FALSE(find(quads, {0.8f, 0.0f, 0.1f}, {1.2f, 1.2f, 0.1f}));
	}

	TEST(rough_model, invisible_walls_add_nothing) {
		// the knife cuts the faces it touches in two, but adds none of its own
		auto const length_of = [](pyxel::gfx::loaded_model const& model) {
			auto result = 0.0f;
			for (auto const& item : quads_of(model)) {
				result += glm::length(glm::vec2{item.high_B.x - item.low_A.x, item.high_B.z - item.low_A.z});
			}
			return result;
		};

		auto const without = model_of(square_room());
		auto walls = square_room();
		walls.push_back(invisible("knife", 100, 10, 90, 180));
		auto const with = model_of(std::move(walls));

		EXPECT_EQ(quads_of(with).size(), quads_of(without).size() + 2);
		EXPECT_NEAR(length_of(with), length_of(without), near);
		for (auto const& item : quads_of(with)) {
			EXPECT_FALSE(item.low_A.x == item.high_B.x && std::abs(item.low_A.x - 1.0f) < near);
		}
	}

	TEST(rough_model, window_goes_through_the_wall) {
		// 80 by 100, 90 above the floor, 100 from the start of the wall
		auto const model = model_of({with_opening(at("lone", 0, 0, 0, 300), 100, 80, 100, 90)});
		ASSERT_EQ(model.meshes.size(), 2u);
		expect_windings_follow_normals(model);
		auto const& walls = model.meshes.front();

		// both faces of the wall, with the hole
		EXPECT_NEAR(area_facing(walls, from_z), 7.5f - 0.8f, near);
		EXPECT_NEAR(area_facing(walls, to_z), 7.5f - 0.8f, near);
		// each end of the wall, and the side of the hole looking the same way
		EXPECT_NEAR(area_facing(walls, to_x), 0.5f + 0.2f, near);
		EXPECT_NEAR(area_facing(walls, from_x), 0.5f + 0.2f, near);
		auto const side = find(quads_of(model), {1.0f, 0.9f, -0.1f}, {1.0f, 1.9f, 0.1f});
		ASSERT_TRUE(side);
		EXPECT_TRUE(same(side->normal, to_x));

		// the sill and the head
		EXPECT_NEAR(area_of(walls, 0.9f, up), 0.16f, near);
		EXPECT_NEAR(area_of(walls, 1.9f, down), 0.16f, near);
		// the plugs stay whole
		EXPECT_NEAR(area_of(model.meshes[1], 2.5f, up), 0.6f, near);
		EXPECT_NEAR(area_of(model.meshes[1], 0.0f, down), 0.6f, near);
	}

	TEST(rough_model, door_opens_the_floor_into_it) {
		auto walls = square_room();
		walls[0] = with_opening(walls[0], 100, 80, 200);
		auto const model = model_of(std::move(walls));
		ASSERT_EQ(model.meshes.size(), 3u);
		expect_windings_follow_normals(model);

		auto const& wall_mesh = model.meshes.front();
		EXPECT_NEAR(area_of(wall_mesh, 2.0f, down), 0.16f, near);
		EXPECT_NEAR(area_of(wall_mesh, 0.0f, up), 0.0f, near);

		auto const& plugs = model.meshes[1];
		EXPECT_NEAR(area_of(plugs, 0.0f, down), 1.6f - 0.16f, near);
		EXPECT_NEAR(area_of(plugs, 2.5f, up), 1.6f, near);

		auto const& rooms = model.meshes[2];
		EXPECT_NEAR(area_of(rooms, 0.0f, up), 3.24f + 0.16f, near);
		EXPECT_NEAR(area_of(rooms, 2.5f, down), 3.24f, near);
	}

	TEST(rough_model, opening_up_to_the_ceiling_opens_it_too) {
		auto walls = square_room();
		walls[0] = with_opening(walls[0], 100, 80, 250);
		auto const model = model_of(std::move(walls));
		ASSERT_EQ(model.meshes.size(), 3u);
		expect_windings_follow_normals(model);

		// no head, nor sill
		auto const& wall_mesh = model.meshes.front();
		EXPECT_NEAR(area_of(wall_mesh, 2.5f, down), 0.0f, near);
		EXPECT_NEAR(area_of(wall_mesh, 0.0f, up), 0.0f, near);

		auto const& plugs = model.meshes[1];
		EXPECT_NEAR(area_of(plugs, 0.0f, down), 1.6f - 0.16f, near);
		EXPECT_NEAR(area_of(plugs, 2.5f, up), 1.6f - 0.16f, near);

		auto const& rooms = model.meshes[2];
		EXPECT_NEAR(area_of(rooms, 0.0f, up), 3.24f + 0.16f, near);
		EXPECT_NEAR(area_of(rooms, 2.5f, down), 3.24f + 0.16f, near);
	}

	TEST(rough_model, opening_up_to_a_lower_wall_cuts_its_top) {
		auto walls = square_room();
		// the frame is 40 by 20 and 120 tall, the hole 20 wide, from 50 up
		walls.push_back(with_opening(at("frame", 80, 20, 0, 40, 120), 10, 20, 100, 50));
		auto const model = model_of(std::move(walls));
		ASSERT_EQ(model.meshes.size(), 3u);
		expect_windings_follow_normals(model);

		auto const& wall_mesh = model.meshes.front();
		EXPECT_NEAR(area_of(wall_mesh, 1.2f, up), 0.08f - 0.04f, near);
		EXPECT_NEAR(area_of(wall_mesh, 0.5f, up), 0.04f, near);
		// neither the floor around the frame, nor the ceiling change
		EXPECT_NEAR(area_of(model.meshes[2], 0.0f, up), 3.24f - 0.08f, near);
		EXPECT_NEAR(area_of(model.meshes[2], 2.5f, down), 3.24f, near);
	}

	TEST(rough_model, opening_past_the_end_cuts_only_the_wall) {
		// 100 wide, from 250 on a wall 300 long
		auto const model = model_of({with_opening(at("lone", 0, 0, 0, 300), 250, 100, 100, 90)});
		ASSERT_EQ(model.meshes.size(), 2u);
		expect_windings_follow_normals(model);
		auto const& walls = model.meshes.front();

		EXPECT_NEAR(area_facing(walls, from_z), 7.5f - 0.5f, near);
		// the end of the wall, with the hole, and the side of the hole
		EXPECT_NEAR(area_facing(walls, to_x), 0.5f - 0.2f + 0.2f, near);
		// the start of the wall, and no side of the hole past the end
		EXPECT_NEAR(area_facing(walls, from_x), 0.5f, near);
		EXPECT_NEAR(area_of(walls, 0.9f, up), 0.1f, near);
		EXPECT_NEAR(area_of(walls, 1.9f, down), 0.1f, near);
	}

	TEST(rough_model, opening_outside_of_the_wall_cuts_nothing) {
		auto const without = model_of({at("lone", 0, 0, 0, 300)});
		auto const with = model_of({with_opening(at("lone", 0, 0, 0, 300), 300, 100, 100)});
		ASSERT_EQ(with.meshes.size(), without.meshes.size());
		for (size_t index = 0; index < with.meshes.size(); ++index) {
			EXPECT_EQ(with.meshes[index].positions, without.meshes[index].positions);
			EXPECT_EQ(with.meshes[index].indices, without.meshes[index].indices);
		}
	}

	TEST(rough_model, overlapping_openings_make_one_hole) {
		// 50 to 150 along the wall and 90 to 190 up, then 100 to 200 and 50
		// to 200 up; they overlap from 100 to 150, and from 90 to 190
		auto wall = with_opening(at("lone", 0, 0, 0, 300), 50, 100, 100, 90);
		wall = with_opening(std::move(wall), 100, 100, 150, 50);
		auto const model = model_of({std::move(wall)});
		ASSERT_EQ(model.meshes.size(), 2u);
		expect_windings_follow_normals(model);
		auto const& walls = model.meshes.front();

		EXPECT_NEAR(area_facing(walls, from_z), 7.5f - 2.0f, near);
		EXPECT_NEAR(area_facing(walls, to_z), 7.5f - 2.0f, near);
		// the end, the first side of the first hole, the first side of the
		// second one below and above the first one
		EXPECT_NEAR(area_facing(walls, to_x), 0.5f + 0.2f + 0.08f + 0.02f, near);
		// the start, the far side of the second hole; the far side of the
		// first one opens into the second one
		EXPECT_NEAR(area_facing(walls, from_x), 0.5f + 0.3f, near);

		// the sills and the heads, but where the other hole goes on
		EXPECT_NEAR(area_of(walls, 0.9f, up), 0.1f, near);
		EXPECT_NEAR(area_of(walls, 0.5f, up), 0.2f, near);
		EXPECT_NEAR(area_of(walls, 1.9f, down), 0.1f, near);
		EXPECT_NEAR(area_of(walls, 2.0f, down), 0.2f, near);
	}

	TEST(rough_model, opening_into_another_wall_leaves_it_whole) {
		// from 140 to 240 across the plan, the north wall ends at 210, and
		// the east wall covers it from 190
		auto walls = square_room();
		walls[0] = with_opening(walls[0], 150, 100, 250);
		auto const model = model_of(std::move(walls));
		ASSERT_EQ(model.meshes.size(), 3u);
		expect_windings_follow_normals(model);

		// the outside of the north wall stays in the corner, in the east
		// wall; the inside of the south wall looks the same way
		auto const& wall_mesh = model.meshes.front();
		EXPECT_NEAR(area_facing(wall_mesh, from_z), 5.5f - 1.25f + 4.5f, near);
		// the outside of the east wall stays whole; with the inside of the
		// west wall and the side of the hole at its start
		EXPECT_NEAR(area_facing(wall_mesh, to_x), 5.5f + 4.5f + 0.5f, near);

		auto const& plugs = model.meshes[1];
		EXPECT_NEAR(area_of(plugs, 0.0f, down), 1.6f - 0.1f, near);
		EXPECT_NEAR(area_of(plugs, 2.5f, up), 1.6f - 0.1f, near);
		auto const& rooms = model.meshes[2];
		EXPECT_NEAR(area_of(rooms, 0.0f, up), 3.24f + 0.1f, near);
		EXPECT_NEAR(area_of(rooms, 2.5f, down), 3.24f + 0.1f, near);
	}

	TEST(rough_model, side_of_a_hole_stops_at_another_wall) {
		// a window from 100 to 160 across the plan, and a partition going
		// south from the middle of the north wall, at 90 to 110: the side at
		// 100 is cut in half, the inner half lies in the partition
		auto walls = square_room();
		walls[0] = with_opening(walls[0], 110, 60, 100, 90);
		walls.push_back(at("partition", 100, 0, 90, 100));
		auto const model = model_of(std::move(walls));
		ASSERT_EQ(model.meshes.size(), 3u);
		expect_windings_follow_normals(model);

		auto const quads = quads_of(model);
		auto const side = find(quads, {1.0f, 0.9f, -0.1f}, {1.0f, 1.9f, 0.0f});
		ASSERT_TRUE(side);
		EXPECT_TRUE(same(side->normal, to_x));
		EXPECT_FALSE(find(quads, {1.0f, 0.9f, -0.1f}, {1.0f, 1.9f, 0.1f}));
		EXPECT_FALSE(find(quads, {1.0f, 0.9f, 0.0f}, {1.0f, 1.9f, 0.1f}));
		// the side at 160 stays whole
		EXPECT_TRUE(find(quads, {1.6f, 0.9f, 0.1f}, {1.6f, 1.9f, -0.1f}));
	}

	TEST(rough_model, door_in_a_wall_inside_the_room_keeps_the_floor_a_hole) {
		// a wall of 140 by 20 inside the room, with a door of 80 in it; the
		// floor of the room stays a hole in the plugs, with the two parts of
		// the inner wall as islands in it
		auto walls = square_room();
		walls.push_back(with_opening(at("inner", 20, 100, 0, 140), 30, 80, 200));
		auto const model = model_of(std::move(walls));
		ASSERT_EQ(model.meshes.size(), 3u);
		expect_windings_follow_normals(model);

		auto const& plugs = model.meshes[1];
		EXPECT_NEAR(area_of(plugs, 0.0f, down), 1.6f + 0.28f - 0.16f, near);
		EXPECT_NEAR(area_of(plugs, 2.5f, up), 1.6f + 0.28f, near);
		auto const& rooms = model.meshes[2];
		EXPECT_NEAR(area_of(rooms, 0.0f, up), 3.24f - 0.28f + 0.16f, near);
		EXPECT_NEAR(area_of(rooms, 2.5f, down), 3.24f - 0.28f, near);
	}

	TEST(rough_model, nothing_to_raise_gives_no_mesh) {
		auto const model = model_of({invisible("knife", 0, 0, 0, 100)});
		ASSERT_EQ(model.nodes.size(), 1u);
		EXPECT_TRUE(model.nodes.front().meshes.empty());
		EXPECT_TRUE(model.meshes.empty());
	}
}  // namespace plans::testing
