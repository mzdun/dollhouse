// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <plans/diagnostics.hpp>
#include <plans/materials.hpp>
#include <plans/project.hpp>
#include <plans/values.hpp>
#include <string>
#include <variant>
#include <vector>

namespace plans {
	// --- transforms ---

	// The operations of a `transform` list (see Transforms in
	// plans-schema.md), with every form of them brought to their axes: the
	// plan's x and y, and the vertical axis. An axis not given is left
	// alone, that is a translation or a rotation by 0, or a scale by 1.
	struct translation {
		std::optional<length> x{};
		std::optional<length> y{};
		std::optional<length> vert{};

		bool operator==(translation const&) const = default;
	};

	struct rotation {
		std::optional<angle> x{};
		std::optional<angle> y{};
		std::optional<angle> vert{};

		bool operator==(rotation const&) const = default;
	};

	// factors
	struct scaling {
		std::optional<double> x{};
		std::optional<double> y{};
		std::optional<double> vert{};

		bool operator==(scaling const&) const = default;
	};

	using transform_step = std::variant<translation, rotation, scaling>;
	using transform_list = std::vector<transform_step>;

	// --- wires ---

	// One side of a wire, `<object>.<slot>` and its shorter forms (see
	// Wiring objects together in plans-schema.md).
	struct slot_name {
		// empty for the first active object of the model
		std::string object{};
		// nothing for the automatic wiring
		std::optional<std::string> slot{};

		bool operator==(slot_name const&) const = default;
	};

	// `<node>/<object>.<slot>` and its shorter forms
	struct wire_target {
		std::string node{};
		slot_name input{};
		location where{};

		bool operator==(wire_target const&) const = default;
	};

	// one key of `wires`, with every reference of its value
	struct wire {
		slot_name output{};
		std::vector<wire_target> inputs{};
		location where{};

		bool operator==(wire const&) const = default;
	};

	// --- walls ---

	enum class wall_side { left, right };

	// a line along a wall: its midline (`inner`), or its `left` or `right`
	// face; where the length of a wall is measured, and which line of a
	// wall starting from another wall is anchored at its `offset`
	enum class measurement_line { inner, left, right };

	// the `origin` of a wall starting from another wall
	struct wall_reference {
		std::string from{};
		// nothing to infer it from the directions
		std::optional<wall_side> side{};
		length offset{};
		// the line of the new wall placed at `offset` (see Starting from
		// another wall in plans-schema.md)
		measurement_line anchor{measurement_line::inner};

		bool operator==(wall_reference const&) const = default;
	};

	// see Openings, doors and windows in plans-schema.md
	struct opening {
		enum class direction { to_left, to_right };

		// empty for an opening without one
		std::string name{};
		location where{};
		length offset{};
		// nothing, if not given: `right` then, allowed only where both
		// sides give the same reference point
		std::optional<wall_side> measured_side{};
		// of the hole, in centimeters
		length width{};
		length height{};
		length elevation{};
		std::optional<std::string> model{};
		// the rest is used only with a `model`
		wall_side side{wall_side::right};
		direction opens{direction::to_left};
		std::optional<std::string> state{};
		std::vector<wire> wires{};

		bool operator==(opening const&) const = default;
	};

	// see Walls in plans-schema.md
	struct wall {
		// empty for a wall without one
		std::string name{};
		location where{};
		// `[<x>, <y>]` on the plan, or the wall it starts from
		std::variant<point_2d, wall_reference> origin{};
		// degrees on the plan, or `left` or `right` of the wall in `from`
		std::variant<angle, wall_side> direction{};
		plans::length length{};
		measurement_line measurement{measurement_line::inner};
		// nothing for the defaults
		std::optional<plans::length> width{};
		std::optional<plans::length> height{};
		plans::length elevation{};
		bool invisible{};
		std::vector<opening> openings{};

		bool operator==(wall const&) const = default;
	};

	// --- rooms ---

	// one entry of the `faces` of a room
	struct face_override {
		std::optional<std::string> material{};
		strip_override plinth{};
		strip_override molding{};

		bool operator==(face_override const&) const = default;
	};

	// see Rooms in plans-schema.md
	struct room {
		// empty for a room without one
		std::string name{};
		location where{};
		std::vector<std::string> touches{};
		std::vector<std::string> avoids{};
		// each falling back on the default `materials`
		face_materials materials{};
		strip_override plinth{};
		strip_override molding{};
		// by the name of the wall
		std::map<std::string, face_override, std::less<>> faces{};

		bool operator==(room const&) const = default;
	};

	// --- models and nodes ---

	// see External models in plans-schema.md
	struct model {
		std::string name{};
		location where{};
		resource file{};
		// the setup, acting on the model before the placing node; empty for
		// a model given as a path alone
		transform_list setup{};

		bool operator==(model const&) const = default;
	};

	// see Nodes in plans-schema.md
	struct node {
		// empty for a node without one
		std::string name{};
		location where{};
		// a top-level node only
		std::optional<std::string> room{};
		transform_list transform{};
		std::vector<node> children{};
		// the rest below the top level only
		std::optional<std::string> model{};
		std::optional<std::string> state{};
		std::vector<wire> wires{};

		bool operator==(node const&) const = default;
	};

	// The house as the project describes it, combined as Combining files in
	// plans-schema.md says, before the walls are placed on the plan.
	struct loaded_floor_plan {
		// in the combined order, which breaks the ties between overlapping
		// walls
		std::vector<wall> walls{};
		std::vector<room> rooms{};
		std::map<std::string, model, std::less<>> models{};
		// the top-level nodes
		std::vector<node> nodes{};
		// shared with the settings; never null after read_floor_plan()
		std::shared_ptr<material_library const> materials{};

		bool operator==(loaded_floor_plan const&) const = default;
	};

	// Reads the floor plan from a project read by read_project(), with the
	// materials from read_materials(). An entry the JSON Schema refuses for
	// its shape (a wall, an opening, a room, a model or a node, with its
	// children) is left out, and an optional property of a wrong shape is
	// skipped, as if it was not there; both are left for verify_project()
	// to report.
	loaded_floor_plan read_floor_plan(project const& project, std::shared_ptr<material_library const> materials);
}  // namespace plans
