// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <cstddef>
#include <optional>
#include <pyxel/gfx/animation.hpp>
#include <pyxel/gfx/loaded_model.hpp>
#include <pyxel/gfx/loaded_object.hpp>
#include <vector>

// The runtime of one placement of a model: the storage of its active
// objects, the transitions they run and the signals going along the wires
// of the model (see Order within a tick and Startup phase in
// docs/model-interactions.md).
//
// The signals go on a tick of their own: a change crosses one wire per
// tick, and the actions and the update expressions of the light sources
// are taken on it, too. The transitions follow the clock of the viewer, as
// it comes in update(), so they move smoothly between the ticks.
namespace pyxel::gfx::interactions {
	class animator {
	public:
		// the time between two ticks, in seconds
		static constexpr double tick = 1.0 / 20;
		// the ticks of the startup phase; a chain of wires longer than this
		// gets its signal on the clock
		static constexpr unsigned burst = 5;
		// the ticks update() takes at most, however long the frame was; the
		// rest of the time is dropped, so a stalled frame does not bring a
		// flood of ticks after it
		static constexpr unsigned ticks_per_update = 5;

		// Starts the placement over: every object settled in its starting
		// state, with the default values of its storage, no transitions and
		// no signals or requests on their way. The storage may be changed,
		// for example restored from a kept one, before start().
		void reset(loaded_model const& model);

		// The startup phase: `burst` ticks with no clock, the first one
		// sending the value of every output slot and variable along its
		// wires, with every transition immediate.
		void start(loaded_model const& model);

		// Advances the transitions by `seconds`, and takes every tick that
		// passed since the last one. Returns true, if any channel of the
		// storage changed, so the placement needs to be drawn again.
		bool update(loaded_model const& model, double seconds);

		// Requests an action of the object, an index into its actions or
		// default_interaction, taken on the next tick from the state the
		// object is in by then; with no such edge, it changes nothing.
		void act(size_t object, std::ptrdiff_t action);
		// Requests the state of the object, taken on the next tick as an
		// action leading to it would be.
		void go_to(size_t object, size_t state);
		// Sets an input slot or a variable of the object, as the
		// application does; the next tick takes it as a value arriving at
		// the slot. Output slots, values of another type and indices out of
		// range are ignored. Returns true, if the value changed.
		bool set_slot(loaded_model const& model, size_t object, size_t slot, slot_value const& value);

		// one per model.objects
		std::vector<interactions::storage> const& storage() const noexcept { return storage_; }
		std::vector<interactions::storage>& storage() noexcept { return storage_; }

	private:
		struct request {
			size_t object{};
			// an action, or a state, if empty
			std::optional<std::ptrdiff_t> action{};
			size_t state{};
		};

		// a change of an output slot or a variable, for its wires
		struct signal {
			size_t object{};
			size_t slot{};
			slot_value value{};
		};

		// one tick (see Order within a tick); the transitions advance in
		// update(), not here
		void run_tick(loaded_model const& model);
		void deliver(loaded_model const& model);
		void take_requests(loaded_model const& model);
		void update_lights(loaded_model const& model);
		void register_changes(loaded_model const& model);
		// every output slot and variable, as if it had just changed
		void register_all(loaded_model const& model);
		// the channels of the object take their future values, if the
		// transitions are immediate
		void settle(size_t object);
		void remember_slots();

		std::vector<interactions::storage> storage_{};
		// one per storage_, the transition each object runs
		std::vector<animation> animations_{};
		// one per storage_: the future value of the intensity factor of a
		// light source
		std::vector<std::optional<double>> light_targets_{};
		// one per storage_: the slots as the last tick left them
		std::vector<std::vector<slot_value>> slots_at_tick_{};
		std::vector<request> requests_{};
		std::vector<signal> signals_{};
		double since_tick_{};
		bool immediate_{};
		bool changed_{};
	};
}  // namespace pyxel::gfx::interactions
