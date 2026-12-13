// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gtest/gtest.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <memory>
#include <optional>
#include <plans/blueprint.hpp>
#include <plans/floor_layout.hpp>
#include <plans/rough_model.hpp>
#include <pyxel/math/glm_ext.hpp>
#include <string>
#include <string_view>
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
		pyxel::gfx::loaded_model model_of(std::vector<wall> walls,
		                                  pyxel::gfx::loaded_model (*build)(floor_layout const&) = rough_model) {
			blueprint bp{};
			bp.settings.defaults.wall_width = as_cm(20);
			bp.settings.defaults.wall_height = as_cm(250);
			bp.floor_plan.walls = std::move(walls);
			return build(lay_out(bp));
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

		// Every triangle has its texture coordinates in centimeters, u along
		// the tangent and v against the bitangent, cross(normal, tangent)
		// times the sign in w, which points up the image.
		void expect_texture_follows_tangents(pyxel::gfx::loaded_model const& model) {
			for (auto const& mesh : model.meshes) {
				auto const& uvs = mesh.uvs[0];
				ASSERT_EQ(uvs.size(), mesh.positions.size());
				ASSERT_EQ(mesh.tangents.size(), mesh.positions.size());
				for (size_t index = 0; index < mesh.indices.size(); index += 3) {
					auto const a = mesh.indices[index];
					auto const b = mesh.indices[index + 1];
					auto const c = mesh.indices[index + 2];
					auto const e1 = mesh.positions[b] - mesh.positions[a];
					auto const e2 = mesh.positions[c] - mesh.positions[a];
					auto const d1 = uvs[b] - uvs[a];
					auto const d2 = uvs[c] - uvs[a];
					auto const det = d1.x * d2.y - d2.x * d1.y;
					ASSERT_GT(std::abs(det), near) << "material " << mesh.material << ", triangle #" << index / 3;
					auto const along_u = (e1 * d2.y - e2 * d1.y) / det;
					auto const along_v = (e2 * d1.x - e1 * d2.x) / det;
					auto const& tangent = mesh.tangents[a];
					auto const bitangent = glm::cross(mesh.normals[a], glm::vec3{tangent}) * tangent.w;
					EXPECT_TRUE(same(along_u, glm::vec3{tangent} * 0.01f))
					    << "material " << mesh.material << ", triangle #" << index / 3;
					EXPECT_TRUE(same(along_v, bitangent * -0.01f))
					    << "material " << mesh.material << ", triangle #" << index / 3;
				}
			}
		}

		// The texture coordinates of every triangle of the mesh, in
		// centimeters from the origin of its tiles, which `origin_at` gives for
		// the center of the triangle on the plan: on a flat face, (x, y) of the
		// plan less the origin; on a standing one, u from the origin along the
		// tangent and v down from the floor.
		void expect_tiles_from(pyxel::gfx::loaded_model::mesh const& mesh, auto const& origin_at) {
			auto const plan = [&](unsigned index) {
				auto const& pos = mesh.positions[index];
				return glm::vec2{pos.x, pos.z} * 100.0f;
			};
			for (size_t index = 0; index + 2 < mesh.indices.size(); index += 3) {
				std::array const corners{mesh.indices[index], mesh.indices[index + 1], mesh.indices[index + 2]};
				auto const center = (plan(corners[0]) + plan(corners[1]) + plan(corners[2])) / 3.0f;
				glm::vec2 const origin = origin_at(center);
				for (auto const corner : corners) {
					auto const& uv = mesh.uvs[0][corner];
					auto const from_origin = plan(corner) - origin;
					if (std::abs(mesh.normals[corner].y) > 0.5f) {
						EXPECT_NEAR(uv.x, from_origin.x, 1e-2f) << "triangle #" << index / 3;
						EXPECT_NEAR(uv.y, from_origin.y, 1e-2f) << "triangle #" << index / 3;
						continue;
					}
					auto const& tangent = mesh.tangents[corner];
					EXPECT_NEAR(uv.x, glm::dot(from_origin, glm::vec2{tangent.x, tangent.z}), 1e-2f)
					    << "triangle #" << index / 3;
					EXPECT_NEAR(uv.y, -mesh.positions[corner].y * 100, 1e-2f) << "triangle #" << index / 3;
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

		// the mesh of the given material, if there is one
		pyxel::gfx::loaded_model::mesh const* mesh_of(pyxel::gfx::loaded_model const& model, size_t material) {
			for (auto const& mesh : model.meshes) {
				if (mesh.material == material) return &mesh;
			}
			return nullptr;
		}

		// the area, in square meters, of every triangle of the model looking
		// the given way
		float area_facing(pyxel::gfx::loaded_model const& model, glm::vec3 const& normal) {
			auto result = 0.0f;
			for (auto const& mesh : model.meshes) {
				result += area_facing(mesh, normal);
			}
			return result;
		}

		// the square room, cut in two by an invisible wall from north to
		// south, 100 cm from either side
		std::vector<wall> halved_room() {
			auto walls = square_room();
			walls.push_back(invisible("knife", 100, 10, 90, 180));
			return walls;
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

	TEST(rough_model, texture_follows_the_tangents) {
		auto walls = square_room();
		walls[0] = with_opening(walls[0], 50, 80, 120, 90);
		walls[1] = with_opening(walls[1], 40, 90, 210);
		walls.push_back(at("frame", 80, 20, 0, 40, 120));
		expect_texture_follows_tangents(model_of(std::move(walls)));
	}

	TEST(rough_model, floor_takes_its_texture_from_the_plan) {
		auto const model = model_of(square_room());
		ASSERT_EQ(model.meshes.size(), 3u);
		for (auto const* mesh : {&model.meshes[1], &model.meshes[2]}) {
			for (size_t index = 0; index < mesh->positions.size(); ++index) {
				auto const& pos = mesh->positions[index];
				EXPECT_NEAR(mesh->uvs[0][index].x, pos.x * 100, 1e-3f);
				EXPECT_NEAR(mesh->uvs[0][index].y, pos.z * 100, 1e-3f);
			}
		}
	}

	TEST(rough_model, wall_texture_starts_at_the_floor) {
		auto const model = model_of(square_room());
		ASSERT_FALSE(model.meshes.empty());
		auto const& mesh = model.meshes.front();
		for (size_t index = 0; index < mesh.positions.size(); ++index) {
			EXPECT_NEAR(mesh.uvs[0][index].y, -mesh.positions[index].y * 100, 1e-3f);
		}
	}

	TEST(rough_model, walls_take_their_texture_from_the_plan) {
		// a window, a door and a box lower than the walls, with the face
		// above it, its top, the sides of the holes, a sill and the heads
		auto walls = square_room();
		walls[0] = with_opening(walls[0], 50, 80, 120, 90);
		walls[1] = with_opening(walls[1], 40, 90, 210);
		walls.push_back(at("box", 80, 20, 0, 40, 120));
		auto const model = model_of(std::move(walls));
		ASSERT_FALSE(model.meshes.empty());
		expect_tiles_from(model.meshes.front(), [](glm::vec2 const&) { return glm::vec2{}; });
	}

	namespace {
		material painted(std::string name,
		                 color shade = {.r = 0x80, .g = 0x80, .b = 0x80},
		                 double alpha = 1.0,
		                 double roughness = 1.0,
		                 double metallic = 0.0) {
			return {
			    .name = std::move(name),
			    .look = paint{.color = shade, .alpha = alpha, .roughness = roughness, .metallic = metallic},
			};
		}

		// a room taking one paint of its own name for every kind of face
		room painted_room(std::string name, std::vector<std::string> touches) {
			return {
			    .name = name,
			    .touches = std::move(touches),
			    .materials = {.floor = name, .walls = name, .ceiling = name},
			};
		}

		// walls 20 cm wide and 250 cm tall, unless they say otherwise; a
		// material named after its room is a paint, unless the library has
		// it
		// a picture of one white texel for a path to a PNG file, which
		// need not be there, and nothing for any other path
		std::optional<pyxel::gfx::loaded_model::image> fake_picture(std::filesystem::path const& path) {
			if (path.extension() != ".png") return std::nullopt;
			return pyxel::gfx::loaded_model::image{
			    .name = path.filename().string(), .width = 1, .height = 1, .pixels = {255, 255, 255, 255}};
		}

		pyxel::gfx::loaded_model finished_of(std::vector<wall> walls,
		                                     std::vector<room> rooms,
		                                     std::vector<material> materials = {},
		                                     face_materials defaults = {},
		                                     pyxel::io::file_list* files = nullptr,
		                                     std::optional<strip> plinth = {},
		                                     std::optional<strip> molding = {}) {
			material_library library{};
			for (auto& item : materials) {
				auto name = item.name;
				library.emplace(std::move(name), std::move(item));
			}
			for (auto const& item : rooms) {
				for (auto const& name : {item.materials.floor, item.materials.walls, item.materials.ceiling}) {
					if (name && *name == item.name && !library.contains(*name)) library.emplace(*name, painted(*name));
				}
			}

			blueprint bp{};
			bp.settings.defaults.wall_width = as_cm(20);
			bp.settings.defaults.wall_height = as_cm(250);
			bp.settings.defaults.materials = std::move(defaults);
			bp.settings.defaults.plinth = std::move(plinth);
			bp.settings.defaults.molding = std::move(molding);
			bp.floor_plan.walls = std::move(walls);
			bp.floor_plan.rooms = std::move(rooms);
			bp.floor_plan.materials = std::make_shared<material_library const>(std::move(library));
			pyxel::io::file_list ignored{};
			return finished_model(bp, lay_out(bp), files ? *files : ignored, fake_picture);
		}

		// the mesh of the material of the given name, if there is one
		pyxel::gfx::loaded_model::mesh const* mesh_named(pyxel::gfx::loaded_model const& model, std::string_view name) {
			for (auto const& mesh : model.meshes) {
				if (model.materials[mesh.material].name == name) return &mesh;
			}
			return nullptr;
		}

		// the halves of the halved room
		std::vector<room> halves() {
			return {painted_room("west", {"knife", "west"}), painted_room("east", {"knife", "east"})};
		}

		// the square room, cut in two by a wall from north to south, 20 cm
		// wide, from 90 to 110; its left side is the east one
		std::vector<wall> divided_room(std::optional<wall_side> door_side) {
			auto walls = square_room();
			// 80 by 200, 50 from the north wall
			auto middle = with_opening(at("middle", 100, 10, 90, 180), 50, 80, 200);
			if (door_side) {
				middle.openings.front().model = "door";
				middle.openings.front().side = *door_side;
			}
			walls.push_back(std::move(middle));
			return walls;
		}

		// the rooms on both sides of the middle wall
		std::vector<room> sides() {
			return {painted_room("west", {"middle", "west"}), painted_room("east", {"middle", "east"})};
		}

		// the floor of each room is 80 by 180, the floor of the door 80 by
		// 20, and so is its head
		constexpr float room_floor = 1.44f;
		constexpr float door_floor = 0.16f;

		// the area of every face of the material
		float area_named(pyxel::gfx::loaded_model const& model, std::string_view name, glm::vec3 const& normal) {
			auto const* mesh = mesh_named(model, name);
			return mesh ? area_facing(*mesh, normal) : 0.0f;
		}
	}  // namespace

	TEST(finished_model, paint_gives_its_color_alpha_roughness_and_metallic) {
		auto const model = finished_of(square_room(), {painted_room("room", {"north"})},
		                               {painted("room", {.r = 0x00, .g = 0xaf, .b = 0xff}, 0.5, 0.25, 0.75)});
		ASSERT_EQ(model.materials.size(), 3u + 1u + 1u);
		EXPECT_EQ(model.materials[0].name, "walls");
		EXPECT_EQ(model.materials[3].name, "unassigned");
		EXPECT_EQ(model.materials[3].base_color, (glm::vec4{1.0f, 0.0f, 1.0f, 1.0f}));

		// linear, from sRGB
		auto const& room = model.materials[4];
		EXPECT_EQ(room.name, "room");
		EXPECT_NEAR(room.base_color.r, 0.0f, near);
		EXPECT_NEAR(room.base_color.g, 0.4287f, near);
		EXPECT_NEAR(room.base_color.b, 1.0f, near);
		EXPECT_NEAR(room.base_color.a, 0.5f, near);
		EXPECT_EQ(room.alpha, pyxel::gfx::loaded_model::alpha_mode::blend);
		EXPECT_NEAR(room.roughness, 0.25f, near);
		EXPECT_NEAR(room.metallic, 0.75f, near);
	}

	TEST(finished_model, opaque_paint_is_opaque) {
		auto const model = finished_of(square_room(), {painted_room("room", {"north"})});
		auto const* room = mesh_named(model, "room");
		ASSERT_NE(room, nullptr);
		EXPECT_EQ(model.materials[room->material].alpha, pyxel::gfx::loaded_model::alpha_mode::opaque);
	}

	namespace {
		material tiled(std::string name, std::filesystem::path picture) {
			return {
			    .name = std::move(name),
			    .look =
			        tiles{
			            .size = {.width = 60_cm, .height = 30_cm},
			            .base = {.path = std::move(picture)},
			            .roughness = 0.25,
			            .metallic = 0.5,
			            .offset_x = 15_cm,
			            .grout = grout{.width = 0.25_cm, .color = {.r = 0xFF, .g = 0, .b = 0}},
			        },
			};
		}
	}  // namespace

	TEST(finished_model, tiles_lay_the_picture_of_a_tile) {
		auto const model = finished_of(square_room(), {painted_room("room", {"north"})}, {tiled("room", "tile.png")});
		auto const* room = mesh_named(model, "room");
		ASSERT_NE(room, nullptr);
		auto const& look = model.materials[room->material];
		EXPECT_EQ(look.base_color, glm::vec4{1.0f});
		EXPECT_FLOAT_EQ(look.roughness, 0.25f);
		EXPECT_FLOAT_EQ(look.metallic, 0.5f);
		EXPECT_EQ(look.tiles, (pyxel::gfx::loaded_model::tiling{
		                          .size = {60.0f, 30.0f},
		                          .offset = {15.0f, 0.0f},
		                          .grout_width = 0.25f,
		                          .grout_color = {1.0f, 0.0f, 0.0f},
		                          .grout_depth = 0.2f,
		                      }));
		// no bump map, no relief
		EXPECT_FALSE(look.normal_texture);

		// one tile, which the shader repeats, so nothing past its edges
		ASSERT_TRUE(look.base_color_texture);
		ASSERT_LT(look.base_color_texture->image, model.images.size());
		EXPECT_EQ(model.images[look.base_color_texture->image].name, "tile.png");
		EXPECT_EQ(look.base_color_texture->sampling.wrap_u, pyxel::gfx::loaded_model::wrap::clamp_to_edge);
		EXPECT_EQ(look.base_color_texture->sampling.wrap_v, pyxel::gfx::loaded_model::wrap::clamp_to_edge);
	}

	TEST(finished_model, tiles_without_their_picture_stand_out_in_magenta) {
		auto const model =
		    finished_of(square_room(), {painted_room("room", {"north"})}, {tiled("room", "missing.jpg")});
		auto const* room = mesh_named(model, "room");
		ASSERT_NE(room, nullptr);
		auto const& look = model.materials[room->material];
		EXPECT_EQ(look.base_color, (glm::vec4{1.0f, 0.0f, 1.0f, 1.0f}));
		EXPECT_FALSE(look.base_color_texture);
		// the grid and the grout still show
		EXPECT_TRUE(look.tiles);
	}

	TEST(finished_model, each_picture_is_listed_and_read_once) {
		pyxel::io::file_list files{};
		auto const model = finished_of(
		    square_room(),
		    {{
		        .name = "room",
		        .touches = {"north"},
		        .materials = {.floor = "floor", .walls = "walls", .ceiling = "ceiling"},
		    }},
		    {tiled("floor", "tile.png"), tiled("walls", "tile.png"), tiled("ceiling", "missing.jpg")}, {}, &files);
		EXPECT_EQ(model.images.size(), 1u);
		std::vector<std::filesystem::path> listed{};
		for (auto const& file : files.peek()) {
			listed.push_back(file.path);
		}
		EXPECT_EQ(listed, (std::vector<std::filesystem::path>{"tile.png", "missing.jpg"}));
	}

	namespace {
		material bumpy(std::string name, std::filesystem::path bump_map, length max_depth) {
			auto result = tiled(std::move(name), "tile.png");
			auto& look = std::get<tiles>(result.look);
			look.bump_map = resource{.path = std::move(bump_map)};
			look.max_depth = max_depth;
			return result;
		}
	}  // namespace

	TEST(finished_model, bump_map_gives_the_normals_of_a_tile) {
		auto const model =
		    finished_of(square_room(), {painted_room("room", {"north"})}, {bumpy("room", "bumps.png", 0.05_cm)});
		auto const* room = mesh_named(model, "room");
		ASSERT_NE(room, nullptr);
		auto const& look = model.materials[room->material];
		ASSERT_TRUE(look.normal_texture);
		EXPECT_FLOAT_EQ(look.normal_scale, 1.0f);
		ASSERT_LT(look.normal_texture->image, model.images.size());
		auto const& normals = model.images[look.normal_texture->image];
		EXPECT_EQ(normals.name, "bumps.png#normals");
		// the one white texel is flat
		EXPECT_EQ(normals.pixels, (std::vector<std::uint8_t>{128, 128, 255, 255}));
		EXPECT_EQ(look.normal_texture->sampling.wrap_u, pyxel::gfx::loaded_model::wrap::clamp_to_edge);
		EXPECT_EQ(look.normal_texture->sampling.wrap_v, pyxel::gfx::loaded_model::wrap::clamp_to_edge);
	}

	TEST(finished_model, bump_map_which_cannot_be_read_leaves_the_tiles_flat) {
		pyxel::io::file_list files{};
		auto const model = finished_of(square_room(), {painted_room("room", {"north"})},
		                               {bumpy("room", "bumps.jpg", 0.05_cm)}, {}, &files);
		auto const* room = mesh_named(model, "room");
		ASSERT_NE(room, nullptr);
		auto const& look = model.materials[room->material];
		EXPECT_FALSE(look.normal_texture);
		EXPECT_TRUE(look.base_color_texture);
		std::vector<std::filesystem::path> listed{};
		for (auto const& file : files.peek()) {
			listed.push_back(file.path);
		}
		EXPECT_EQ(listed, (std::vector<std::filesystem::path>{"tile.png", "bumps.jpg"}));
	}

	TEST(finished_model, normals_are_made_once_for_each_depth) {
		auto const model = finished_of(
		    square_room(),
		    {{
		        .name = "room",
		        .touches = {"north"},
		        .materials = {.floor = "a", .walls = "b", .ceiling = "c"},
		    }},
		    {bumpy("a", "bumps.png", 0.05_cm), bumpy("b", "bumps.png", 0.05_cm), bumpy("c", "bumps.png", 0.1_cm)});
		// the picture of the tile, and the normals of the two depths
		ASSERT_EQ(model.images.size(), 3u);
		auto const normals_of = [&](std::string_view name) {
			auto const* mesh = mesh_named(model, name);
			if (!mesh) return std::optional<size_t>{};
			auto const& texture = model.materials[mesh->material].normal_texture;
			return texture ? std::optional{texture->image} : std::nullopt;
		};
		EXPECT_TRUE(normals_of("a"));
		EXPECT_EQ(normals_of("a"), normals_of("b"));
		EXPECT_TRUE(normals_of("c"));
		EXPECT_NE(normals_of("a"), normals_of("c"));
	}

	TEST(finished_model, each_kind_of_face_takes_its_material) {
		auto const model = finished_of(square_room(),
		                               {{
		                                   .name = "room",
		                                   .touches = {"north"},
		                                   .materials = {.floor = "oak", .walls = "plaster", .ceiling = "white"},
		                               }},
		                               {painted("oak"), painted("plaster"), painted("white")});
		expect_windings_follow_normals(model);
		EXPECT_EQ(mesh_named(model, "unassigned"), nullptr);
		EXPECT_EQ(mesh_of(model, 2), nullptr);

		// 180 by 180 inside, 250 tall
		for (auto const& normal : {to_x, from_x, to_z, from_z}) {
			EXPECT_NEAR(area_named(model, "plaster", normal), 4.5f, near);
		}
		EXPECT_NEAR(area_named(model, "plaster", up) + area_named(model, "plaster", down), 0.0f, near);
		EXPECT_NEAR(area_named(model, "oak", up), 3.24f, near);
		EXPECT_NEAR(area_named(model, "white", down), 3.24f, near);

		// the outside, in the material of the walls of the rough model
		for (auto const& normal : {to_x, from_x, to_z, from_z}) {
			EXPECT_NEAR(area_facing(*mesh_of(model, 0), normal), 5.5f, near);
		}
	}

	TEST(finished_model, room_falls_back_on_the_defaults) {
		auto const model =
		    finished_of(square_room(), {{.name = "room", .touches = {"north"}, .materials = {.floor = "oak"}}},
		                {painted("oak"), painted("plaster"), painted("white"), painted("parquet")},
		                {.floor = "parquet", .walls = "plaster", .ceiling = "white"});
		EXPECT_NEAR(area_named(model, "oak", up), 3.24f, near);
		EXPECT_EQ(mesh_named(model, "parquet"), nullptr);
		EXPECT_NEAR(area_named(model, "plaster", to_x), 4.5f, near);
		EXPECT_NEAR(area_named(model, "white", down), 3.24f, near);
	}

	TEST(finished_model, area_selected_by_no_room_takes_the_defaults) {
		auto const model = finished_of(halved_room(), {painted_room("west", {"knife", "west"})},
		                               {painted("plaster"), painted("parquet"), painted("white")},
		                               {.floor = "parquet", .walls = "plaster", .ceiling = "white"});
		EXPECT_NEAR(area_named(model, "west", up), 1.62f, near);
		EXPECT_NEAR(area_named(model, "parquet", up), 1.62f, near);
		EXPECT_NEAR(area_named(model, "white", down), 1.62f, near);
		EXPECT_NEAR(area_named(model, "west", to_x) + area_named(model, "plaster", to_x), 4.5f, near);
	}

	TEST(finished_model, missing_material_stands_out) {
		// the walls name a material the project lacks, and nothing names
		// a ceiling
		auto const model = finished_of(
		    square_room(), {{.name = "room", .touches = {"north"}, .materials = {.floor = "oak", .walls = "nowhere"}}},
		    {painted("oak")});
		EXPECT_EQ(mesh_named(model, "nowhere"), nullptr);
		EXPECT_NEAR(area_named(model, "unassigned", to_x), 4.5f, near);
		EXPECT_NEAR(area_named(model, "unassigned", down), 3.24f, near);
		EXPECT_NEAR(area_named(model, "oak", up), 3.24f, near);
	}

	TEST(finished_model, face_override_covers_every_face_of_its_wall_in_the_room) {
		// a window, 40 by 100, 90 above the floor, in the north wall
		auto walls = square_room();
		walls[0] = with_opening(walls[0], 30, 40, 100, 90);
		auto selected = painted_room("room", {"north"});
		selected.faces["north"] = {.material = "tiles"};
		auto const model = finished_of(std::move(walls), {std::move(selected)}, {painted("tiles")});

		// the inside of the north wall, with the hole, its sides, its sill
		// and its head; the outside stays out of the room
		auto const* tiled = mesh_named(model, "tiles");
		ASSERT_NE(tiled, nullptr);
		EXPECT_NEAR(area_facing(*tiled, to_z), 4.5f - 0.4f, near);
		EXPECT_NEAR(area_facing(*tiled, to_x), 0.2f, near);
		EXPECT_NEAR(area_facing(*tiled, from_x), 0.2f, near);
		EXPECT_NEAR(area_of(*tiled, 0.9f, up), 0.08f, near);
		EXPECT_NEAR(area_of(*tiled, 1.9f, down), 0.08f, near);
		EXPECT_NEAR(area_facing(*tiled, from_z), 0.0f, near);

		// the other walls, the floor and the ceiling keep the room's
		EXPECT_NEAR(area_named(model, "room", to_x), 4.5f, near);
		EXPECT_NEAR(area_named(model, "room", up), 3.24f, near);
		EXPECT_NEAR(area_named(model, "room", down), 3.24f, near);
	}

	TEST(finished_model, face_override_covers_the_top_of_a_lower_wall) {
		// the frame, 40 cm long and 120 cm tall, against the north wall
		auto walls = square_room();
		walls.push_back(at("frame", 80, 20, 0, 40, 120));
		auto selected = painted_room("room", {"north"});
		selected.faces["frame"] = {.material = "tiles"};
		auto const model = finished_of(std::move(walls), {std::move(selected)}, {painted("tiles")});

		auto const* tiled = mesh_named(model, "tiles");
		ASSERT_NE(tiled, nullptr);
		EXPECT_NEAR(area_of(*tiled, 1.2f, up), 0.08f, near);
		EXPECT_NEAR(area_facing(*tiled, to_z), 0.48f, near);
	}

	TEST(finished_model, each_area_has_its_own_materials) {
		auto const model = finished_of(halved_room(), halves());
		expect_windings_follow_normals(model);

		// the plugs stay; everything else goes to the outside and to the two
		// areas
		EXPECT_EQ(mesh_of(model, 2), nullptr);
		EXPECT_EQ(mesh_named(model, "unassigned"), nullptr);
		ASSERT_NE(mesh_of(model, 1), nullptr);
		auto const* outside = mesh_of(model, 0);
		auto const* west = mesh_named(model, "west");
		auto const* east = mesh_named(model, "east");
		ASSERT_NE(outside, nullptr);
		ASSERT_NE(west, nullptr);
		ASSERT_NE(east, nullptr);
		EXPECT_EQ(model.meshes.size(), 4u);

		// 220 cm along the outside of every wall, with no floor and no
		// ceiling
		for (auto const& normal : {to_x, from_x, to_z, from_z}) {
			EXPECT_NEAR(area_facing(*outside, normal), 5.5f, near);
		}
		EXPECT_NEAR(area_facing(*outside, up) + area_facing(*outside, down), 0.0f, near);

		// each area has its own half of the north and the south walls, one
		// of the east and the west walls, and its half of the floor and of
		// the ceiling, 90 by 180
		for (auto const* half : {west, east}) {
			EXPECT_NEAR(area_facing(*half, to_z), 2.25f, near);
			EXPECT_NEAR(area_facing(*half, from_z), 2.25f, near);
			EXPECT_NEAR(area_of(*half, 0.0f, up), 1.62f, near);
			EXPECT_NEAR(area_of(*half, 2.5f, down), 1.62f, near);
		}
		EXPECT_NEAR(area_facing(*west, to_x), 4.5f, near);
		EXPECT_NEAR(area_facing(*east, from_x), 4.5f, near);
	}

	TEST(finished_model, keeps_the_surfaces_of_the_rough_model) {
		auto walls = halved_room();
		// 40 by 100, 90 above the floor, in the west half; the frame, 40 cm
		// long and 120 cm tall, against the north wall in the east half
		walls[0] = with_opening(walls[0], 30, 40, 100, 90);
		walls.push_back(at("frame", 130, 20, 0, 40, 120));
		auto const rough = model_of(walls);
		auto const finished = finished_of(walls, halves());
		expect_windings_follow_normals(finished);

		// the same surfaces, only split between more meshes
		for (auto const& normal : {to_x, from_x, to_z, from_z, up, down}) {
			EXPECT_NEAR(area_facing(finished, normal), area_facing(rough, normal), near);
		}
		EXPECT_EQ(mesh_of(finished, 2), nullptr);
		EXPECT_EQ(mesh_named(finished, "unassigned"), nullptr);

		// the hole goes through both faces of the north wall, and all of it
		// belongs to the room, not to the outside
		auto const* outside = mesh_of(finished, 0);
		ASSERT_NE(outside, nullptr);
		EXPECT_NEAR(area_facing(*outside, from_z), 5.5f - 0.4f, near);
		EXPECT_NEAR(area_facing(*outside, to_x) + area_facing(*outside, from_x), 2 * 5.5f, near);
		EXPECT_NEAR(area_facing(*outside, up) + area_facing(*outside, down), 0.0f, near);
	}

	TEST(finished_model, door_without_a_model_is_split_in_halves) {
		auto const model = finished_of(divided_room(std::nullopt), sides());
		expect_windings_follow_normals(model);
		auto const* west = mesh_named(model, "west");
		auto const* east = mesh_named(model, "east");
		ASSERT_NE(west, nullptr);
		ASSERT_NE(east, nullptr);

		for (auto const* room : {west, east}) {
			EXPECT_NEAR(area_of(*room, 0.0f, up), room_floor + door_floor / 2, near);
			EXPECT_NEAR(area_of(*room, 2.0f, down), door_floor / 2, near);
			// the sides of the door, 20 by 200, looking south and north
			EXPECT_NEAR(area_facing(*room, to_z) + area_facing(*room, from_z), 2 * 2.0f + 0.4f, near);
		}
	}

	TEST(finished_model, door_with_a_model_goes_to_the_room_across_its_side) {
		for (auto const [side, name] : {std::pair{wall_side::right, "right"}, std::pair{wall_side::left, "left"}}) {
			SCOPED_TRACE(name);
			auto const model = finished_of(divided_room(side), sides());
			expect_windings_follow_normals(model);
			auto const* west = mesh_named(model, "west");
			auto const* east = mesh_named(model, "east");
			ASSERT_NE(west, nullptr);
			ASSERT_NE(east, nullptr);

			// set into the right side, the door opens into the room on the
			// left of the wall, the east one
			auto const* owner = side == wall_side::right ? east : west;
			auto const* other = side == wall_side::right ? west : east;
			EXPECT_NEAR(area_of(*owner, 0.0f, up), room_floor + door_floor, near);
			EXPECT_NEAR(area_of(*owner, 2.0f, down), door_floor, near);
			EXPECT_NEAR(area_facing(*owner, to_z) + area_facing(*owner, from_z), 2 * 2.0f + 2 * 0.4f, near);
			EXPECT_NEAR(area_of(*other, 0.0f, up), room_floor, near);
			EXPECT_NEAR(area_of(*other, 2.0f, down), 0.0f, near);
			EXPECT_NEAR(area_facing(*other, to_z) + area_facing(*other, from_z), 2 * 2.0f, near);
		}
	}

	TEST(finished_model, sides_of_a_wall_from_another_wall_are_its_own) {
		// the north wall runs to the west, so the room lies on its left;
		// the middle wall starts from that side, to the south, so its start
		// is cut along the face of the north wall, looking the other way.
		// Its left side is still the east one, looking along it.
		for (auto const [side, name] : {std::pair{wall_side::right, "right"}, std::pair{wall_side::left, "left"}}) {
			SCOPED_TRACE(name);
			auto walls = square_room();
			walls[0] = at("north", 210, 0, 180, 220);
			auto middle = with_opening(at("middle", 0, 0, 90, 190), 50, 80, 200);
			middle.origin = wall_reference{.from = "north", .side = wall_side::left, .offset = as_cm(90)};
			middle.openings.front().model = "door";
			middle.openings.front().side = side;
			walls.push_back(std::move(middle));

			auto const model = finished_of(std::move(walls), sides());
			auto const* west = mesh_named(model, "west");
			auto const* east = mesh_named(model, "east");
			ASSERT_NE(west, nullptr);
			ASSERT_NE(east, nullptr);

			auto const* owner = side == wall_side::right ? east : west;
			auto const* other = side == wall_side::right ? west : east;
			EXPECT_NEAR(area_of(*owner, 2.0f, down), door_floor, near);
			EXPECT_NEAR(area_of(*other, 2.0f, down), 0.0f, near);
		}
	}

	TEST(finished_model, door_in_an_outer_wall_belongs_to_the_room) {
		// 40 by 200, in the west half of the north wall, whose left side is
		// the outside; the side of the model does not matter
		for (auto const [side, name] : {std::pair{wall_side::right, "right"}, std::pair{wall_side::left, "left"}}) {
			SCOPED_TRACE(name);
			auto walls = halved_room();
			walls[0] = with_opening(walls[0], 30, 40, 200);
			walls[0].openings.front().model = "exit door";
			walls[0].openings.front().side = side;
			auto const model = finished_of(std::move(walls), halves());

			// the head, 40 by 20
			EXPECT_NEAR(area_of(*mesh_of(model, 0), 2.0f, down), 0.0f, near);
			EXPECT_NEAR(area_of(*mesh_named(model, "west"), 2.0f, down), 0.08f, near);
		}
	}

	TEST(finished_model, walls_above_the_ends_of_a_lower_wall_are_split_along_its_line) {
		// a half-wall, 100 cm tall, between the two rooms, from the north
		// wall to the south one; above it, both show 20 cm more of their
		// faces, each a chain of its own
		auto walls = square_room();
		walls.push_back(at("middle", 100, 10, 90, 180, 100));
		auto const model = finished_of(std::move(walls), sides());
		expect_windings_follow_normals(model);
		EXPECT_EQ(mesh_named(model, "unassigned"), nullptr);

		// 80 cm of the north and the south walls, with 10 by 150 above the
		// half-wall
		for (auto const name : {"west", "east"}) {
			EXPECT_NEAR(area_named(model, name, to_z), 2.0f + 0.15f, near);
			EXPECT_NEAR(area_named(model, name, from_z), 2.0f + 0.15f, near);
		}
		// nothing of the inside goes to the outside
		auto const* outside = mesh_of(model, 0);
		ASSERT_NE(outside, nullptr);
		EXPECT_NEAR(area_facing(*outside, to_z), 5.5f, near);
		EXPECT_NEAR(area_facing(*outside, from_z), 5.5f, near);
	}

	TEST(finished_model, end_of_a_wall_above_a_lower_wall_is_split_along_its_line) {
		// the half-wall from north to south, 100 cm tall; a full wall
		// from the east wall cuts the east room in two and ends on the line
		// of the half-wall, so its end, 20 by 150, shows above it, looking
		// west, over the half of the half-wall next to the west room
		auto walls = square_room();
		walls.push_back(at("middle", 100, 10, 90, 180, 100));
		walls.push_back(at("cross", 190, 100, 180, 90));
		auto const model = finished_of(std::move(walls), {
		                                                     painted_room("west", {"middle", "west"}),
		                                                     painted_room("north-east", {"cross", "north"}),
		                                                     painted_room("south-east", {"cross", "south"}),
		                                                 });
		expect_windings_follow_normals(model);
		EXPECT_EQ(mesh_named(model, "unassigned"), nullptr);

		// the end goes to the rooms north and south of the full wall
		auto const end_of = [&](std::string_view name) {
			auto area = 0.0f;
			auto const* mesh = mesh_named(model, name);
			if (!mesh) return area;
			for (size_t index = 0; index + 2 < mesh->indices.size(); index += 3) {
				auto const& a = mesh->positions[mesh->indices[index]];
				auto const& b = mesh->positions[mesh->indices[index + 1]];
				auto const& c = mesh->positions[mesh->indices[index + 2]];
				auto const at_end = [](glm::vec3 const& v) { return std::abs(v.x - 1.0f) < near && v.y > 1.0f - near; };
				if (!at_end(a) || !at_end(b) || !at_end(c)) continue;
				auto const cross = glm::cross(b - a, c - a);
				if (glm::dot(cross, from_x) > 0.0f) area += glm::length(cross) / 2;
			}
			return area;
		};
		EXPECT_NEAR(end_of("north-east"), 0.15f, near);
		EXPECT_NEAR(end_of("south-east"), 0.15f, near);
		EXPECT_NEAR(end_of("west"), 0.0f, near);
	}

	TEST(finished_model, top_of_a_lower_wall_is_split_along_its_line) {
		// a half-wall, 100 cm tall, between the two rooms
		auto walls = square_room();
		walls.push_back(at("middle", 100, 10, 90, 180, 100));
		auto const model = finished_of(std::move(walls), sides());
		expect_windings_follow_normals(model);

		// 10 by 180 of the top each, and of the ceiling above it, which
		// spans both rooms
		for (auto const name : {"west", "east"}) {
			auto const* room = mesh_named(model, name);
			ASSERT_NE(room, nullptr);
			EXPECT_NEAR(area_of(*room, 1.0f, up), 0.18f, near);
			EXPECT_NEAR(area_of(*room, 2.5f, down), 1.44f + 0.18f, near);
		}
	}

	TEST(finished_model, texture_follows_the_tangents) {
		// split faces, a hidden strip above a lower wall, and the sides of
		// a door between the rooms
		auto walls = square_room();
		walls.push_back(with_opening(at("middle", 100, 10, 90, 180, 100), 40, 80, 90));
		walls[0] = with_opening(walls[0], 50, 80, 120, 90);
		expect_texture_follows_tangents(finished_of(std::move(walls), sides()));
		expect_texture_follows_tangents(finished_of(divided_room(wall_side::left), sides()));
	}

	namespace {
		// the rooms on both sides of the wall `between`, with walls of their
		// own and the given floors and ceilings
		std::vector<room> tiled_rooms(std::string const& between,
		                              std::string west_floor,
		                              std::string east_floor,
		                              std::string ceiling = "plaster") {
			return {
			    {.name = "west",
			     .touches = {between, "west"},
			     .materials = {.floor = std::move(west_floor), .walls = "west walls", .ceiling = ceiling}},
			    {.name = "east",
			     .touches = {between, "east"},
			     .materials = {.floor = std::move(east_floor), .walls = "east walls", .ceiling = ceiling}},
			};
		}

		std::vector<material> tiled_materials() {
			return {painted("west walls"), painted("east walls"), painted("west tiles"),
			        painted("east tiles"), painted("tiles"),      painted("plaster")};
		}

		// the inside of the square room is from 10 to 190 cm both ways
		constexpr glm::vec2 west_corner{10.0f, 10.0f};

		// the origin of the room the center lies in, on either side of the
		// line x = 100 cm, with the east room starting at `east_corner`
		auto by_side(glm::vec2 east_corner) {
			return [=](glm::vec2 const& center) { return center.x < 100.0f ? west_corner : east_corner; };
		}

		auto always(glm::vec2 corner) {
			return [=](glm::vec2 const&) { return corner; };
		}
	}  // namespace

	TEST(finished_model, walls_tile_from_the_corner_of_their_room) {
		// the sides and the head of the door, too, split between the rooms
		auto const model =
		    finished_of(divided_room(std::nullopt), tiled_rooms("middle", "tiles", "tiles"), tiled_materials());
		auto const* west = mesh_named(model, "west walls");
		auto const* east = mesh_named(model, "east walls");
		ASSERT_TRUE(west);
		ASSERT_TRUE(east);
		expect_tiles_from(*west, always(west_corner));
		expect_tiles_from(*east, always({110.0f, 10.0f}));
	}

	TEST(finished_model, floor_through_a_door_tiles_from_one_corner) {
		auto const model =
		    finished_of(divided_room(std::nullopt), tiled_rooms("middle", "tiles", "tiles"), tiled_materials());
		auto const* floor = mesh_named(model, "tiles");
		auto const* ceiling = mesh_named(model, "plaster");
		ASSERT_TRUE(floor);
		ASSERT_TRUE(ceiling);
		expect_tiles_from(*floor, always(west_corner));
		// the door does not reach the ceiling
		expect_tiles_from(*ceiling, by_side({110.0f, 10.0f}));
	}

	TEST(finished_model, invisible_wall_joins_the_floors_and_the_ceilings) {
		auto const model = finished_of(halved_room(), tiled_rooms("knife", "tiles", "tiles"), tiled_materials());
		auto const* floor = mesh_named(model, "tiles");
		auto const* ceiling = mesh_named(model, "plaster");
		ASSERT_TRUE(floor);
		ASSERT_TRUE(ceiling);
		expect_tiles_from(*floor, always(west_corner));
		expect_tiles_from(*ceiling, always(west_corner));
	}

	TEST(finished_model, floor_keeps_its_own_corner_in_other_tiles_or_behind_a_wall) {
		auto const other = finished_of(divided_room(std::nullopt), tiled_rooms("middle", "west tiles", "east tiles"),
		                               tiled_materials());
		auto const* west = mesh_named(other, "west tiles");
		auto const* east = mesh_named(other, "east tiles");
		ASSERT_TRUE(west);
		ASSERT_TRUE(east);
		expect_tiles_from(*west, always(west_corner));
		expect_tiles_from(*east, always({110.0f, 10.0f}));

		auto walls = square_room();
		walls.push_back(at("middle", 100, 10, 90, 180));
		auto const closed = finished_of(std::move(walls), tiled_rooms("middle", "tiles", "tiles"), tiled_materials());
		auto const* floor = mesh_named(closed, "tiles");
		ASSERT_TRUE(floor);
		expect_tiles_from(*floor, by_side({110.0f, 10.0f}));
	}

	TEST(finished_model, crossing_of_lower_walls_goes_to_the_nearest_room) {
		// two walls 120 cm tall crossing in the middle of the room; no face
		// of theirs runs along the square, where they cross, so the parts
		// of the ceiling and of the tops over it are in no room
		auto walls = square_room();
		walls.push_back(at("north-south", 100, 40, 90, 120, 120));
		walls.push_back(at("west-east", 40, 100, 0, 120, 120));
		auto const model = finished_of(std::move(walls), {painted_room("room", {"north"})});
		expect_windings_follow_normals(model);
		auto const* room = mesh_named(model, "room");
		ASSERT_NE(room, nullptr);
		EXPECT_NEAR(area_of(*room, 2.5f, down), 3.24f, near);
		// the floor, without the 120 by 20 walls, crossing on 20 by 20
		EXPECT_NEAR(area_of(*room, 0.0f, up), 3.24f - 0.44f, near);
		EXPECT_GT(area_of(*room, 1.2f, up), 0.0f);
		EXPECT_NEAR(area_of(model.meshes.front(), 2.5f, down) + area_of(model.meshes.front(), 1.2f, up), 0.0f, near);
	}

	TEST(finished_model, door_walled_up_on_one_side_goes_to_the_other_room) {
		auto walls = divided_room(std::nullopt);
		// 40 by 120, against the east side of the middle wall, over the whole
		// door, so no face of the east room runs along it
		auto buttress = at("buttress", 110, 100, 0, 40);
		buttress.width = as_cm(120);
		walls.push_back(std::move(buttress));
		auto const model = finished_of(std::move(walls), sides());
		expect_windings_follow_normals(model);
		auto const* west = mesh_named(model, "west");
		auto const* east = mesh_named(model, "east");
		ASSERT_NE(west, nullptr);
		ASSERT_NE(east, nullptr);

		EXPECT_NEAR(area_of(*west, 0.0f, up), room_floor + door_floor, near);
		EXPECT_NEAR(area_of(*west, 2.0f, down), door_floor, near);
		EXPECT_NEAR(area_of(*east, 2.0f, down), 0.0f, near);
	}

	namespace {
		// a plain strip, `depth` deep and `height` tall, in centimeters
		strip plain_strip(double depth, double height, std::optional<std::string> material = "oak") {
			return {.profile = {{.depth = as_cm(depth), .height = as_cm(0)},
			                    {.depth = as_cm(depth), .height = as_cm(height)},
			                    {.depth = as_cm(0), .height = as_cm(height)}},
			        .material = std::move(material)};
		}

		strip_override own(strip item) { return {.use = strip_override::mode::own, .own = std::move(item)}; }

		strip_override const none_set{.use = strip_override::mode::none};

		pyxel::gfx::loaded_model stripped_of(std::vector<wall> walls,
		                                     std::vector<room> rooms,
		                                     std::optional<strip> plinth,
		                                     std::optional<strip> molding = {}) {
			return finished_of(std::move(walls), std::move(rooms), {painted("oak"), painted("pine"), painted("red")},
			                   {}, nullptr, std::move(plinth), std::move(molding));
		}

		// the square room, with its north wall made of two walls overlapping
		// from x = 90 to 110, in the given order
		std::vector<wall> overlapping_north(bool west_part_first) {
			auto walls = square_room();
			auto west_part = at("north-a", -10, 0, 0, 120);
			auto east_part = at("north-b", 90, 0, 0, 120);
			walls[0] = west_part_first ? west_part : east_part;
			walls.insert(walls.begin() + 1, west_part_first ? east_part : west_part);
			return walls;
		}
	}  // namespace

	TEST(finished_model, plinth_runs_around_the_room_mitred) {
		auto const model = stripped_of(square_room(), {painted_room("room", {"north"})}, plain_strip(2, 10));
		auto const* oak = mesh_named(model, "oak");
		ASSERT_NE(oak, nullptr);
		// the fronts, 2 cm off the faces, so 176 cm long, meeting at the
		// corners with no caps
		for (auto const& normal : {to_x, from_x, to_z, from_z}) {
			EXPECT_NEAR(area_facing(*oak, normal), 1.76f * 0.1f, near);
		}
		EXPECT_NEAR(area_of(*oak, 0.1f, up), 1.8f * 1.8f - 1.76f * 1.76f, near);
		// the plinth comes after the faces
		EXPECT_EQ(model.materials.back().name, "oak");
	}

	TEST(finished_model, strip_without_a_material_stands_out) {
		auto const model =
		    stripped_of(square_room(), {painted_room("room", {"north"})}, plain_strip(2, 10, std::nullopt));
		EXPECT_EQ(mesh_named(model, "oak"), nullptr);
		EXPECT_NEAR(area_named(model, "unassigned", to_z), 1.76f * 0.1f, near);
	}

	TEST(finished_model, door_stops_the_plinth) {
		auto const model = stripped_of(divided_room(std::nullopt), sides(), plain_strip(2, 10));
		auto const* oak = mesh_named(model, "oak");
		ASSERT_NE(oak, nullptr);
		// the west room along the middle wall: 50 cm from the north wall to
		// the door, and 50 from the door to the south wall, less the mitres;
		// the east room, along its east wall
		EXPECT_NEAR(area_facing(*oak, from_x), 0.96f * 0.1f + 1.76f * 0.1f, near);
		// the north walls of both rooms, with a cap of the plinth of either
		// room at the door, 2 by 10 cm
		EXPECT_NEAR(area_facing(*oak, to_z), 2 * 0.76f * 0.1f + 2 * 0.002f, near);
	}

	TEST(finished_model, window_leaves_the_plinth_whole) {
		auto walls = square_room();
		walls[0] = with_opening(walls[0], 30, 40, 100, 90);
		auto const model = stripped_of(std::move(walls), {painted_room("room", {"north"})}, plain_strip(2, 10));
		auto const* oak = mesh_named(model, "oak");
		ASSERT_NE(oak, nullptr);
		EXPECT_NEAR(area_facing(*oak, to_z), 1.76f * 0.1f, near);
	}

	TEST(finished_model, room_without_a_plinth_has_none) {
		auto selected = painted_room("room", {"north"});
		selected.plinth = none_set;
		auto const model = stripped_of(square_room(), {std::move(selected)}, plain_strip(2, 10));
		EXPECT_EQ(mesh_named(model, "oak"), nullptr);
	}

	TEST(finished_model, face_override_gives_its_wall_a_strip_of_its_own) {
		auto selected = painted_room("room", {"north"});
		selected.plinth = none_set;
		selected.faces["north"] = {.plinth = own(plain_strip(2, 10))};
		auto const model = stripped_of(square_room(), {std::move(selected)}, std::nullopt);
		auto const* oak = mesh_named(model, "oak");
		ASSERT_NE(oak, nullptr);
		// the whole face, cut square at both corners, and capped
		EXPECT_NEAR(area_facing(*oak, to_z), 1.8f * 0.1f, near);
		EXPECT_NEAR(area_facing(*oak, to_x), 0.002f, near);
		EXPECT_NEAR(area_facing(*oak, from_x), 0.002f, near);
		EXPECT_NEAR(area_facing(*oak, from_z), 0.0f, near);
	}

	TEST(finished_model, face_override_takes_the_strip_away_from_its_wall) {
		auto selected = painted_room("room", {"north"});
		selected.faces["north"] = {.plinth = none_set};
		auto const model = stripped_of(square_room(), {std::move(selected)}, plain_strip(2, 10));
		auto const* oak = mesh_named(model, "oak");
		ASSERT_NE(oak, nullptr);
		// the run starts and ends at the north corners, where both caps
		// look south
		EXPECT_NEAR(area_facing(*oak, to_z), 0.0f, near);
		EXPECT_NEAR(area_facing(*oak, from_z), 1.76f * 0.1f + 2 * 0.002f, near);
	}

	TEST(finished_model, plinth_goes_around_a_lower_wall) {
		// the frame, 40 cm long and 120 cm tall, against the north wall
		auto walls = square_room();
		walls.push_back(at("frame", 80, 20, 0, 40, 120));
		auto const model = stripped_of(std::move(walls), {painted_room("room", {"north"})}, plain_strip(2, 10));
		auto const* oak = mesh_named(model, "oak");
		ASSERT_NE(oak, nullptr);
		// the north wall on both sides of the frame, 66 cm each, and the
		// front of the frame, 44 cm, around its corners
		EXPECT_NEAR(area_facing(*oak, to_z), (0.66f + 0.66f + 0.44f) * 0.1f, near);
		// the east wall, and the end of the frame, 20 cm, from the corner
		// in, to the corner out
		EXPECT_NEAR(area_facing(*oak, from_x), (1.76f + 0.2f) * 0.1f, near);
	}

	TEST(finished_model, molding_runs_under_the_ceiling_over_a_lower_wall) {
		auto walls = square_room();
		walls.push_back(at("frame", 80, 20, 0, 40, 120));
		auto const model =
		    stripped_of(std::move(walls), {painted_room("room", {"north"})}, std::nullopt, plain_strip(3, 5));
		auto const* oak = mesh_named(model, "oak");
		ASSERT_NE(oak, nullptr);
		// one ring, under the ceiling, past the frame
		EXPECT_NEAR(area_of(*oak, 2.45f, down), 1.8f * 1.8f - 1.74f * 1.74f, near);
		for (auto const& normal : {to_x, from_x, to_z, from_z}) {
			EXPECT_NEAR(area_facing(*oak, normal), 1.74f * 0.05f, near);
		}
		for (auto const& pos : oak->positions) {
			EXPECT_GE(pos.y, 2.45f - near);
		}
	}

	TEST(finished_model, overlapping_walls_take_the_face_of_the_first_one_and_the_strips_of_both) {
		auto const build = [](bool west_part_first) {
			auto selected = painted_room("room", {"west"});
			selected.plinth = none_set;
			selected.faces["north-a"] = {.plinth = own(plain_strip(2, 10))};
			selected.faces["north-b"] = {.material = "red"};
			return stripped_of(overlapping_north(west_part_first), {std::move(selected)}, std::nullopt);
		};

		// the face of the overlap comes from the first wall: the room's, for
		// north-a, and red, for north-b; the plinth of north-a runs along the
		// whole of its wall, as north-b has no strip to merge it with
		auto const west_first = build(true);
		EXPECT_NEAR(area_named(west_first, "oak", to_z), 1.0f * 0.1f, near);
		EXPECT_NEAR(area_named(west_first, "red", to_z), 0.8f * 2.5f, near);

		auto const east_first = build(false);
		EXPECT_NEAR(area_named(east_first, "oak", to_z), 1.0f * 0.1f, near);
		EXPECT_NEAR(area_named(east_first, "red", to_z), 1.0f * 2.5f, near);
	}

	TEST(finished_model, overlapping_strips_merge_into_one_solid) {
		auto selected = painted_room("room", {"west"});
		selected.plinth = none_set;
		selected.faces["north-a"] = {.plinth = own(plain_strip(2, 10, "oak"))};
		selected.faces["north-b"] = {.plinth = own(plain_strip(4, 6, "pine"))};
		auto const model = stripped_of(overlapping_north(true), {std::move(selected)}, std::nullopt);

		// from 10 to 90, north-a alone
		EXPECT_NEAR(area_named(model, "oak", to_z), 0.8f * 0.1f, near);
		// from 110 to 190, north-b alone, 6 cm tall; from 90 to 110, both,
		// in the material of the larger profile: 4 cm deep up to 6 cm, then
		// 2 cm deep up to 10 cm
		EXPECT_NEAR(area_named(model, "pine", to_z), 0.8f * 0.06f + 0.2f * 0.1f, near);
	}
}  // namespace plans::testing
