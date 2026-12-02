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
}  // namespace pyxel::gfx::interactions::testing
