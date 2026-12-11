// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gtest/gtest.h>
#include <cmath>
#include <cstddef>
#include <optional>
#include <plans/blueprint.hpp>
#include <plans/wall_faces.hpp>
#include <plans/wall_shapes.hpp>
#include <string>
#include <utility>
#include <vector>

namespace plans::testing {
	namespace {
		constexpr double near = 1e-3;

		point_2d pt(double x, double y) { return {.x = as_cm(x), .y = as_cm(y)}; }

		wall at(std::string name, double x, double y, double degrees, double length, std::optional<double> width = {}) {
			wall result{
			    .name = std::move(name), .origin = pt(x, y), .direction = as_deg(degrees), .length = as_cm(length)};
			if (width) result.width = as_cm(*width);
			return result;
		}

		wall invisible(std::string name, double x, double y, double degrees, double length) {
			auto result = at(std::move(name), x, y, degrees, length);
			result.invisible = true;
			return result;
		}

		// walls 20 cm wide, unless they say otherwise
		std::vector<std::vector<wall_face>> cycles_of(std::vector<wall> walls) {
			blueprint bp{};
			bp.settings.defaults.wall_width = as_cm(20);
			bp.settings.defaults.wall_height = as_cm(250);
			bp.floor_plan.walls = std::move(walls);
			auto const shapes = place_walls(bp);
			return outlines(shapes);
		}

		// every cycle, one after another
		std::vector<wall_face> faces_of(std::vector<wall> walls) {
			std::vector<wall_face> result{};
			for (auto& cycle : cycles_of(std::move(walls))) {
				result.insert(result.end(), cycle.begin(), cycle.end());
			}
			return result;
		}

		// the faces, which still conflict with this one, from the same cycle, right after it
		bool alternative(wall_face const& face, wall_face const& next) {
			return face.conflicts_with && next.conflicts_with && face.A == next.A && face.B == next.B;
		}

		// each face ends, where the next one starts, and the last one, where the
		// first one started; the faces in conflict count as one
		// the faces partly hidden behind a lower wall are left out, as the
		// cycle walks around that wall instead
		void expect_closed(std::vector<wall_face> const& cycle) {
			ASSERT_FALSE(cycle.empty());
			for (size_t index = 0; index < cycle.size(); ++index) {
				if (cycle[index].hidden_below) continue;
				auto next_index = (index + 1) % cycle.size();
				while (next_index != index &&
				       (cycle[next_index].hidden_below || alternative(cycle[index], cycle[next_index]))) {
					next_index = (next_index + 1) % cycle.size();
				}
				auto const& next = cycle[next_index];
				EXPECT_NEAR(cycle[index].B.x.count(), next.A.x.count(), near) << "face #" << index;
				EXPECT_NEAR(cycle[index].B.y.count(), next.A.y.count(), near) << "face #" << index;
			}
		}

		std::vector<wall_face> of_wall(std::vector<wall_face> const& faces, size_t parent) {
			std::vector<wall_face> result{};
			for (auto const& face : faces) {
				if (face.parent == parent) result.push_back(face);
			}
			return result;
		}

		struct expected_face {
			double ax;
			double ay;
			double bx;
			double by;
			bool strong;
		};

		bool matches(wall_face const& face, expected_face const& exp) {
			return std::abs(face.A.x.count() - exp.ax) <= near && std::abs(face.A.y.count() - exp.ay) <= near &&
			       std::abs(face.B.x.count() - exp.bx) <= near && std::abs(face.B.y.count() - exp.by) <= near &&
			       face.strong == exp.strong;
		}

		// the faces left of one wall, in any order, as the walk around the cycles
		// may start anywhere; returns them in the order of the expected ones
		std::vector<wall_face> expect_faces(std::vector<wall_face> const& faces,
		                                    std::vector<expected_face> const& expected) {
			EXPECT_EQ(faces.size(), expected.size());

			std::vector<wall_face> result{};
			std::vector<bool> taken(faces.size());
			for (size_t index = 0; index < expected.size(); ++index) {
				auto const& exp = expected[index];
				auto found = false;
				for (size_t face = 0; face < faces.size(); ++face) {
					if (taken[face] || !matches(faces[face], exp)) continue;
					taken[face] = true;
					result.push_back(faces[face]);
					found = true;
					break;
				}
				EXPECT_TRUE(found) << "face #" << index << ": (" << exp.ax << ", " << exp.ay << ") -> (" << exp.bx
				                   << ", " << exp.by << "), " << (exp.strong ? "strong" : "weak");
			}
			return result;
		}
	}  // namespace

	TEST(wall_faces, lone_wall_is_not_split) {
		auto const faces = faces_of({at("lone", 0, 0, 0, 100)});

		expect_faces(faces, {
		                        {0, -10, 100, -10, true},
		                        {100, -10, 100, 10, false},
		                        {100, 10, 0, 10, true},
		                        {0, 10, 0, -10, false},
		                    });
	}

	TEST(wall_faces, crossing_walls_lose_the_faces_inside_each_other) {
		auto const faces = faces_of({
		    at("across", 0, 0, 0, 200),
		    at("down", 100, -100, 90, 200),
		});

		auto const across = expect_faces(of_wall(faces, 0), {
		                                                        {0, -10, 90, -10, true},
		                                                        {110, -10, 200, -10, true},
		                                                        {200, -10, 200, 10, false},
		                                                        {200, 10, 110, 10, true},
		                                                        {90, 10, 0, 10, true},
		                                                        {0, 10, 0, -10, false},
		                                                    });
		auto const down = expect_faces(of_wall(faces, 1), {
		                                                      {110, -100, 110, -10, true},
		                                                      {110, 10, 110, 100, true},
		                                                      {110, 100, 90, 100, false},
		                                                      {90, 100, 90, 10, true},
		                                                      {90, -10, 90, -100, true},
		                                                      {90, -100, 110, -100, false},
		                                                  });

		// both faces crossing at one point are cut at the same point
		ASSERT_EQ(across.size(), 6u);
		ASSERT_EQ(down.size(), 6u);
		EXPECT_EQ(across[0].B, down[4].A);
	}

	TEST(wall_faces, wall_ending_on_a_face_leaves_no_faces_between_them) {
		auto const faces = faces_of({
		    at("across", 0, 0, 0, 200),
		    at("down", 100, 10, 90, 100),
		});

		// the end of "down" and the part of the face of "across" it touches
		// stand back to back, so both are gone
		auto const across = expect_faces(of_wall(faces, 0), {
		                                                        {0, -10, 200, -10, true},
		                                                        {200, -10, 200, 10, false},
		                                                        {200, 10, 110, 10, true},
		                                                        {90, 10, 0, 10, true},
		                                                        {0, 10, 0, -10, false},
		                                                    });
		auto const down = expect_faces(of_wall(faces, 1), {
		                                                      {110, 10, 110, 110, true},
		                                                      {110, 110, 90, 110, false},
		                                                      {90, 110, 90, 10, true},
		                                                  });

		// the corners are taken as they are
		ASSERT_EQ(across.size(), 5u);
		ASSERT_EQ(down.size(), 3u);
		EXPECT_EQ(across[2].B, down[0].A);
		EXPECT_EQ(across[3].A, down[2].B);
	}

	TEST(wall_faces, overlapping_walls_on_one_line_lose_the_ends_inside_each_other) {
		auto const faces = faces_of({
		    at("first", 0, 0, 0, 200),
		    at("second", 100, 0, 0, 200),
		});

		// the faces along the shared part lie on each other, so both stay
		expect_faces(of_wall(faces, 0), {
		                                    {0, -10, 100, -10, true},
		                                    {100, -10, 200, -10, true},
		                                    {200, 10, 100, 10, true},
		                                    {100, 10, 0, 10, true},
		                                    {0, 10, 0, -10, false},
		                                });
		expect_faces(of_wall(faces, 1), {
		                                    {100, -10, 200, -10, true},
		                                    {200, -10, 300, -10, true},
		                                    {300, -10, 300, 10, false},
		                                    {300, 10, 200, 10, true},
		                                    {200, 10, 100, 10, true},
		                                });
	}

	TEST(wall_faces, unnamed_wall_gives_way_on_one_line) {
		// the faces along the shared part are only kept on the named wall,
		// whichever one comes first
		for (auto const unnamed_first : {true, false}) {
			SCOPED_TRACE(unnamed_first ? "unnamed first" : "unnamed second");
			auto walls = std::vector{at("", 0, 0, 0, 200), at("named", 100, 0, 0, 200)};
			if (!unnamed_first) std::swap(walls[0], walls[1]);
			auto const unnamed = unnamed_first ? 0u : 1u;
			auto const faces = faces_of(walls);

			for (auto const& face : faces)
				EXPECT_FALSE(face.conflicts_with);
			expect_faces(of_wall(faces, unnamed), {
			                                          {0, -10, 100, -10, true},
			                                          {100, 10, 0, 10, true},
			                                          {0, 10, 0, -10, false},
			                                      });
			expect_faces(of_wall(faces, 1 - unnamed), {
			                                              {100, -10, 200, -10, true},
			                                              {200, -10, 300, -10, true},
			                                              {300, -10, 300, 10, false},
			                                              {300, 10, 200, 10, true},
			                                              {200, 10, 100, 10, true},
			                                          });
		}
	}

	TEST(wall_faces, faces_lying_on_each_other_point_to_each_other) {
		auto const cycles = cycles_of({
		    at("first", 0, 0, 0, 200),
		    at("second", 100, 0, 0, 200),
		});

		size_t conflicting = 0;
		for (size_t cycle_index = 0; cycle_index < cycles.size(); ++cycle_index) {
			for (size_t index = 0; index < cycles[cycle_index].size(); ++index) {
				auto const& face = cycles[cycle_index][index];
				if (!face.conflicts_with) continue;
				++conflicting;

				auto const [cycle, next] = *face.conflicts_with;
				ASSERT_LT(cycle, cycles.size()) << "face #" << cycle_index << '.' << index;
				ASSERT_LT(next, cycles[cycle].size()) << "face #" << cycle_index << '.' << index;
				ASSERT_FALSE(cycle == cycle_index && next == index) << "face #" << cycle_index << '.' << index;

				auto const& other = cycles[cycle][next];
				EXPECT_NE(other.parent, face.parent) << "face #" << cycle_index << '.' << index;
				EXPECT_EQ(other.A, face.A) << "face #" << cycle_index << '.' << index;
				EXPECT_EQ(other.B, face.B) << "face #" << cycle_index << '.' << index;
				ASSERT_TRUE(other.conflicts_with) << "face #" << cycle_index << '.' << index;
				EXPECT_EQ(other.conflicts_with->cycle, cycle_index) << "face #" << cycle_index << '.' << index;
				// the walk takes the faces in conflict together
				EXPECT_EQ(cycle, cycle_index) << "face #" << cycle_index << '.' << index;
				EXPECT_EQ(other.conflicts_with->index, index) << "face #" << cycle_index << '.' << index;
			}
		}

		// the top and the bottom face of the shared part, two faces each
		EXPECT_EQ(conflicting, 4u);

		// the outline around both walls, with no faces left over
		ASSERT_EQ(cycles.size(), 1u);
		expect_closed(cycles.front());
	}

	TEST(wall_faces, lone_wall_is_one_cycle) {
		auto const cycles = cycles_of({at("lone", 0, 0, 0, 100)});
		ASSERT_EQ(cycles.size(), 1u);
		expect_closed(cycles.front());
	}

	TEST(wall_faces, crossing_walls_make_one_outline) {
		auto const cycles = cycles_of({
		    at("across", 0, 0, 0, 200),
		    at("down", 100, -100, 90, 200),
		});
		ASSERT_EQ(cycles.size(), 1u);
		EXPECT_EQ(cycles.front().size(), 12u);
		expect_closed(cycles.front());
	}

	TEST(wall_faces, square_room_has_an_outside_and_an_inside) {
		// four walls, each starting at the end of the previous one, outer corners at (-10, -10) and (210, 210)
		auto const cycles = cycles_of({
		    at("north", -10, 0, 0, 220),
		    at("east", 200, -10, 90, 220),
		    at("south", 210, 200, 180, 220),
		    at("west", 0, 210, 270, 220),
		});
		ASSERT_EQ(cycles.size(), 2u);
		for (auto const& cycle : cycles) {
			expect_closed(cycle);
		}
	}

	TEST(wall_faces, invisible_wall_across_a_room_splits_it) {
		auto const cycles = cycles_of({
		    at("north", -10, 0, 0, 220),
		    at("east", 200, -10, 90, 220),
		    at("south", 210, 200, 180, 220),
		    at("west", 0, 210, 270, 220),
		    invisible("knife", 100, 10, 90, 180),
		});
		// the outside and the two halves of the room
		ASSERT_EQ(cycles.size(), 3u);
		for (auto const& cycle : cycles) {
			expect_closed(cycle);
		}
	}

	TEST(wall_faces, wall_inside_another_is_hidden) {
		auto const faces = faces_of({
		    at("outer", 0, 0, 0, 200),
		    at("inner", 50, 0, 0, 50, 10),
		});

		expect_faces(of_wall(faces, 0), {
		                                    {0, -10, 200, -10, true},
		                                    {200, -10, 200, 10, false},
		                                    {200, 10, 0, 10, true},
		                                    {0, 10, 0, -10, false},
		                                });
		EXPECT_TRUE(of_wall(faces, 1).empty());
	}

	TEST(wall_faces, invisible_wall_cuts_but_hides_nothing) {
		auto const faces = faces_of({
		    at("wall", 0, 0, 0, 200),
		    invisible("knife", 100, -50, 90, 100),
		});

		expect_faces(of_wall(faces, 0), {
		                                    {0, -10, 100, -10, true},
		                                    {100, -10, 200, -10, true},
		                                    {200, -10, 200, 10, false},
		                                    {200, 10, 100, 10, true},
		                                    {100, 10, 0, 10, true},
		                                    {0, 10, 0, -10, false},
		                                });
		// there and back again, without the part inside the wall
		expect_faces(of_wall(faces, 1), {
		                                    {100, -50, 100, -10, true},
		                                    {100, 10, 100, 50, true},
		                                    {100, 50, 100, 10, true},
		                                    {100, -10, 100, -50, true},
		                                });
	}

	TEST(wall_faces, faces_crossing_at_one_point_cut_once) {
		// both knives cross the top face of the wall at (100, -10)
		auto const faces = faces_of({
		    at("wall", 0, 0, 0, 200),
		    invisible("one", 50, -60, 45, 100),
		    invisible("other", 150, -60, 135, 100),
		});

		auto const wall = of_wall(faces, 0);
		ASSERT_GE(wall.size(), 3u);
		EXPECT_NEAR(wall[0].B.x.count(), 100, near);
		EXPECT_NEAR(wall[0].B.y.count(), -10, near);
		EXPECT_NEAR(wall[1].A.x.count(), 100, near);
		EXPECT_NEAR(wall[1].B.x.count(), 200, near);
		EXPECT_FALSE(wall[2].strong);
	}

	TEST(wall_faces, invisible_wall_along_a_face_takes_its_place) {
		auto const faces = faces_of({
		    at("wall", 0, 0, 0, 200),
		    invisible("knife", 0, -10, 0, 200),
		});

		// the top face of the wall goes, the knife stays whole
		expect_faces(of_wall(faces, 0), {
		                                    {200, -10, 200, 10, false},
		                                    {200, 10, 0, 10, true},
		                                    {0, 10, 0, -10, false},
		                                });
		expect_faces(of_wall(faces, 1), {
		                                    {0, -10, 200, -10, true},
		                                    {200, -10, 0, -10, true},
		                                });

		// the knife conflicted with the top face, which is gone
		for (auto const& face : faces) {
			EXPECT_FALSE(face.conflicts_with);
		}
	}

	namespace {
		// a square room, 180 cm inside, of walls 20 cm wide and 250 cm tall;
		// the inner faces run from 10 to 190
		std::vector<wall> square_room() {
			return {
			    at("north", -10, 0, 0, 220),
			    at("east", 200, -10, 90, 220),
			    at("south", 210, 200, 180, 220),
			    at("west", 0, 210, 270, 220),
			};
		}

		// a frame 120 cm tall, standing against the north wall, from 80 to 120
		wall frame(double height) {
			auto result = at("frame", 80, 20, 0, 40);
			result.height = as_cm(height);
			return result;
		}

		std::vector<std::vector<wall_face>> room_with_frame(double height) {
			auto walls = square_room();
			walls.push_back(frame(height));
			return cycles_of(std::move(walls));
		}

		struct found {
			size_t cycle;
			size_t index;
		};

		std::optional<found> find(std::vector<std::vector<wall_face>> const& cycles, expected_face const& exp) {
			for (size_t cycle = 0; cycle < cycles.size(); ++cycle) {
				for (size_t index = 0; index < cycles[cycle].size(); ++index) {
					if (matches(cycles[cycle][index], exp)) return found{cycle, index};
				}
			}
			return std::nullopt;
		}
	}  // namespace

	TEST(wall_faces, taller_wall_shows_above_a_lower_one_standing_against_it) {
		auto const cycles = room_with_frame(120);
		// the outside and the room, with the frame on its outline
		ASSERT_EQ(cycles.size(), 2u);
		for (auto const& cycle : cycles) {
			expect_closed(cycle);
		}

		// the back of the frame is gone
		EXPECT_FALSE(find(cycles, {80, 10, 120, 10, true}));

		// the north wall behind the frame shows above it, right after the face
		// of the north wall ending where the frame starts
		auto const behind = find(cycles, {120, 10, 80, 10, true});
		ASSERT_TRUE(behind);
		auto const& cycle = cycles[behind->cycle];
		auto const& face = cycle[behind->index];
		ASSERT_TRUE(face.hidden_below);
		EXPECT_NEAR(face.hidden_below->count(), 120, near);
		ASSERT_GT(behind->index, 0u);
		EXPECT_TRUE(matches(cycle[behind->index - 1], {190, 10, 120, 10, true}));

		// the room walks around the frame
		auto const side = find(cycles, {120, 10, 120, 30, false});
		ASSERT_TRUE(side);
		EXPECT_EQ(side->cycle, behind->cycle);
		EXPECT_TRUE(find(cycles, {120, 30, 80, 30, true}));
		EXPECT_TRUE(find(cycles, {80, 30, 80, 10, false}));

		// nothing else is hidden
		size_t hidden = 0;
		for (auto const& any : cycles) {
			for (auto const& other : any) {
				if (other.hidden_below) ++hidden;
			}
		}
		EXPECT_EQ(hidden, 1u);
	}

	TEST(wall_faces, taller_wall_shows_above_a_lower_one_sunk_into_it) {
		// the frame from 5 to 25, its back 5 cm deep in the north wall
		auto walls = square_room();
		auto sunk = at("frame", 80, 15, 0, 40);
		sunk.height = as_cm(120);
		walls.push_back(sunk);
		auto const cycles = cycles_of(std::move(walls));
		ASSERT_EQ(cycles.size(), 2u);
		for (auto const& cycle : cycles) {
			expect_closed(cycle);
		}

		// the back of the frame is inside the north wall
		EXPECT_FALSE(find(cycles, {80, 5, 120, 5, true}));

		// the north wall inside the frame still shows above it
		auto const behind = find(cycles, {120, 10, 80, 10, true});
		ASSERT_TRUE(behind);
		auto const& cycle = cycles[behind->cycle];
		auto const& face = cycle[behind->index];
		ASSERT_TRUE(face.hidden_below);
		EXPECT_NEAR(face.hidden_below->count(), 120, near);
		ASSERT_GT(behind->index, 0u);
		EXPECT_TRUE(matches(cycle[behind->index - 1], {190, 10, 120, 10, true}));

		// the room walks around what sticks out of the wall
		EXPECT_TRUE(find(cycles, {120, 10, 120, 25, false}));
		EXPECT_TRUE(find(cycles, {120, 25, 80, 25, true}));
		EXPECT_TRUE(find(cycles, {80, 25, 80, 10, false}));
	}

	TEST(wall_faces, wall_as_tall_sunk_into_another_hides_its_face) {
		auto walls = square_room();
		walls.push_back(at("frame", 80, 15, 0, 40));
		auto const cycles = cycles_of(std::move(walls));
		EXPECT_FALSE(find(cycles, {120, 10, 80, 10, true}));
		for (auto const& cycle : cycles) {
			for (auto const& face : cycle) {
				EXPECT_FALSE(face.hidden_below);
			}
		}
	}

	TEST(wall_faces, wall_as_tall_hides_the_face_behind_it) {
		auto const cycles = room_with_frame(250);
		ASSERT_EQ(cycles.size(), 2u);
		EXPECT_FALSE(find(cycles, {80, 10, 120, 10, true}));
		EXPECT_FALSE(find(cycles, {120, 10, 80, 10, true}));
		for (auto const& cycle : cycles) {
			for (auto const& face : cycle) {
				EXPECT_FALSE(face.hidden_below);
			}
		}
	}
}  // namespace plans::testing
