// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gtest/gtest.h>
#include <cstddef>
#include <pyxel/gfx/animator.hpp>
#include <pyxel/gfx/loaded_model.hpp>
#include <pyxel/gfx/loaded_object.hpp>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace pyxel::gfx::interactions::testing {
	namespace {
		using strings = std::vector<std::string>;

		enum : size_t { switch_index, relay_index, bulb_index };

		// a switch wired to a relay, which passes the signal on to a bulb
		// fading in and out over 100 ms: a chain of two wires
		loaded_model chain() {
			active_objects const objects{
			    geo_active_object{
			        .name = "switch",
			        .slots = {slot{"enabled", slot_type::boolean, direction::output}},
			        .states = {state("switched-off"), state("switched-on").set("enabled", true)},
			        .actions = {{"Turn on", "switched-off", "switched-on"},
			                    {"Turn off", "switched-on", "switched-off"}},
			        .wires = {{"enabled", "relay"}},
			    },
			    geo_active_object{
			        .name = "relay",
			        .slots = {slot{"enabled", slot_type::boolean, direction::variable}},
			        .wires = {{"", "bulb"}},
			    },
			    light_active_object{.name = "bulb", .light = "100ms linear"},
			};

			loaded_model model{};
			for (auto& object : load(objects, strings{"bulb"}))
				model.objects.push_back({.object = std::move(object)});
			return model;
		}

		loaded_model model_of(active_objects const& objects, strings const& lights = {}) {
			loaded_model model{};
			for (auto& object : load(objects, lights))
				model.objects.push_back({.object = std::move(object)});
			return model;
		}

		// a boolean variable passing what it gets on along its wires
		geo_active_object relay(std::string const& name, std::vector<wire> wires) {
			return {
			    .name = name,
			    .slots = {slot{"enabled", slot_type::boolean, direction::variable}},
			    .wires = std::move(wires),
			};
		}

		geo_active_object button(std::vector<wire> wires) {
			return {
			    .name = "button",
			    .slots = {slot{"enabled", slot_type::boolean, direction::output}},
			    .wires = std::move(wires),
			};
		}

		bool enabled(animator const& runtime, size_t object) {
			return std::get<bool>(runtime.storage()[object].slots[0]);
		}

		double light(animator const& runtime) { return runtime.storage()[bulb_index].light.value_or(-1.0); }

		size_t state(animator const& runtime) { return runtime.storage()[switch_index].state.value_or(99); }

		// one tick, with nothing left over
		bool tick(animator& runtime, loaded_model const& model) { return runtime.update(model, animator::tick); }
	}  // namespace

	TEST(gfx_animator, startup_turns_the_bulb_off) {
		auto const model = chain();
		animator runtime{};
		runtime.reset(model);
		ASSERT_EQ(runtime.storage().size(), 3u);
		EXPECT_TRUE(enabled(runtime, bulb_index));
		EXPECT_EQ(light(runtime), 1.0);

		// the switch sends `false` at once, with no fade
		runtime.start(model);
		EXPECT_FALSE(enabled(runtime, relay_index));
		EXPECT_FALSE(enabled(runtime, bulb_index));
		EXPECT_EQ(light(runtime), 0.0);
	}

	TEST(gfx_animator, startup_restores_a_switch_left_on) {
		auto const model = chain();
		animator runtime{};
		runtime.reset(model);
		runtime.storage()[switch_index].state = 1;
		runtime.storage()[switch_index].slots[0] = true;

		runtime.start(model);
		EXPECT_TRUE(enabled(runtime, bulb_index));
		EXPECT_EQ(light(runtime), 1.0);
	}

	TEST(gfx_animator, one_wire_per_tick) {
		auto const model = chain();
		animator runtime{};
		runtime.reset(model);
		runtime.start(model);

		// the action waits for the tick
		runtime.act(switch_index, default_interaction);
		EXPECT_FALSE(runtime.update(model, animator::tick / 2));
		EXPECT_EQ(state(runtime), 0u);

		EXPECT_TRUE(runtime.update(model, animator::tick / 2));
		EXPECT_EQ(state(runtime), 1u);
		EXPECT_TRUE(enabled(runtime, switch_index));
		EXPECT_FALSE(enabled(runtime, relay_index));

		tick(runtime, model);
		EXPECT_TRUE(enabled(runtime, relay_index));
		EXPECT_FALSE(enabled(runtime, bulb_index));

		// the bulb gets the signal, and starts fading in
		EXPECT_TRUE(tick(runtime, model));
		EXPECT_TRUE(enabled(runtime, bulb_index));
		EXPECT_EQ(light(runtime), 0.0);

		// the fade follows the clock, not the ticks
		EXPECT_TRUE(runtime.update(model, 0.025));
		EXPECT_DOUBLE_EQ(light(runtime), 0.25);
		runtime.update(model, 0.1);
		EXPECT_EQ(light(runtime), 1.0);
	}

	TEST(gfx_animator, actions_are_taken_from_the_state_on_the_tick) {
		auto const model = chain();
		animator runtime{};
		runtime.reset(model);
		runtime.start(model);

		// on, then off again, within one tick
		runtime.act(switch_index, default_interaction);
		runtime.act(switch_index, default_interaction);
		tick(runtime, model);
		EXPECT_EQ(state(runtime), 0u);
		EXPECT_FALSE(enabled(runtime, switch_index));

		// no such edge in the state: "Turn off" in switched-off
		runtime.act(switch_index, 1);
		tick(runtime, model);
		EXPECT_EQ(state(runtime), 0u);

		runtime.go_to(switch_index, 1);
		tick(runtime, model);
		EXPECT_EQ(state(runtime), 1u);

		// out of range
		runtime.act(7, default_interaction);
		runtime.go_to(switch_index, 7);
		tick(runtime, model);
		EXPECT_EQ(state(runtime), 1u);
	}

	TEST(gfx_animator, a_long_frame_takes_a_few_ticks) {
		auto const model = chain();
		animator runtime{};
		runtime.reset(model);
		runtime.start(model);

		runtime.act(switch_index, default_interaction);
		runtime.update(model, 10.0);
		EXPECT_TRUE(enabled(runtime, bulb_index));

		// the rest of the frame is dropped: the fade starts with the next
		// frame
		EXPECT_EQ(light(runtime), 0.0);
		runtime.update(model, 0.05);
		EXPECT_DOUBLE_EQ(light(runtime), 0.5);
	}

	TEST(gfx_animator, set_slot) {
		auto const model = chain();
		animator runtime{};
		runtime.reset(model);
		runtime.start(model);

		// a variable sends what it is given on
		EXPECT_TRUE(runtime.set_slot(model, relay_index, 0, true));
		EXPECT_FALSE(runtime.set_slot(model, relay_index, 0, true));
		tick(runtime, model);
		EXPECT_FALSE(enabled(runtime, bulb_index));
		tick(runtime, model);
		EXPECT_TRUE(enabled(runtime, bulb_index));
		runtime.update(model, 1.0);
		EXPECT_EQ(light(runtime), 1.0);

		// an input of a light source changes its intensity
		EXPECT_TRUE(runtime.set_slot(model, bulb_index, 1, factor_t{0.5}));
		tick(runtime, model);
		runtime.update(model, 1.0);
		EXPECT_EQ(light(runtime), 0.5);

		// only the states set an output slot; the type must match
		EXPECT_FALSE(runtime.set_slot(model, switch_index, 0, true));
		EXPECT_FALSE(runtime.set_slot(model, relay_index, 0, factor_t{0.5}));
		EXPECT_FALSE(runtime.set_slot(model, relay_index, 5, false));
		EXPECT_FALSE(runtime.set_slot(model, 7, 0, false));
	}

	TEST(gfx_animator, a_wired_variable_moves_with_its_transition) {
		// the relay passes the signal on a second after it gets it
		auto model = chain();
		model.objects[relay_index].object = load(geo_active_object{
		    .name = "relay",
		    .slots = {slot{"enabled", slot_type::boolean, direction::variable}},
		    .transitions = transitions{}.for_slot("enabled", "0s 1s"),
		});
		model.objects[relay_index].object.wires = {{.from = 0, .object = bulb_index, .slot = 0}};

		animator runtime{};
		runtime.reset(model);
		runtime.start(model);
		// the startup takes no time
		EXPECT_FALSE(enabled(runtime, relay_index));
		EXPECT_FALSE(enabled(runtime, bulb_index));

		runtime.act(switch_index, default_interaction);
		tick(runtime, model);
		tick(runtime, model);
		EXPECT_TRUE(enabled(runtime, switch_index));
		EXPECT_FALSE(enabled(runtime, relay_index));

		runtime.update(model, 0.9);
		EXPECT_FALSE(enabled(runtime, relay_index));
		EXPECT_FALSE(enabled(runtime, bulb_index));

		// the slot changes on the clock, and the change goes on with the
		// ticks after it
		runtime.update(model, 0.2);
		EXPECT_TRUE(enabled(runtime, relay_index));
		tick(runtime, model);
		tick(runtime, model);
		EXPECT_TRUE(enabled(runtime, bulb_index));
	}

	TEST(gfx_animator, a_state_takes_a_variable_over_from_a_wire) {
		auto model = chain();
		model.objects[relay_index].object = load(geo_active_object{
		    .name = "relay",
		    .slots = {slot{"enabled", slot_type::boolean, direction::variable}},
		    .states = {interactions::state("high").set("enabled", true), interactions::state("low")},
		    .transitions = transitions{}.for_slot("enabled", "0s 1s"),
		});

		animator runtime{};
		runtime.reset(model);
		EXPECT_TRUE(enabled(runtime, relay_index));
		// the switch, off, wins over the starting state at once
		runtime.start(model);
		EXPECT_FALSE(enabled(runtime, relay_index));

		runtime.act(switch_index, default_interaction);
		tick(runtime, model);
		tick(runtime, model);

		// the wire would set it in a second, the state leaves it as it is
		runtime.go_to(relay_index, 1);
		tick(runtime, model);
		runtime.update(model, 2.0);
		EXPECT_FALSE(enabled(runtime, relay_index));
	}

	// ---- plan_burst ------------------------------------------------------

	namespace {
		// a wall switch, in one placement, and a bulb, in another
		loaded_model wall_switch() {
			return model_of({geo_active_object{
			    .name = "switch",
			    .slots = {slot{"enabled", slot_type::boolean, direction::output}},
			    .states = {interactions::state("switched-off"),
			               interactions::state("switched-on").set("enabled", true)},
			    .actions = {{"Turn on", "switched-off", "switched-on"}, {"Turn off", "switched-on", "switched-off"}},
			}});
		}

		loaded_model ceiling_lamp() { return model_of({}, strings{"bulb"}); }

		// the switch of placement 0 to the bulb of placement 1
		placed_wire const switch_to_bulb{
		    .output_placement = 0,
		    .output = {.object = 0, .slot = 0},
		    .input_placement = 1,
		    .input = {.object = 0, .slot = 0},
		};

		struct house {
			loaded_model switch_model{wall_switch()};
			loaded_model lamp_model{ceiling_lamp()};
			std::vector<loaded_model const*> models{&switch_model, &lamp_model};
			std::vector<animator> animators{2};
			std::vector<placed_wire> wires{switch_to_bulb};
			circuit clock{};

			house() {
				for (size_t index = 0; index < animators.size(); ++index) {
					animators[index].reset(*models[index]);
					animators[index].start(*models[index]);
				}
			}

			bool tick() { return clock.update(models, animators, wires, animator::tick); }
			bool lamp_enabled() const { return enabled(animators[1], 0); }
		};
	}  // namespace

	TEST(gfx_circuit, one_wire_per_tick_between_placements) {
		house home{};
		// the switch, off, tells the bulb, on by default
		circuit::send_current(home.animators, switch_to_bulb);
		home.tick();
		ASSERT_FALSE(home.lamp_enabled());

		// the switch turns on in this tick, the bulb in the next
		home.animators[0].act(0, default_interaction);
		EXPECT_TRUE(home.tick());
		EXPECT_TRUE(enabled(home.animators[0], 0));
		EXPECT_EQ(home.animators[0].sent().size(), 1u);
		EXPECT_FALSE(home.lamp_enabled());
		home.tick();
		EXPECT_TRUE(home.lamp_enabled());

		home.animators[0].act(0, default_interaction);
		home.tick();
		EXPECT_FALSE(enabled(home.animators[0], 0));
		EXPECT_TRUE(home.lamp_enabled());
		home.tick();
		EXPECT_FALSE(home.lamp_enabled());
	}

	TEST(gfx_circuit, send_current) {
		house home{};
		// the switch is off, the bulb has not heard of it yet
		circuit::send_current(home.animators, switch_to_bulb);
		EXPECT_TRUE(home.lamp_enabled());
		home.tick();
		EXPECT_FALSE(home.lamp_enabled());

		// out of range: nothing
		circuit::send_current(home.animators, {.output_placement = 5});
		circuit::send_current(home.animators, {.output = {.object = 3}, .input_placement = 1});
	}

	TEST(gfx_circuit, placements_not_loaded_are_skipped) {
		house home{};
		home.models[1] = nullptr;
		home.animators[0].act(0, default_interaction);
		home.tick();
		home.tick();
		EXPECT_TRUE(enabled(home.animators[0], 0));
		// the bulb neither ticked nor took the signal
		EXPECT_TRUE(home.animators[1].sent().empty());
	}

	TEST(gfx_circuit, half_a_tick_waits) {
		house home{};
		home.animators[0].act(0, default_interaction);
		EXPECT_FALSE(home.clock.update(home.models, home.animators, home.wires, animator::tick / 2));
		EXPECT_FALSE(enabled(home.animators[0], 0));
		EXPECT_TRUE(home.clock.update(home.models, home.animators, home.wires, animator::tick / 2));
		EXPECT_TRUE(enabled(home.animators[0], 0));
	}

	TEST(gfx_animator, receive_ignores_what_does_not_fit) {
		auto const model = wall_switch();
		animator runtime{};
		runtime.reset(model);
		runtime.start(model);
		// an output slot, a value of another type, indices out of range
		runtime.receive(0, 0, true);
		runtime.receive(0, 0, factor_t{0.5});
		runtime.receive(0, 7, true);
		runtime.receive(4, 0, true);
		runtime.step(model);
		EXPECT_FALSE(enabled(runtime, 0));
	}

	TEST(gfx_animator, plan_follows_the_longest_line) {
		// switch -> relay -> bulb
		EXPECT_EQ(plan_burst(chain()), (burst_plan{.ticks = 2}));

		// with no wires, one tick takes the restored slots
		EXPECT_EQ(plan_burst(model_of({button({})})), (burst_plan{.ticks = 1}));
		EXPECT_EQ(plan_burst(loaded_model{}), (burst_plan{.ticks = 1}));

		// the button reaches the bulb at once, and through three relays
		auto const fork = model_of(
		    {
		        button({{"", "first"}, {"", "bulb"}}),
		        relay("first", {{"", "second"}}),
		        relay("second", {{"", "bulb"}}),
		    },
		    strings{"bulb"});
		EXPECT_EQ(plan_burst(fork), (burst_plan{.ticks = 3}));
	}

	TEST(gfx_animator, plan_finds_the_cycles) {
		// a <-> b: the hare and the tortoise meet where they started, after
		// two steps
		auto const ring = model_of({relay("a", {{"", "b"}}), relay("b", {{"", "a"}, {"", "bulb"}})}, strings{"bulb"});
		EXPECT_EQ(plan_burst(ring), (burst_plan{.ticks = 2, .cycles = {{.object = 0, .slot = 0}}}));

		// the line from the button runs into the same cycle, and they
		// meet on b; the lines of a and b find it again
		auto const lead_in = model_of(
		    {button({{"", "a"}}), relay("a", {{"", "b"}}), relay("b", {{"", "a"}, {"", "bulb"}})}, strings{"bulb"});
		EXPECT_EQ(plan_burst(lead_in), (burst_plan{.ticks = 2, .cycles = {{.object = 2, .slot = 0}}}));

		// the wire back wins over the one coming to an end, whichever
		// comes first
		auto const tie = model_of({relay("a", {{"", "b"}}), relay("b", {{"", "bulb"}, {"", "a"}})}, strings{"bulb"});
		EXPECT_EQ(plan_burst(tie), (burst_plan{.ticks = 2, .cycles = {{.object = 0, .slot = 0}}}));

		// a variable wired to itself
		auto const loop = model_of({relay("self", {{"", "self"}})});
		EXPECT_EQ(plan_burst(loop), (burst_plan{.ticks = 1, .cycles = {{.object = 0, .slot = 0}}}));

		// the startup phase takes the plan, and a cycle stops it, as there
		// is nothing in it to change
		animator runtime{};
		runtime.reset(ring);
		EXPECT_EQ(runtime.start(ring), plan_burst(ring));
	}
}  // namespace pyxel::gfx::interactions::testing
