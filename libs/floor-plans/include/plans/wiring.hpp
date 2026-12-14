// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <cstddef>
#include <optional>
#include <plans/diagnostics.hpp>
#include <plans/floor_plan.hpp>
#include <pyxel/gfx/loaded_model.hpp>
#include <string_view>
#include <vector>

// The wires of the project, between the active objects of two placed
// models (see Wiring objects together in plans-schema.md), resolved once
// both models are loaded.
namespace plans {
	// One connection of a wire: an output slot or a variable of an object
	// of the model with the wires, to an input slot or a variable of an
	// object of the other model, into loaded_model::objects and
	// loaded_object::slots of each.
	struct wire_link {
		size_t output_object{};
		size_t output_slot{};
		size_t input_object{};
		size_t input_slot{};

		bool operator==(wire_link const&) const = default;
	};

	struct resolved_wire {
		// each one once, in the order of the slots of the output object
		std::vector<wire_link> links{};
		// the warnings for what does not fit, at the wire or the reference;
		// the connections they are about are left out
		plans::diagnostics diagnostics{};

		bool operator==(resolved_wire const&) const = default;
	};

	// The first active object of the model, as First active object in
	// plans-schema.md finds it: the least name, the light before an active
	// object of the same name, the one declared first before the others.
	std::optional<size_t> first_active_object(pyxel::gfx::loaded_model const& model);

	// The object of the name, as a wire reaches it: the light source of
	// the name, or else the first object declared with it.
	std::optional<size_t> find_active_object(pyxel::gfx::loaded_model const& model, std::string_view name);

	// The connections of one reference of a wire, from `source`, the
	// model placed by the node `node`, which declares the wire, to
	// `receiver`, the model placed by the node the reference names. An
	// object or a slot either model does not have, a slot of the wrong
	// direction or type, and an automatic wiring that connects nothing are
	// warnings, as the project and the models disagree (see Wiring objects
	// together); what still fits is connected.
	resolved_wire resolve_wire(wire const& wire,
	                           std::string_view node,
	                           pyxel::gfx::loaded_model const& source,
	                           wire_target const& target,
	                           pyxel::gfx::loaded_model const& receiver);
}  // namespace plans
