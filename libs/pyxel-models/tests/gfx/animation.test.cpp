// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gtest/gtest.h>
#include <pyxel/gfx/animation.hpp>
#include <pyxel/gfx/loaded_object.hpp>
#include <variant>
#include <vector>

namespace pyxel::gfx::interactions::testing {
	namespace {
		// a door turning over 200 ms, with a switch-like output slot set
		// once 100 ms have passed
		loaded_object door() {
			return load(geo_active_object{
			    .name = "door",
			    .slots = {slot{"open", slot_type::boolean, direction::output},
			              slot{"amount", slot_type::factor, direction::output}},
			    .states = {state("closed"), state("opened")
			                                    .transform("hinge", channel::rotate_y(rad(2.0)))
			                                    .set("open", true)
			                                    .set("amount", factor_t{1.0})},
			    .actions = {{"Open", "closed", "opened"}, {"Close", "opened", "closed"}},
			    .transitions = transitions{}
			                       .for_group("hinge", "rotate.y 200ms linear")
			                       .for_slot("open", "0s 100ms")
			                       .for_slot("amount", "100ms linear 100ms"),
			});
		}

		double hinge(storage const& storage) { return std::get<rotate_axis>(storage.channels.groups[0][0]).by.count(); }

		bool open(storage const& storage) { return std::get<bool>(storage.slots[0]); }
		double amount(storage const& storage) { return std::get<factor_t>(storage.slots[1]).value; }
	}  // namespace

	TEST(gfx_animation, timing_input) {
		timing const delayed{.easing = easing::ease, .duration = 2.0, .delay = 1.0};
		EXPECT_EQ(timing_input(delayed, 0.5), 0.0);
		EXPECT_EQ(timing_input(delayed, 2.0), 0.5);
		EXPECT_EQ(timing_input(delayed, 4.0), 1.0);

		timing const jump{.delay = 1.0};
		EXPECT_EQ(timing_input(jump, 0.5), 0.0);
		EXPECT_EQ(timing_input(jump, 1.0), 1.0);
	}

	TEST(gfx_animation, easings_follow_their_curves) {
		EXPECT_EQ(eased(easing::linear, 0.25), 0.25);
		EXPECT_NEAR(eased(easing::ease, 0.5), 0.8024033877399112, 1e-6);
		EXPECT_NEAR(eased(easing::ease_in_out, 0.5), 0.5, 1e-6);
		EXPECT_LT(eased(easing::ease_in, 0.5), 0.5);
		EXPECT_GT(eased(easing::ease_out, 0.5), 0.5);
		EXPECT_EQ(eased(easing::ease, -1.0), 0.0);
		EXPECT_EQ(eased(easing::ease, 2.0), 1.0);
	}

	TEST(gfx_animation, interpolates_channels) {
		EXPECT_EQ(interpolate(channel::translate(math::meters_f{0.0}), channel::translate(math::meters_f{2.0}), 0.5),
		          group_transformation{channel::translate(math::meters_f{1.0})});
		EXPECT_EQ(interpolate(channel::scale(1, 1, 1), channel::scale(3, 1, 0), 0.5),
		          group_transformation{channel::scale(2, 1, 0.5)});
		EXPECT_EQ(interpolate(slot_value{false}, slot_value{true}, 0.99), slot_value{false});
		EXPECT_EQ(interpolate(slot_value{false}, slot_value{true}, 1.0), slot_value{true});
		EXPECT_EQ(interpolate(slot_value{floating_t{-1}}, slot_value{floating_t{1}}, 0.75),
		          slot_value{floating_t{0.5}});
	}

	TEST(gfx_animation, plays_a_state_change_back) {
		auto const object = door();
		auto storage = object.storage;
		animation anim{};

		anim.to_state(object, storage, 1);
		ASSERT_TRUE(anim.running());
		EXPECT_DOUBLE_EQ(anim.duration(), 0.2);
		EXPECT_EQ(storage.state, 1u);
		EXPECT_EQ(storage.progress, 0.0);
		EXPECT_EQ(hinge(storage), 0.0);

		EXPECT_TRUE(anim.advance(storage, 0.05));
		EXPECT_DOUBLE_EQ(storage.progress, 0.25);
		EXPECT_DOUBLE_EQ(hinge(storage), 0.5);
		EXPECT_FALSE(open(storage));
		EXPECT_EQ(amount(storage), 0.0);

		EXPECT_TRUE(anim.advance(storage, 0.1));
		EXPECT_DOUBLE_EQ(hinge(storage), 1.5);
		EXPECT_TRUE(open(storage));
		EXPECT_NEAR(amount(storage), 0.5, 1e-12);

		EXPECT_TRUE(anim.advance(storage, 0.1));
		EXPECT_FALSE(anim.running());
		EXPECT_EQ(storage.progress, 1.0);
		EXPECT_EQ(hinge(storage), 2.0);
		EXPECT_EQ(amount(storage), 1.0);

		EXPECT_FALSE(anim.advance(storage, 0.1));
	}

	TEST(gfx_animation, interrupted_change_turns_back_from_where_it_is) {
		auto const object = door();
		auto storage = object.storage;
		animation anim{};

		anim.to_state(object, storage, 1);
		anim.advance(storage, 0.05);
		anim.to_state(object, storage, 0);
		EXPECT_EQ(storage.state, 0u);
		EXPECT_EQ(storage.progress, 0.0);
		EXPECT_DOUBLE_EQ(hinge(storage), 0.5);

		anim.advance(storage, 0.1);
		EXPECT_DOUBLE_EQ(hinge(storage), 0.25);
		anim.advance(storage, 0.1);
		EXPECT_FALSE(anim.running());
		EXPECT_EQ(hinge(storage), 0.0);
	}

	TEST(gfx_animation, settled_state_changes_nothing) {
		auto const object = door();
		auto storage = object.storage;
		animation anim{};

		anim.to_state(object, storage, 0);
		EXPECT_FALSE(anim.running());
		EXPECT_EQ(storage, object.storage);

		anim.to_state(object, storage, 7);
		EXPECT_EQ(storage, object.storage);
	}

	TEST(gfx_animation, fades_a_light) {
		auto const object = load(light_active_object{.name = "lamp", .light = "100ms linear"});
		auto storage = object.storage;
		animation anim{};

		anim.to_light(object, storage, 0.0);
		ASSERT_TRUE(anim.running());
		anim.advance(storage, 0.025);
		EXPECT_DOUBLE_EQ(*storage.light, 0.75);
		anim.advance(storage, 0.1);
		EXPECT_EQ(*storage.light, 0.0);
		EXPECT_FALSE(anim.running());
	}

	TEST(gfx_animation, light_with_no_transition_jumps) {
		auto const object = load(light_active_object{.name = "lamp"});
		auto storage = object.storage;
		animation anim{};

		anim.to_light(object, storage, 0.5);
		EXPECT_FALSE(anim.running());
		EXPECT_EQ(*storage.light, 0.5);
	}
}  // namespace pyxel::gfx::interactions::testing
