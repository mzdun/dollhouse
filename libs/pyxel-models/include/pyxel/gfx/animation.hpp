// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <cstddef>
#include <optional>
#include <pyxel/gfx/interactions.hpp>
#include <pyxel/gfx/loaded_object.hpp>
#include <pyxel/gfx/transition.hpp>
#include <vector>

// The runtime of a change of state (see Changing states in
// docs/model-interactions.md): the channels of one active object moving
// from their current values, kept in its storage, to their future values,
// over the ticks of the viewer.
namespace pyxel::gfx::interactions {
	// A change duration under this many seconds counts as zero: the
	// channels take their future values at once.
	inline constexpr double zero_duration = 1e-6;

	// The output of the timing function for the input `x`, clamped to
	// [0, 1], from the cubic-bezier() each function stands for (see
	// Transitions in docs/model-interactions.md).
	double eased(easing function, double x) noexcept;

	// The input of the timing function of a channel, `elapsed` seconds into
	// the change: clamp((elapsed - delay) / duration, 0, 1), or a jump from
	// 0 to 1 once the delay has passed, for a duration of zero.
	double timing_input(timing const& transition, double elapsed) noexcept;

	// The value between `from` and `to` the channel has at `t` from the
	// timing function: the one of a boolean jumps at 1, any other moves on
	// each of its numbers. Both values are expected to hold the same
	// alternative; when they do not, `to` is returned at 1 and `from`
	// before it.
	group_transformation interpolate(group_transformation const& from,
	                                 group_transformation const& to,
	                                 double t) noexcept;
	slot_value interpolate(slot_value const& from, slot_value const& to, double t) noexcept;

	// A transition of one active object, with the channels it moves. A
	// default-constructed one moves nothing.
	class animation {
	public:
		// Starts the transition to the state (see Starting a transition),
		// interrupting the one this animation runs: the state of `storage`
		// becomes `state`, and every channel away from the future value the
		// state gives it moves there from where it is now. With nothing to
		// move, or a change duration of zero, the channels take their future
		// values at once and the animation is not running. A state the
		// object does not have changes nothing.
		void to_state(loaded_object const& object, storage& storage, size_t state);

		// Starts the transition of the intensity factor of a light source to
		// `factor`, with the transition of the object's light, interrupting
		// the one this animation runs.
		void to_light(loaded_object const& object, storage& storage, double factor);

		// Advances the transition by `seconds`, writing the current values
		// of its channels and its progress into `storage`. At the end of the
		// change, every channel takes its future value exactly and the
		// animation stops. Returns true, if any channel was written.
		bool advance(storage& storage, double seconds);

		// Stops the transition where it is, leaving the storage alone.
		void reset() noexcept;

		bool running() const noexcept { return duration_ > 0; }
		// in seconds; zero, while not running
		double duration() const noexcept { return duration_; }

	private:
		// a group channel, at [group][channel] of channel_values::groups
		struct group_track {
			size_t group{};
			size_t channel{};
			group_transformation from{};
			group_transformation to{};
			timing transition{};
		};

		// a slot, at [slot] of storage::slots
		struct slot_track {
			size_t slot{};
			slot_value from{};
			slot_value to{};
			timing transition{};
		};

		struct light_track {
			double from{};
			double to{};
			timing transition{};
		};

		// the change duration from the tracks, then progress 0, or the
		// end of the change at once, if it is zero
		void start(storage& storage);
		// writes the values of the tracks at `elapsed_`
		void write(storage& storage) const;
		// every track at its future value, the tracks gone
		void finish(storage& storage);

		std::vector<group_track> groups_{};
		std::vector<slot_track> slots_{};
		std::optional<light_track> light_{};
		double duration_{};
		double elapsed_{};
	};
}  // namespace pyxel::gfx::interactions
