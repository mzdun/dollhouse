// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <cstddef>
#include <optional>
#include <pyxel/gfx/animation.hpp>
#include <pyxel/gfx/loaded_model.hpp>
#include <pyxel/gfx/loaded_object.hpp>
#include <span>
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
	// A slot of an active object of the model.
	struct slot_ref {
		size_t object{};  // into loaded_model::objects
		size_t slot{};    // into loaded_object::slots of that object

		bool operator==(slot_ref const&) const = default;
	};

	// The size of the startup phase of the model.
	struct burst_plan {
		// at least one, so the ticks take the restored slots
		unsigned ticks{1};
		// one slot of every cycle the lines ran into, where the hare and
		// the tortoise first met on it, in the order of the lines
		std::vector<slot_ref> cycles{};

		bool operator==(burst_plan const&) const = default;
	};

	// Sizes the startup phase to the wires of the model (see Startup phase),
	// as the longest of the lines the signals take: one from every output
	// slot and variable with wires, as the first tick sends all of them. A
	// line goes on greedily, from each slot to the one of its wires with the
	// longest way on after it, a wire back into the slots already on the
	// way taken before any other, as a cycle never ends. The hare (two hops a step) and the
	// tortoise (one hop a step) run along it: a line the hare runs to the
	// end of is as long as its hops, one where they meet, as many steps as
	// it took them, and the slot they met at goes to the cycles.
	burst_plan plan_burst(loaded_model const& model);

	class animator {
	public:
		// the time between two ticks, in seconds
		static constexpr double tick = 1.0 / 20;
		// the ticks update() takes at most, however long the frame was; the
		// rest of the time is dropped, so a stalled frame does not bring a
		// flood of ticks after it
		static constexpr unsigned ticks_per_update = 5;

		// Starts the placement over: every object settled in its starting
		// state, with the default values of its storage, no transitions and
		// no signals or requests on their way. The storage may be changed,
		// for example restored from a kept one, before start().
		void reset(loaded_model const& model);

		// The startup phase: the ticks of plan_burst(), with no clock, the
		// first one sending the value of every output slot and variable
		// along its wires, with every transition immediate. Returns the
		// plan it took; a signal still on its way after it, as in a cycle,
		// goes on on the clock.
		burst_plan start(loaded_model const& model);

		// Advances the transitions by `seconds`, and takes every tick that
		// passed since the last one. Returns true, if any channel of the
		// storage changed, so the placement needs to be drawn again.
		bool update(loaded_model const& model, double seconds);

		// The two halves of update(), for a clock shared with other
		// placements (see circuit): advance() moves the transitions by
		// `seconds`, step() takes one tick. Each returns true, if any
		// channel of the storage changed.
		bool advance(loaded_model const& model, double seconds);
		bool step(loaded_model const& model);

		// A change of an output slot or a variable, for its wires.
		struct signal {
			size_t object{};
			size_t slot{};
			slot_value value{};

			bool operator==(signal const&) const = default;
		};

		// The changes the last tick registered, which the wires of the
		// model deliver in the next one; wires from outside the model take
		// them from here, by receive() on the other side.
		std::vector<signal> const& sent() const noexcept { return signals_; }

		// A value arriving along a wire from outside the model at an input
		// slot or a variable of the object, taken in the wires step of the
		// next tick, after the wires of the model, as any other signal: an
		// input slot takes it at once, a variable moves to it with its
		// transition. Indices out of range, output slots and values of
		// another type are ignored, when the tick comes.
		void receive(size_t object, size_t slot, slot_value value);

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

		// one tick (see Order within a tick); the transitions advance in
		// update(), not here
		void run_tick(loaded_model const& model);
		void deliver(loaded_model const& model);
		// one signal arriving at a slot of the object
		void apply(loaded_model const& model, size_t object, size_t slot, slot_value const& value);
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
		// the signals from outside the model, for the next tick
		std::vector<signal> received_{};
		double since_tick_{};
		bool immediate_{};
		bool changed_{};
	};

	// A wire of the application between two placements: an output slot or a
	// variable of an object of one, to an input slot or a variable of an
	// object of the other; the placements, as the circuit has them.
	struct placed_wire {
		size_t output_placement{};
		slot_ref output{};
		size_t input_placement{};
		slot_ref input{};

		bool operator==(placed_wire const&) const = default;
	};

	// The placements of a scene on one clock, and the wires between them
	// (see Wiring in the specification): each tick, every placement takes
	// its tick, and the changes it registers go along the wires leaving
	// it, to arrive at the other side in the next tick, as along the wires
	// of a model, so a change crosses one wire per tick wherever it goes.
	class circuit {
	public:
		// Advances the transitions of every placement by `seconds`, and takes
		// every tick that passed since the last one, at most
		// animator::ticks_per_update, as animator::update() does. One model
		// and one animator per placement; a placement with no model, as one
		// not loaded yet, is skipped, with the wires to and from it. Returns
		// true, if any channel of any storage changed.
		bool update(std::span<loaded_model const* const> models,
		            std::span<animator> animators,
		            std::span<placed_wire const> wires,
		            double seconds);

		// The current value of the output of the wire, sent along it, as
		// the startup phase sends every output: for a wire connected after
		// both placements started.
		static void send_current(std::span<animator> animators, placed_wire const& wire);

	private:
		double since_tick_{};
	};
}  // namespace pyxel::gfx::interactions
