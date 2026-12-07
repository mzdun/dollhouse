// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gtest/gtest.h>
#include <optional>
#include <plans/wall_references.hpp>
#include <string>
#include <utility>
#include <vector>

namespace plans::testing {
	namespace {
		using namespace std::literals;

		wall at(std::string name, double degrees) {
			return {.name = std::move(name), .origin = point_2d{}, .direction = as_deg(degrees)};
		}

		wall from(std::string name,
		          std::string base,
		          std::variant<angle, wall_side> direction,
		          std::optional<wall_side> side = std::nullopt) {
			return {.name = std::move(name),
			        .origin = wall_reference{.from = std::move(base), .side = side},
			        .direction = direction};
		}

		template <typename Error>
		Error thrown(std::vector<wall> const& walls) {
			try {
				resolve_wall_references(walls);
			} catch (Error const& error) {
				return error;
			}
			ADD_FAILURE() << "nothing was thrown";
			return Error{""s, {}};
		}
	}  // namespace

	TEST(wall_references, none) { EXPECT_EQ(resolve_wall_references({}), wall_references{}); }

	TEST(wall_references, coordinates_only) {
		auto const result = resolve_wall_references({at("A", 0), at("B", 90), at(""s, -90)});
		EXPECT_EQ(result.order, (std::vector<size_t>{0, 1, 2}));
		EXPECT_EQ(result.links,
		          (std::vector<wall_link>{{.direction = 0.0_deg}, {.direction = 90.0_deg}, {.direction = -90.0_deg}}));
	}

	TEST(wall_references, each_wall_after_its_from) {
		// C starts from B, declared later, and B from A
		auto const result =
		    resolve_wall_references({from("C", "B", wall_side::right), at("A", 0), from("B", "A", wall_side::left)});
		EXPECT_EQ(result.order, (std::vector<size_t>{1, 2, 0}));

		// B turns left of A, to -90; C turns right of B, back to 0
		EXPECT_EQ(result.links[2], (wall_link{.from = 1, .direction = -90.0_deg, .side = wall_side::left}));
		EXPECT_EQ(result.links[0], (wall_link{.from = 2, .direction = 0.0_deg, .side = wall_side::right}));
	}

	TEST(wall_references, directions_are_not_normalized) {
		auto const result =
		    resolve_wall_references({at("A", 90), from("B", "A", wall_side::right), from("C", "B", wall_side::right)});
		EXPECT_EQ(result.links[1].direction, 180.0_deg);
		EXPECT_EQ(result.links[2].direction, 270.0_deg);
	}

	TEST(wall_references, inferred_and_given_sides) {
		auto const result = resolve_wall_references({
		    at("A", 0),
		    // -60 is negative: left
		    from("B", "A", as_deg(-60.0)),
		    // 120 is positive: right
		    from("C", "A", as_deg(120.0)),
		    // 300 normalizes to -60: left
		    from("D", "A", as_deg(300.0)),
		    // given, even against the directions
		    from("E", "A", as_deg(90.0), wall_side::left),
		});
		EXPECT_EQ(result.links[1].side, wall_side::left);
		EXPECT_EQ(result.links[2].side, wall_side::right);
		EXPECT_EQ(result.links[3].side, wall_side::left);
		EXPECT_EQ(result.links[4].side, wall_side::left);
	}

	TEST(wall_references, collinear) {
		auto const result = resolve_wall_references(
		    {at("A", 30), from("B", "A", as_deg(30.0)), from("C", "A", as_deg(-150.0)), from("D", "A", as_deg(390.0))});
		for (size_t index = 1; index < 4; ++index) {
			EXPECT_TRUE(result.links[index].collinear) << index;
			EXPECT_EQ(result.links[index].side, std::nullopt) << index;
			EXPECT_EQ(result.links[index].from, 0u) << index;
		}
	}

	TEST(wall_references, cycle) {
		auto const error = thrown<wall_cycle_error>({
		    at("A", 0),
		    from("C", "B", as_deg(0.0)),
		    from("D", "A", as_deg(90.0)),
		    from("B", "E", as_deg(0.0)),
		    from("E", "C", as_deg(90.0)),
		});
		EXPECT_EQ(error.walls(), (std::vector<size_t>{1, 3, 4}));
		EXPECT_STREQ(error.what(), "the walls start from one another in a cycle: `C` -> `B` -> `E` -> `C`");
	}

	TEST(wall_references, self_cycle) {
		auto const error = thrown<wall_cycle_error>({at("A", 0), from("B", "B", as_deg(0.0))});
		EXPECT_EQ(error.walls(), (std::vector<size_t>{1}));
		EXPECT_STREQ(error.what(), "the walls start from one another in a cycle: `B` -> `B`");
	}

	TEST(wall_references, wall_leading_into_a_cycle) {
		// D is not in the cycle, but cannot be resolved either
		auto const error = thrown<wall_cycle_error>(
		    {from("D", "B", as_deg(0.0)), from("B", "C", as_deg(0.0)), from("C", "B", as_deg(0.0))});
		EXPECT_EQ(error.walls(), (std::vector<size_t>{1, 2}));
	}

	TEST(wall_references, missing_wall) {
		auto const error = thrown<wall_reference_error>({at("A", 0), from(""s, "Z", as_deg(0.0))});
		EXPECT_EQ(error.walls(), (std::vector<size_t>{1}));
		EXPECT_STREQ(error.what(), "the wall #2 starts from `Z`, which is not a wall");
	}

	TEST(wall_references, turn_without_from) {
		auto const error = thrown<wall_reference_error>({wall{.name = "A", .direction = wall_side::left}});
		EXPECT_EQ(error.walls(), (std::vector<size_t>{0}));
		EXPECT_STREQ(error.what(), "the wall `A` turns `left` without a `from` to turn from");
	}
}  // namespace plans::testing
