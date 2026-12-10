// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <cstddef>
#include <limits>
#include <optional>
#include <plans/diagnostics.hpp>
#include <plans/floor_plan.hpp>
#include <plans/wall_faces.hpp>
#include <plans/wall_shapes.hpp>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

namespace plans {
	// The cycles of outlines() making up one room, or the outside.
	struct room_cycles {
		static constexpr size_t outside = std::numeric_limits<size_t>::max();
		// an area selected by no room, taking the project defaults
		static constexpr size_t defaults = outside - 1;

		// the index of the room in the list of rooms, `outside` or `defaults`
		size_t room_id{outside};
		// the indices of the cycles in the result of outlines(); for a room,
		// the cycle around its floor comes first, followed by the outlines of
		// the structures standing free inside it
		std::vector<size_t> cycles{};

		bool operator==(room_cycles const&) const noexcept = default;
	};

	// Thrown by room_faces(), when more than one room selects the same area.
	// It names the area by its walls and lists every room claiming it, so
	// the user can be told which definitions to fix.
	class ambiguous_area : public std::runtime_error {
	public:
		struct claim {
			// the name of the room, empty for a room without a name
			std::string room{};
			location where{};

			bool operator==(claim const&) const = default;
		};

		ambiguous_area(std::vector<std::string> walls, std::vector<claim> claims);

		// the named walls around the area and standing in it, in the order of
		// the walls; the message names only the first few of them
		std::vector<std::string> const& walls() const noexcept { return walls_; }
		// every room selecting the area, at least two, in the order of the rooms
		std::vector<claim> const& claims() const noexcept { return claims_; }

		// The details beyond what(), as errors to show under it: every wall,
		// when what() names only some of them, then one error for each claim,
		// at the room claiming the area.
		plans::diagnostics diagnostics() const;

	private:
		std::vector<std::string> walls_{};
		std::vector<claim> claims_{};
	};

	// Splits the cycles of outlines() between the rooms.
	//
	// A cycle running counter-clockwise on the screen goes around an area of
	// the plan, such as the floor of a room. The cycles running clockwise go
	// around the walls: either around a whole group of rooms, or around a
	// structure standing free inside an area, which then belongs to the
	// area it stands in. An area, with the structures inside it, is selected
	// by a room when every wall of `touches` and no wall of `avoids` is among
	// the walls of its faces. A room selecting several areas gets one entry
	// for each of them; an area selected by more than one room throws
	// ambiguous_area.
	//
	// The first entry is always the outside, with the cycles around the
	// walls standing in no area, and the chains which do not close. The
	// rooms follow, in the order of `rooms`, each area of one room in the
	// order of the cycles, and the areas selected by no room come last, as
	// `defaults`.
	std::vector<room_cycles> room_faces(std::span<std::vector<wall_face> const> const& cycles,
	                                    std::span<wall_shape const> const& placed_walls,
	                                    std::span<room const> const& rooms);

	// The point of the floor of an area farthest from every wall around it
	// and standing in it, found with the polylabel algorithm, to within the
	// given precision, in centimeters. Unlike the centroid, it never falls
	// outside of an L-shaped room or inside a pillar standing in the room.
	// Nothing for the outside, which has no floor of its own.
	std::optional<point_2d> pole_of_inaccessibility(std::span<std::vector<wall_face> const> const& cycles,
	                                                room_cycles const& room,
	                                                double precision = 1.0);
}  // namespace plans
