// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <cstddef>
#include <optional>
#include <plans/floor_plan.hpp>
#include <plans/values.hpp>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace plans {
	// A wall whose `from` cannot be followed: it names no wall, or a wall
	// turns `left` or `right` without a `from` to turn from. verify_project()
	// reports both, so a floor plan of a project without errors never
	// throws it.
	class wall_reference_error : public std::runtime_error {
	public:
		// `walls` are indexes into the walls given to
		// resolve_wall_references()
		wall_reference_error(std::string const& message, std::vector<size_t> walls)
		    : std::runtime_error{message}, walls_{std::move(walls)} {}

		// the wall that cannot be resolved, or every wall of a cycle
		std::vector<size_t> const& walls() const noexcept { return walls_; }

	private:
		std::vector<size_t> walls_{};
	};

	// Walls starting from one another in a cycle (see Placement on the
	// plan in plans-schema.md). walls() lists the cycle in the order of the
	// references, from the wall declared first.
	class wall_cycle_error : public wall_reference_error {
	public:
		using wall_reference_error::wall_reference_error;
	};

	// How a wall is tied to the wall it starts from, once the references
	// are followed.
	struct wall_link {
		// the index of the wall in `from`; nothing for a wall placed by
		// its coordinates
		std::optional<size_t> from{};
		// the angle of the wall, with `left` and `right` turned into
		// degrees through the walls it starts from (see Inferring direction
		// and side in plans-schema.md); not normalized, so a wall turning
		// `right` twice from 90 degrees has 270
		angle direction{};
		// the side of `from` the wall starts on, as given or inferred;
		// nothing without `from`, and for a wall on the line of `from`
		std::optional<wall_side> side{};
		// the wall lies on the line of `from`: their directions differ by
		// 0 or 180 degrees
		bool collinear{};

		bool operator==(wall_link const&) const = default;
	};

	struct wall_references {
		// one link for every wall, by the index of the wall
		std::vector<wall_link> links{};
		// the indexes of every wall, with each wall after the one it starts
		// from; the walls placed by their coordinates keep their order
		// otherwise, so the order is the declared one, when nothing starts
		// from a wall declared later
		std::vector<size_t> order{};

		bool operator==(wall_references const&) const = default;
	};

	// Follows the `from` of every wall: finds the wall it names, its
	// direction and the side of the wall it starts from, and an order to
	// place the walls in. Throws wall_cycle_error for walls starting from
	// one another in a cycle, and wall_reference_error for a `from` naming
	// no wall or a `left` or `right` direction without `from`.
	wall_references resolve_wall_references(std::vector<wall> const& walls);
}  // namespace plans
