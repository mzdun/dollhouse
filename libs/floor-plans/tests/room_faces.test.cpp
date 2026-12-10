// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gtest/gtest.h>
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <plans/blueprint.hpp>
#include <plans/floor_layout.hpp>
#include <plans/room_faces.hpp>
#include <plans/wall_faces.hpp>
#include <plans/wall_shapes.hpp>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace plans::testing {
	namespace {
		constexpr auto outside = room_cycles::outside;
		constexpr auto defaults = room_cycles::defaults;

		point_2d pt(double x, double y) { return {.x = as_cm(x), .y = as_cm(y)}; }

		wall at(std::string name, double x, double y, double degrees, double length) {
			return {.name = std::move(name), .origin = pt(x, y), .direction = as_deg(degrees), .length = as_cm(length)};
		}

		wall invisible(std::string name, double x, double y, double degrees, double length) {
			auto result = at(std::move(name), x, y, degrees, length);
			result.invisible = true;
			return result;
		}

		room selecting(std::string name, std::vector<std::string> touches, std::vector<std::string> avoids = {}) {
			return {.name = std::move(name), .touches = std::move(touches), .avoids = std::move(avoids)};
		}

		// a square room, 180 cm inside, of walls 20 cm wide, each starting at
		// the end of the previous one; the inner faces run from 10 to 190
		std::vector<wall> square_room() {
			return {
			    at("north", -10, 0, 0, 220),
			    at("east", 200, -10, 90, 220),
			    at("south", 210, 200, 180, 220),
			    at("west", 0, 210, 270, 220),
			};
		}

		std::vector<wall> with(std::vector<wall> walls, std::vector<wall> const& more) {
			walls.insert(walls.end(), more.begin(), more.end());
			return walls;
		}

		struct split {
			std::vector<std::vector<wall_face>> cycles{};
			std::vector<room_cycles> rooms{};

			// the walls of the faces of the given cycles
			std::set<std::string> walls(std::vector<size_t> const& ids, std::vector<wall_shape> const& shapes) const {
				std::set<std::string> result{};
				for (auto const id : ids) {
					for (auto const& face : cycles[id]) {
						result.insert(shapes[face.parent].name);
					}
				}
				return result;
			}
		};

		struct plan {
			std::vector<wall_shape> shapes{};
			split result{};

			std::set<std::string> walls_of(size_t entry) const {
				return result.walls(result.rooms[entry].cycles, shapes);
			}
		};

		plan split_plan(std::vector<wall> walls, std::vector<room> const& rooms) {
			blueprint bp{};
			bp.settings.defaults.wall_width = as_cm(20);
			bp.settings.defaults.wall_height = as_cm(250);
			bp.floor_plan.walls = std::move(walls);
			bp.floor_plan.rooms = rooms;

			auto layout = lay_out(bp);
			return {.shapes = std::move(layout.walls),
			        .result = {.cycles = std::move(layout.cycles), .rooms = std::move(layout.rooms)}};
		}

		// every cycle is in exactly one entry
		void expect_partition(plan const& plan) {
			std::vector<size_t> seen(plan.result.cycles.size());
			for (auto const& entry : plan.result.rooms) {
				for (auto const id : entry.cycles) {
					ASSERT_LT(id, seen.size());
					++seen[id];
				}
			}
			for (size_t id = 0; id < seen.size(); ++id) {
				EXPECT_EQ(seen[id], 1u) << "cycle #" << id;
			}
		}
	}  // namespace

	TEST(room_faces, outside_comes_first_even_without_cycles) {
		auto const rooms = room_faces({}, {}, {});
		ASSERT_EQ(rooms.size(), 1u);
		EXPECT_EQ(rooms.front().room_id, outside);
		EXPECT_TRUE(rooms.front().cycles.empty());
	}

	TEST(room_faces, lone_wall_is_outside) {
		auto const plan = split_plan({at("lone", 0, 0, 0, 100)}, {selecting("room", {"lone"})});
		ASSERT_EQ(plan.result.rooms.size(), 1u);
		EXPECT_EQ(plan.result.rooms.front().room_id, outside);
		EXPECT_EQ(plan.result.rooms.front().cycles.size(), 1u);
		expect_partition(plan);
	}

	TEST(room_faces, square_room_is_selected) {
		auto const plan = split_plan(square_room(), {selecting("room", {"north", "east"})});
		ASSERT_EQ(plan.result.rooms.size(), 2u);
		expect_partition(plan);

		EXPECT_EQ(plan.result.rooms[0].room_id, outside);
		EXPECT_EQ(plan.result.rooms[0].cycles.size(), 1u);
		EXPECT_EQ(plan.result.rooms[1].room_id, 0u);
		EXPECT_EQ(plan.result.rooms[1].cycles.size(), 1u);
		EXPECT_EQ(plan.walls_of(1), (std::set<std::string>{"north", "east", "south", "west"}));
	}

	TEST(room_faces, room_avoiding_its_wall_selects_nothing) {
		auto const plan = split_plan(square_room(), {selecting("room", {"north"}, {"west"})});
		ASSERT_EQ(plan.result.rooms.size(), 2u);
		expect_partition(plan);

		EXPECT_EQ(plan.result.rooms[0].room_id, outside);
		EXPECT_EQ(plan.result.rooms[0].cycles.size(), 1u);
		EXPECT_EQ(plan.result.rooms[1].room_id, defaults);
		EXPECT_EQ(plan.walls_of(1), (std::set<std::string>{"north", "east", "south", "west"}));
	}

	TEST(room_faces, room_touching_a_missing_wall_selects_nothing) {
		auto const plan = split_plan(square_room(), {selecting("room", {"north", "nowhere"})});
		ASSERT_EQ(plan.result.rooms.size(), 2u);
		EXPECT_EQ(plan.result.rooms[0].cycles.size(), 1u);
		EXPECT_EQ(plan.result.rooms[1].room_id, defaults);
		EXPECT_EQ(plan.result.rooms[1].cycles.size(), 1u);
	}

	TEST(room_faces, free_standing_wall_belongs_to_the_room_around_it) {
		auto const plan =
		    split_plan(with(square_room(), {at("pillar", 80, 100, 0, 40)}), {selecting("room", {"north", "pillar"})});
		ASSERT_EQ(plan.result.rooms.size(), 2u);
		expect_partition(plan);

		EXPECT_EQ(plan.result.rooms[0].cycles.size(), 1u);
		auto const& room = plan.result.rooms[1];
		EXPECT_EQ(room.room_id, 0u);
		ASSERT_EQ(room.cycles.size(), 2u);
		EXPECT_EQ(plan.result.walls({room.cycles[0]}, plan.shapes),
		          (std::set<std::string>{"north", "east", "south", "west"}));
		EXPECT_EQ(plan.result.walls({room.cycles[1]}, plan.shapes), (std::set<std::string>{"pillar"}));
	}

	TEST(room_faces, free_standing_wall_in_an_unselected_area_stays_with_it) {
		auto const plan = split_plan(with(square_room(), {at("pillar", 80, 100, 0, 40)}), {});
		ASSERT_EQ(plan.result.rooms.size(), 2u);
		expect_partition(plan);

		EXPECT_EQ(plan.result.rooms[0].room_id, outside);
		EXPECT_EQ(plan.result.rooms[0].cycles.size(), 1u);
		auto const& area = plan.result.rooms[1];
		EXPECT_EQ(area.room_id, defaults);
		ASSERT_EQ(area.cycles.size(), 2u);
		EXPECT_EQ(plan.result.walls({area.cycles[1]}, plan.shapes), (std::set<std::string>{"pillar"}));
	}

	TEST(room_faces, free_standing_wall_outside_the_house_is_outside) {
		auto const plan =
		    split_plan(with(square_room(), {at("shed", 300, 100, 0, 40)}), {selecting("room", {"north"})});
		ASSERT_EQ(plan.result.rooms.size(), 2u);
		expect_partition(plan);

		EXPECT_EQ(plan.walls_of(0), (std::set<std::string>{"north", "east", "south", "west", "shed"}));
		EXPECT_EQ(plan.result.rooms[1].room_id, 0u);
		EXPECT_EQ(plan.result.rooms[1].cycles.size(), 1u);
	}

	TEST(room_faces, invisible_wall_splits_the_room_in_two) {
		auto const plan = split_plan(with(square_room(), {invisible("knife", 100, 10, 90, 180)}),
		                             {
		                                 selecting("east side", {"knife", "east"}),
		                                 selecting("west side", {"knife", "west"}),
		                             });
		ASSERT_EQ(plan.result.rooms.size(), 3u);
		expect_partition(plan);

		EXPECT_EQ(plan.result.rooms[0].cycles.size(), 1u);
		EXPECT_EQ(plan.result.rooms[1].room_id, 0u);
		EXPECT_EQ(plan.walls_of(1), (std::set<std::string>{"knife", "north", "east", "south"}));
		EXPECT_EQ(plan.result.rooms[2].room_id, 1u);
		EXPECT_EQ(plan.walls_of(2), (std::set<std::string>{"knife", "north", "west", "south"}));
	}

	TEST(room_faces, room_selecting_two_areas_gets_two_entries) {
		auto const plan =
		    split_plan(with(square_room(), {invisible("knife", 100, 10, 90, 180)}), {selecting("both", {"knife"})});
		ASSERT_EQ(plan.result.rooms.size(), 3u);
		expect_partition(plan);

		EXPECT_EQ(plan.result.rooms[1].room_id, 0u);
		EXPECT_EQ(plan.result.rooms[2].room_id, 0u);
		EXPECT_NE(plan.walls_of(1), plan.walls_of(2));
	}

	TEST(room_faces, unselected_area_comes_after_the_rooms) {
		auto const plan = split_plan(with(square_room(), {invisible("knife", 100, 10, 90, 180)}),
		                             {selecting("east side", {"knife", "east"})});
		ASSERT_EQ(plan.result.rooms.size(), 3u);
		expect_partition(plan);

		EXPECT_EQ(plan.result.rooms[1].room_id, 0u);
		EXPECT_EQ(plan.walls_of(1), (std::set<std::string>{"knife", "north", "east", "south"}));
		EXPECT_EQ(plan.result.rooms[2].room_id, defaults);
		EXPECT_EQ(plan.walls_of(2), (std::set<std::string>{"knife", "north", "west", "south"}));
	}

	TEST(room_faces, two_rooms_selecting_one_area_throw) {
		auto first = selecting("bathroom", {"north"});
		first.where = {.file = "rooms.yaml", .line = 3, .column = 3};
		auto second = selecting("", {"east"}, {"knife"});
		second.where = {.file = "rooms.yaml", .line = 7, .column = 3};

		try {
			split_plan(square_room(), {first, second, selecting("bedroom", {"south"}, {"west"})});
			FAIL() << "expected ambiguous_area";
		} catch (ambiguous_area const& ex) {
			EXPECT_STREQ(ex.what(),
			             "an area enclosed by walls north, east, south and others was selected by more than one room");
			EXPECT_EQ(ex.walls(), (std::vector<std::string>{"north", "east", "south", "west"}));
			EXPECT_EQ(ex.claims(), (std::vector<ambiguous_area::claim>{
			                           {.room = "bathroom", .where = first.where},
			                           {.room = "", .where = second.where},
			                       }));
		}
	}

	TEST(room_faces, ambiguous_area_explains_itself_with_diagnostics) {
		location const bathroom{.file = "rooms.yaml", .line = 3, .column = 3};
		location const unnamed{.file = "rooms.yaml", .line = 7, .column = 3};

		ambiguous_area const short_list{{"W1", "W3"}, {{.room = "bathroom", .where = bathroom}, {.where = unnamed}}};
		EXPECT_EQ(short_list.diagnostics(), (diagnostics{
		                                        {.where = bathroom, .message = "room `bathroom` selects the area"},
		                                        {.where = unnamed, .message = "a room without a name selects the area"},
		                                    }));

		// what() names three walls, the diagnostics all of them
		ambiguous_area const long_list{{"W1", "W3", "partition", "W7"}, {{.room = "bathroom", .where = bathroom}}};
		EXPECT_EQ(long_list.diagnostics(), (diagnostics{
		                                       {.message = "the area is enclosed by walls W1, W3, partition and W7"},
		                                       {.where = bathroom, .message = "room `bathroom` selects the area"},
		                                   }));
	}

	TEST(room_faces, ambiguous_area_names_a_few_walls) {
		EXPECT_STREQ(ambiguous_area({}, {}).what(), "an area was selected by more than one room");
		EXPECT_STREQ(ambiguous_area({"W1"}, {}).what(),
		             "an area enclosed by wall W1 was selected by more than one room");
		EXPECT_STREQ(ambiguous_area({"W1", "W3"}, {}).what(),
		             "an area enclosed by walls W1 and W3 was selected by more than one room");
		EXPECT_STREQ(ambiguous_area({"W1", "W3", "longest-partition"}, {}).what(),
		             "an area enclosed by walls W1, W3 and longest-partition was selected by more than one room");
		EXPECT_STREQ(
		    ambiguous_area({"W1", "W3", "longest-partition", "W7"}, {}).what(),
		    "an area enclosed by walls W1, W3, longest-partition and others was selected by more than one room");
	}
}  // namespace plans::testing

namespace plans::testing {
	TEST(room_faces, pole_of_a_square_room_is_its_middle) {
		auto const plan = split_plan(square_room(), {selecting("room", {"north"})});
		ASSERT_EQ(plan.result.rooms.size(), 2u);

		auto const middle = pole_of_inaccessibility(plan.result.cycles, plan.result.rooms[1]);
		ASSERT_TRUE(middle);
		EXPECT_NEAR(middle->x.count(), 100, 1);
		EXPECT_NEAR(middle->y.count(), 100, 1);
	}

	TEST(room_faces, pole_keeps_away_from_a_pillar) {
		// the pillar takes the middle of the room: 80 to 120 by 90 to 110
		auto const plan =
		    split_plan(with(square_room(), {at("pillar", 80, 100, 0, 40)}), {selecting("room", {"pillar"})});
		ASSERT_EQ(plan.result.rooms.size(), 2u);

		auto const middle = pole_of_inaccessibility(plan.result.cycles, plan.result.rooms[1]);
		ASSERT_TRUE(middle);
		auto const x = middle->x.count();
		auto const y = middle->y.count();

		// on the floor, at least as far from everything as the middle of a
		// side between the pillar and the wall is (40 cm from each)
		auto const nearest = std::min({x - 10, 190 - x, y - 10, 190 - y,
		                               std::hypot(std::max({80 - x, 0.0, x - 120}), std::max({90 - y, 0.0, y - 110}))});
		EXPECT_GE(nearest, 39) << "at (" << x << ", " << y << ')';
	}

	TEST(room_faces, outside_has_no_pole) {
		auto const plan = split_plan(square_room(), {});
		ASSERT_FALSE(plan.result.rooms.empty());
		EXPECT_FALSE(pole_of_inaccessibility(plan.result.cycles, plan.result.rooms[0]));
		EXPECT_FALSE(pole_of_inaccessibility(plan.result.cycles, room_cycles{.room_id = 0}));
	}
}  // namespace plans::testing

namespace plans::testing {
	TEST(room_faces, lower_wall_against_a_taller_one_stays_in_the_room) {
		auto frame = at("frame", 80, 20, 0, 40);
		frame.height = as_cm(120);
		auto const plan = split_plan(with(square_room(), {frame}), {selecting("toilet", {"frame"})});
		ASSERT_EQ(plan.result.rooms.size(), 2u);
		expect_partition(plan);

		EXPECT_EQ(plan.result.rooms[0].cycles.size(), 1u);
		EXPECT_EQ(plan.result.rooms[1].room_id, 0u);
		EXPECT_EQ(plan.walls_of(1), (std::set<std::string>{"north", "east", "south", "west", "frame"}));

		// the face behind the frame does not change the floor
		auto const middle = pole_of_inaccessibility(plan.result.cycles, plan.result.rooms[1]);
		ASSERT_TRUE(middle);
		EXPECT_GT(middle->y.count(), 30);
	}
}  // namespace plans::testing
