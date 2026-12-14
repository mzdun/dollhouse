// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gtest/gtest.h>
#include <optional>
#include <plans/wiring.hpp>
#include <string>
#include <utility>
#include <vector>

namespace plans::testing {
	namespace {
		namespace ia = pyxel::gfx::interactions;

		// "switch": `enabled` and `intensity` out, `mode` in; "dimmer", a
		// second object, with a `level` variable
		pyxel::gfx::loaded_model switches() {
			pyxel::gfx::loaded_model model{.nodes = {{.name = ""}}};
			ia::geo_active_object const toggle{
			    .name = "switch",
			    .slots = {{"enabled", ia::slot_type::boolean, ia::direction::output},
			              {"intensity", ia::slot_type::factor, ia::direction::output},
			              {"mode", ia::slot_type::boolean, ia::direction::input}},
			};
			ia::geo_active_object const dimmer{
			    .name = "dimmer",
			    .slots = {{"level", ia::slot_type::factor, ia::direction::variable}},
			};
			model.resolve(ia::load({toggle, dimmer}, {}));
			return model;
		}

		// a light source "bulb", with its `enabled` and `intensity` inputs
		pyxel::gfx::loaded_model lamp() {
			pyxel::gfx::loaded_model model{
			    .nodes = {{.name = ""}, {.parent = 0, .name = "bulb", .lights = {0}}},
			    .lights = {{.name = "bulb", .node = 1}},
			};
			std::vector<std::string> const names{"bulb"};
			model.resolve(ia::load({}, names));
			return model;
		}

		wire wire_from(std::string object, std::optional<std::string> slot = std::nullopt) {
			return {.output = {.object = std::move(object), .slot = std::move(slot)}, .where = {.line = 1}};
		}

		wire_target to(std::string node, std::string object = {}, std::optional<std::string> slot = std::nullopt) {
			return {.node = std::move(node),
			        .input = {.object = std::move(object), .slot = std::move(slot)},
			        .where = {.line = 2}};
		}

		resolved_wire resolve(wire const& from, wire_target const& target) {
			return resolve_wire(from, "wall", switches(), target, lamp());
		}

		size_t line_of(resolved_wire const& result) {
			return result.diagnostics.empty() ? 0 : result.diagnostics.front().where.line;
		}
	}  // namespace

	TEST(wiring, first_active_object) {
		// "dimmer" before "switch"
		EXPECT_EQ(first_active_object(switches()), 1u);
		EXPECT_EQ(first_active_object(lamp()), 0u);
		EXPECT_EQ(first_active_object(pyxel::gfx::loaded_model{}), std::nullopt);

		// of two objects with the least name, the one declared first
		pyxel::gfx::loaded_model twins{};
		twins.resolve(ia::load({ia::geo_active_object{.name = "b"}, ia::geo_active_object{.name = "a"},
		                        ia::geo_active_object{.name = "a"}},
		                       {}));
		EXPECT_EQ(first_active_object(twins), 1u);
		EXPECT_EQ(find_active_object(twins, "a"), 1u);
		EXPECT_EQ(find_active_object(twins, "c"), std::nullopt);
	}

	TEST(wiring, full_form) {
		auto const result = resolve(wire_from("switch", "enabled"), to("lamp", "bulb", "enabled"));
		EXPECT_TRUE(result.diagnostics.empty());
		EXPECT_EQ(result.links, (std::vector<wire_link>{{.output_object = 0, .output_slot = 0, .input_slot = 0}}));
	}

	TEST(wiring, the_reference_takes_the_slot_of_the_same_name) {
		// "lamp/.": the first object, here the bulb, and its `intensity`
		auto const result = resolve(wire_from("switch", "intensity"), to("lamp"));
		EXPECT_TRUE(result.diagnostics.empty());
		EXPECT_EQ(result.links, (std::vector<wire_link>{{.output_object = 0, .output_slot = 1, .input_slot = 1}}));
	}

	TEST(wiring, automatic_wiring_connects_the_slots_of_the_same_name_and_type) {
		auto const result = resolve(wire_from("switch"), to("lamp", "bulb"));
		EXPECT_TRUE(result.diagnostics.empty());
		EXPECT_EQ(result.links, (std::vector<wire_link>{{.output_object = 0, .output_slot = 0, .input_slot = 0},
		                                                {.output_object = 0, .output_slot = 1, .input_slot = 1}}));
	}

	TEST(wiring, automatic_wiring_of_nothing) {
		// the first object of the switches is the dimmer, with no slot the
		// bulb has
		auto const result = resolve(wire_from(""), to("lamp"));
		EXPECT_TRUE(result.links.empty());
		ASSERT_EQ(result.diagnostics.size(), 1u);
		EXPECT_EQ(result.diagnostics[0].level, severity::warning);
		EXPECT_EQ(line_of(result), 2u);

		// an automatic key with a slot in its reference
		auto const named = resolve(wire_from("switch"), to("lamp", "bulb", "enabled"));
		EXPECT_TRUE(named.links.empty());
		EXPECT_EQ(line_of(named), 2u);
	}

	TEST(wiring, missing_objects_and_slots) {
		auto result = resolve(wire_from("fan", "enabled"), to("lamp"));
		EXPECT_TRUE(result.links.empty());
		EXPECT_EQ(line_of(result), 1u);

		result = resolve(wire_from("switch", "speed"), to("lamp"));
		EXPECT_TRUE(result.links.empty());
		EXPECT_EQ(line_of(result), 1u);

		result = resolve(wire_from("switch", "enabled"), to("lamp", "shade"));
		EXPECT_TRUE(result.links.empty());
		EXPECT_EQ(line_of(result), 2u);

		result = resolve(wire_from("switch", "enabled"), to("lamp", "bulb", "color"));
		EXPECT_TRUE(result.links.empty());
		EXPECT_EQ(line_of(result), 2u);

		// a model with no objects at all
		result =
		    resolve_wire(wire_from("switch", "enabled"), "wall", switches(), to("box"), pyxel::gfx::loaded_model{});
		EXPECT_TRUE(result.links.empty());
		EXPECT_EQ(line_of(result), 2u);
	}

	TEST(wiring, wrong_directions_and_types) {
		// an input slot sends nothing
		auto result = resolve(wire_from("switch", "mode"), to("lamp", "bulb", "enabled"));
		EXPECT_TRUE(result.links.empty());
		EXPECT_EQ(line_of(result), 1u);

		// an output slot takes nothing
		result = resolve_wire(wire_from("switch", "enabled"), "wall", switches(), to("other", "switch", "enabled"),
		                      switches());
		EXPECT_TRUE(result.links.empty());
		EXPECT_EQ(line_of(result), 2u);

		result = resolve(wire_from("switch", "intensity"), to("lamp", "bulb", "enabled"));
		EXPECT_TRUE(result.links.empty());
		ASSERT_EQ(result.diagnostics.size(), 1u);
		EXPECT_EQ(result.diagnostics[0].message,
		          "`wall/switch.intensity` is a factor slot, but `lamp/bulb.enabled` is a boolean one");
	}

	TEST(wiring, variables_stand_on_either_side) {
		auto result = resolve(wire_from("dimmer", "level"), to("lamp", "bulb", "intensity"));
		EXPECT_TRUE(result.diagnostics.empty());
		EXPECT_EQ(result.links, (std::vector<wire_link>{{.output_object = 1, .output_slot = 0, .input_slot = 1}}));

		result = resolve_wire(wire_from("switch", "intensity"), "wall", switches(), to("other", "dimmer", "level"),
		                      switches());
		EXPECT_TRUE(result.diagnostics.empty());
		EXPECT_EQ(result.links,
		          (std::vector<wire_link>{{.output_object = 0, .output_slot = 1, .input_object = 1, .input_slot = 0}}));
	}
}  // namespace plans::testing
