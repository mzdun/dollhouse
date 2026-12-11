// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gtest/gtest.h>
#include <cmath>
#include <numbers>
#include <optional>
#include <plans/blueprint.hpp>
#include <plans/wall_shapes.hpp>
#include <string>
#include <utility>
#include <vector>

namespace plans::testing {
	namespace {
		using namespace std::literals;

		constexpr double near = 1e-3;

		point_2d pt(double x, double y) { return {.x = as_cm(x), .y = as_cm(y)}; }

		wall at(std::string name, double x, double y, double degrees, double length, std::optional<double> width = {}) {
			wall result{
			    .name = std::move(name), .origin = pt(x, y), .direction = as_deg(degrees), .length = as_cm(length)};
			if (width) result.width = as_cm(*width);
			return result;
		}

		wall from(std::string name, std::string base, wall_side side, double offset, double length) {
			return {.name = std::move(name),
			        .origin = wall_reference{.from = std::move(base), .side = side, .offset = as_cm(offset)},
			        .direction = side,
			        .length = as_cm(length)};
		}

		std::vector<wall_shape> place(std::vector<wall> walls) {
			blueprint bp{};
			bp.settings.defaults.wall_width = as_cm(20);
			bp.settings.defaults.wall_height = as_cm(250);
			bp.floor_plan.walls = std::move(walls);
			return place_walls(bp);
		}

		wall_shape const& named(std::vector<wall_shape> const& shapes, std::string_view name) {
			for (auto const& shape : shapes) {
				if (shape.name == name) return shape;
			}
			ADD_FAILURE() << "no wall named " << name;
			return shapes.front();
		}

#define EXPECT_POINT(actual, x_, y_)                       \
	do {                                                   \
		auto const& pt_ = (actual);                        \
		EXPECT_NEAR(pt_.x.count(), (x_), near) << #actual; \
		EXPECT_NEAR(pt_.y.count(), (y_), near) << #actual; \
	} while (0)

		// x from 0 to 100, y from -10 to 10
		wall_shape const& block() {
			static auto const shapes = place({at("block", 0, 0, 0, 100)});
			return shapes.front();
		}

		endpoint exposed_at(point_2d const& point) {
			endpoint result{};
			result.exposed_left = point;
			result.exposed_right = point;
			return result;
		}
	}  // namespace

	TEST(wall_shapes, copies_the_wall) {
		auto tall = at("tall", 0, 0, 0, 100);
		tall.height = as_cm(300);
		tall.openings.push_back({.name = "door"s, .offset = as_cm(10), .width = as_cm(80), .height = as_cm(200)});

		auto const shapes = place({tall, at("default", 0, 200, 0, 100, 12)});

		auto const& first = named(shapes, "tall");
		EXPECT_EQ(first.width, as_cm(20));
		EXPECT_EQ(first.height, as_cm(300));
		EXPECT_FALSE(first.invisible);
		EXPECT_EQ(first.openings, tall.openings);

		auto const& second = named(shapes, "default");
		EXPECT_EQ(second.width, as_cm(12));
		EXPECT_EQ(second.height, as_cm(250));
		EXPECT_TRUE(second.openings.empty());
	}

	TEST(wall_shapes, invisible_wall_has_no_band) {
		auto line = at("line", 0, 0, 0, 100);
		line.invisible = true;
		auto const shapes = place({line});

		EXPECT_EQ(shapes.front().width, length{});
		EXPECT_EQ(shapes.front().height, length{});
		EXPECT_TRUE(shapes.front().invisible);
	}

	TEST(wall_shapes, move_origins_out_of_a_wall) {
		auto point = exposed_at(pt(50, 0));
		EXPECT_TRUE(point.move_origins(block(), dir_vec{0, 1}));
		EXPECT_POINT(point.exposed_left, 50, 10);
		EXPECT_POINT(point.exposed_right, 50, 10);
	}

	TEST(wall_shapes, move_origins_through_a_wall) {
		// on the near edge, going in: all the way across
		auto point = exposed_at(pt(50, -10));
		EXPECT_TRUE(point.move_origins(block(), dir_vec{0, 1}));
		EXPECT_POINT(point.exposed_left, 50, 10);
	}

	TEST(wall_shapes, move_origins_leaving_from_the_edge) {
		auto point = exposed_at(pt(50, 10));
		EXPECT_FALSE(point.move_origins(block(), dir_vec{0, 1}));
		EXPECT_POINT(point.exposed_left, 50, 10);
	}

	TEST(wall_shapes, move_origins_sliding_along_the_edge) {
		auto point = exposed_at(pt(50, 10));
		EXPECT_FALSE(point.move_origins(block(), dir_vec{1, 0}));
		EXPECT_POINT(point.exposed_left, 50, 10);
	}

	TEST(wall_shapes, move_origins_with_the_wall_ahead) {
		auto point = exposed_at(pt(50, -30));
		EXPECT_FALSE(point.move_origins(block(), dir_vec{0, 1}));
		EXPECT_POINT(point.exposed_left, 50, -30);
	}

	TEST(wall_shapes, move_origins_with_the_wall_behind) {
		auto point = exposed_at(pt(50, 30));
		EXPECT_FALSE(point.move_origins(block(), dir_vec{0, 1}));
		EXPECT_POINT(point.exposed_left, 50, 30);
	}

	TEST(wall_shapes, move_origins_only_the_covered_side) {
		auto point = exposed_at(pt(50, 0));
		point.exposed_right = pt(150, 0);
		EXPECT_TRUE(point.move_origins(block(), dir_vec{0, 1}));
		EXPECT_POINT(point.exposed_left, 50, 10);
		EXPECT_POINT(point.exposed_right, 150, 0);
	}

	TEST(wall_shapes, move_origins_ignores_invisible_walls) {
		auto line = at("line", 0, 0, 0, 100);
		line.invisible = true;
		auto const shapes = place({line});

		auto point = exposed_at(pt(50, 0));
		EXPECT_FALSE(point.move_origins(shapes.front(), dir_vec{0, 1}));
		EXPECT_POINT(point.exposed_left, 50, 0);
	}

	TEST(wall_shapes, standalone_wall_comes_out_of_earlier_walls) {
		// "down" covers x from -10 to 10, y from 0 to 300; "across" starts
		// inside it, so its right face shows only from x = 10 on, and its left
		// face, above "down", from the start
		auto const shapes = place({at("down", 0, 0, 90, 300), at("across", 0, 0, 0, 400)});
		auto const& across = named(shapes, "across");

		EXPECT_POINT(across.A.exposed_left, 0, -10);
		EXPECT_POINT(across.A.exposed_right, 10, 10);
		// the far end is clear
		EXPECT_POINT(across.B.exposed_left, 400, -10);
		EXPECT_POINT(across.B.exposed_right, 400, 10);
	}

	TEST(wall_shapes, later_walls_leave_earlier_ones_alone) {
		auto const shapes = place({at("across", 0, 0, 0, 400), at("down", 0, 0, 90, 300)});
		auto const& across = named(shapes, "across");

		EXPECT_POINT(across.A.exposed_left, 0, -10);
		EXPECT_POINT(across.A.exposed_right, 0, 10);
	}

	TEST(wall_shapes, comes_out_of_one_wall_into_another) {
		// "far" covers x from 15 to 35, "near" from -5 to 15; "far" is
		// checked first, while the start is still free of it
		auto const shapes = place({
		    at("far", 25, -50, 90, 100),
		    at("near", 5, -50, 90, 100),
		    at("across", 0, 0, 0, 400),
		});
		auto const& across = named(shapes, "across");

		EXPECT_POINT(across.A.exposed_left, 35, -10);
		EXPECT_POINT(across.A.exposed_right, 35, 10);
	}

	TEST(wall_shapes, child_comes_out_of_its_parent) {
		auto const shapes = place({at("parent", 0, 0, 0, 400), from("child", "parent", wall_side::right, 100, 200)});
		auto const& child = named(shapes, "child");

		// pulled in to the midline of the parent...
		EXPECT_POINT(child.A.origin, 100, 0);
		// ...but its faces start on the right face of the parent
		EXPECT_POINT(child.A.exposed_left, 110, 10);
		EXPECT_POINT(child.A.exposed_right, 90, 10);
	}

	TEST(wall_shapes, offset_from_the_visible_corner) {
		// "post" hides the start of the right face of "parent", up to x = 10
		auto const shapes = place({
		    at("post", 0, 0, 90, 300),
		    at("parent", 0, 0, 0, 400),
		    from("child", "parent", wall_side::right, 100, 200),
		});

		EXPECT_POINT(named(shapes, "child").A.origin, 110, 0);
	}

	TEST(wall_shapes, siblings_do_not_move_the_offset) {
		// "corner" stands over the start of the right face of "parent";
		// "middle" measures from the same point, declared before or after it
		auto const corner = from("corner", "parent", wall_side::right, 0, 200);
		auto const middle = from("middle", "parent", wall_side::right, 100, 200);

		auto const before = place({at("parent", 0, 0, 0, 400), corner, middle});
		auto const after = place({at("parent", 0, 0, 0, 400), middle, corner});

		EXPECT_POINT(named(before, "middle").A.origin, 100, 0);
		EXPECT_POINT(named(after, "middle").A.origin, 100, 0);
		EXPECT_EQ(named(before, "middle"), named(after, "middle"));
	}

	wall measured(std::string name, double degrees, measurement_line line) {
		auto result = from(std::move(name), "parent", wall_side::right, 100, 100);
		result.direction = as_deg(degrees);
		result.measurement = line;
		return result;
	}

	TEST(wall_shapes, measured_along_a_face_of_a_slanted_child) {
		// every child's midline crosses the right face of "parent" at (100, 10),
		// its faces 10 * cot 45° = 10 cm further on or back along it
		auto const shapes = place({
		    at("parent", 0, 0, 0, 400),
		    measured("inner", 45, measurement_line::inner),
		    measured("left", 45, measurement_line::left),
		    measured("right", 45, measurement_line::right),
		    measured("left-back", 135, measurement_line::left),
		});

		// from the midline of the parent at (90, 0)
		EXPECT_POINT(named(shapes, "inner").B.origin, 160.711, 70.711);
		// 110 cm from the face crossing, the left face starts further on
		EXPECT_POINT(named(shapes, "left").B.origin, 177.782, 87.782);
		// 90 cm from the face crossing, the right face starts closer
		EXPECT_POINT(named(shapes, "right").B.origin, 163.640, 73.640);
		// turned the other way, the left face is the one starting closer
		EXPECT_POINT(named(shapes, "left-back").B.origin, 36.360, 73.640);
	}

	TEST(point_2d, arithmetic) {
		auto moved = pt(1, 2);
		moved -= pt(3, 5);
		EXPECT_EQ(moved, pt(-2, -3));
		EXPECT_EQ(pt(1, 2) - pt(1, 1), pt(0, 1));
		EXPECT_EQ(pt(1, 2) + pt(1, 1), pt(2, 3));
	}

	TEST(wall_shapes, standalone_wall_measured_along_a_face) {
		// the origin lies on the face measured, the midline 10 cm off it
		auto left = at("left", 0, 0, 0, 100);
		left.measurement = measurement_line::left;
		auto right = at("right", 0, 100, 0, 100);
		right.measurement = measurement_line::right;
		auto const shapes = place({left, right});

		EXPECT_POINT(named(shapes, "left").A.origin, 0, 10);
		EXPECT_POINT(named(shapes, "left").A.exposed_left, 0, 0);
		EXPECT_POINT(named(shapes, "right").A.origin, 0, 90);
		EXPECT_POINT(named(shapes, "right").A.exposed_right, 0, 100);
	}

	wall anchored(std::string name, double degrees, measurement_line line) {
		auto result = from(std::move(name), "parent", wall_side::right, 100, 100);
		result.direction = as_deg(degrees);
		std::get<wall_reference>(result.origin).anchor = line;
		return result;
	}

	TEST(wall_shapes, slanted_child_anchored_on_a_face) {
		// the offset is measured to the face of the child, which meets the
		// parent 10 / sin 45° cm from its midline
		auto const shapes = place({
		    at("parent", 0, 0, 0, 400),
		    anchored("inner", 45, measurement_line::inner),
		    anchored("left", 45, measurement_line::left),
		    anchored("right", 45, measurement_line::right),
		});

		auto const& inner = named(shapes, "inner").A.origin;
		auto const half_projection = 10.0 / std::sin(std::numbers::pi / 4);
		EXPECT_POINT(named(shapes, "left").A.origin, inner.x.count() - half_projection, inner.y.count());
		EXPECT_POINT(named(shapes, "right").A.origin, inner.x.count() + half_projection, inner.y.count());
	}

	TEST(wall_shapes, child_turned_the_other_way) {
		// the mirror image of "inner" in measured_along_a_face_of_a_slanted_child
		auto child = from("child", "parent", wall_side::left, 100, 100);
		child.direction = as_deg(-45);
		auto const shapes = place({at("parent", 0, 0, 0, 400), child});

		EXPECT_POINT(named(shapes, "child").B.origin, 160.711, -70.711);
	}
}  // namespace plans::testing
