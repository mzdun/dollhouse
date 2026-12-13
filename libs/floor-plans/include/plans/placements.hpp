// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <plans/blueprint.hpp>
#include <plans/floor_layout.hpp>
#include <pyxel/math/glm.hpp>
#include <string>
#include <vector>

namespace plans {
	// The matrix of a `transform` list (see Transforms in plans-schema.md)
	// in the model space, in meters: each operation is applied on top of
	// the ones before it, `M = M1 · M2 · ...`. The plan's x stays X, its
	// y becomes Z and `vert` becomes Y; the translations are turned from
	// centimeters into meters, and the rotations, clockwise on the plan,
	// turn the other way around the axes of the model space. The axes of
	// one `rotate` are applied in the order of x, y and vert, as if each
	// of them was an operation of its own.
	glm::mat4 matrix_of(transform_list const& steps);

	// An external model placed in the house: a node of the project, or one
	// synthesized for an opening with a model.
	struct placement {
		// of the node or the opening; empty for one without a name
		std::string name{};
		location where{};
		// the name of the model, in the models of the blueprint
		std::string model{};
		// where the model is drawn, in the model space of the house, in
		// meters, with the setup of the model applied first
		glm::mat4 matrix{1.0f};

		bool operator==(placement const&) const = default;
	};

	// The models of the openings, in the order of the walls and of their
	// openings, placed as Openings, doors and windows in plans-schema.md
	// has it: in the middle of the opening, on the line of the wall and
	// raised by the elevation of the opening, with +X of the model along the
	// wall and +Z towards its right side; for the left side, turned around
	// by 180 degrees, and for an opening to the right, mirrored along X.
	// The openings naming a model the blueprint does not have are left out.
	std::vector<placement> opening_placements(blueprint const& project, floor_layout const& layout);
}  // namespace plans
