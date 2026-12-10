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

		std::optional<quad> find(std::vector<quad> const& quads, glm::vec3 const& low_A, glm::vec3 const& high_B) {
			for (auto const& item : quads) {
				if (same(item.low_A, low_A) && same(item.high_B, high_B)) return item;
			}
			return std::nullopt;
		}
	}  // namespace

	TEST(rough_model, lone_wall_is_a_box_without_a_lid) {
		auto const model = model_of({at("lone", 0, 0, 0, 100)});
		ASSERT_EQ(model.nodes.size(), 1u);
		ASSERT_EQ(model.meshes.size(), 1u);
		ASSERT_EQ(model.materials.size(), 1u);
		EXPECT_EQ(model.nodes.front().meshes, (std::vector<size_t>{0}));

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
	}

	TEST(rough_model, triangles_face_where_the_normals_look) {
		auto const model = model_of(square_room());
		ASSERT_EQ(model.meshes.size(), 1u);
		auto const& mesh = model.meshes.front();
		ASSERT_EQ(mesh.indices.size() % 3, 0u);
		for (size_t index = 0; index < mesh.indices.size(); index += 3) {
			auto const& a = mesh.positions[mesh.indices[index]];
			auto const& b = mesh.positions[mesh.indices[index + 1]];
			auto const& c = mesh.positions[mesh.indices[index + 2]];
			auto const winding = glm::normalize(glm::cross(b - a, c - a));
			EXPECT_TRUE(same(winding, mesh.normals[mesh.indices[index]])) << "triangle #" << index / 3;
		}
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

	TEST(rough_model, nothing_to_raise_gives_no_mesh) {
		auto const model = model_of({invisible("knife", 0, 0, 0, 100)});
		ASSERT_EQ(model.nodes.size(), 1u);
		EXPECT_TRUE(model.nodes.front().meshes.empty());
		EXPECT_TRUE(model.meshes.empty());
	}
}  // namespace plans::testing
