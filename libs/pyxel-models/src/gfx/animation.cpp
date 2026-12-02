// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <algorithm>
#include <array>
#include <cstddef>
#include <pyxel/gfx/animation.hpp>
#include <pyxel/math/cubic_bezier.hpp>
#include <type_traits>
#include <utility>
#include <variant>

namespace pyxel::gfx::interactions {
	namespace {
		template <typename T>
		T mix(T const& from, T const& to, double t) noexcept {
			if constexpr (std::is_same_v<T, double>)
				return from + (to - from) * t;
			else if constexpr (std::is_same_v<T, offset>)
				return lerp(from, to, t);
			else
				return T{from + (to - from) * t};
		}

		struct mix_transformation {
			double t{};

			translate_axis operator()(translate_axis const& from, translate_axis const& to) const noexcept {
				return {.on = to.on, .by = mix(from.by, to.by, t)};
			}
			translate_all operator()(translate_all const& from, translate_all const& to) const noexcept {
				return {.by = mix(from.by, to.by, t)};
			}
			rotate_axis operator()(rotate_axis const& from, rotate_axis const& to) const noexcept {
				return {.around = to.around, .by = mix(from.by, to.by, t)};
			}
			rotate_all operator()(rotate_all const& from, rotate_all const& to) const noexcept {
				return {.x = mix(from.x, to.x, t), .y = mix(from.y, to.y, t), .z = mix(from.z, to.z, t)};
			}
			scale_axis operator()(scale_axis const& from, scale_axis const& to) const noexcept {
				return {.along = to.along, .by = mix(from.by, to.by, t)};
			}
			scale_all operator()(scale_all const& from, scale_all const& to) const noexcept {
				return {.x = mix(from.x, to.x, t), .y = mix(from.y, to.y, t), .z = mix(from.z, to.z, t)};
			}
		};

		struct mix_slot {
			double t{};

			bool operator()(bool from, bool to) const noexcept { return t < 1.0 ? from : to; }
			template <typename Tag>
			tagged_double<Tag> operator()(tagged_double<Tag> from, tagged_double<Tag> to) const noexcept {
				return {mix(from.value, to.value, t)};
			}
			angle operator()(angle from, angle to) const noexcept { return mix(from, to, t); }
			length operator()(length from, length to) const noexcept { return mix(from, to, t); }
			offset operator()(offset const& from, offset const& to) const noexcept { return mix(from, to, t); }
		};

		// visits both values, if they hold the same alternative
		template <typename Visitor, typename Variant>
		Variant mix_variant(Visitor const& visitor, Variant const& from, Variant const& to, double t) {
			if (from.index() != to.index()) return t < 1.0 ? from : to;
			return std::visit(
			    [&](auto const& lhs) -> Variant {
				    using T = std::remove_cvref_t<decltype(lhs)>;
				    return visitor(lhs, std::get<T>(to));
			    },
			    from);
		}

		// in the order of interactions::easing
		constexpr std::array<math::cubic_bezier, 5> timing_functions{
		    math::cubic_bezier{0.25, 0.1, 0.25, 1.0},  // ease
		    math::cubic_bezier{0.42, 0.0, 1.0, 1.0},   // ease-in
		    math::cubic_bezier{0.0, 0.0, 0.58, 1.0},   // ease-out
		    math::cubic_bezier{0.42, 0.0, 0.58, 1.0},  // ease-in-out
		    math::cubic_bezier{0.0, 0.0, 1.0, 1.0},    // linear
		};

		double end_of(timing const& transition) noexcept {
			return std::max(transition.delay, 0.0) + std::max(transition.duration, 0.0);
		}
	}  // namespace

	double eased(easing function, double x) noexcept {
		auto const index = static_cast<size_t>(std::to_underlying(function));
		if (index >= timing_functions.size()) return std::clamp(x, 0.0, 1.0);
		return timing_functions[index](x);
	}

	double timing_input(timing const& transition, double elapsed) noexcept {
		auto const since = elapsed - std::max(transition.delay, 0.0);
		if (transition.duration <= 0.0) return since >= 0.0 ? 1.0 : 0.0;
		return std::clamp(since / transition.duration, 0.0, 1.0);
	}

	group_transformation interpolate(group_transformation const& from,
	                                 group_transformation const& to,
	                                 double t) noexcept {
		return mix_variant(mix_transformation{t}, from, to, t);
	}

	slot_value interpolate(slot_value const& from, slot_value const& to, double t) noexcept {
		return mix_variant(mix_slot{t}, from, to, t);
	}

	void animation::to_state(loaded_object const& object, storage& storage, size_t state) {
		if (state >= object.states.size()) return;
		auto const& values = object.states[state].values;

		reset_change();
		storage.state = state;

		auto& current = storage.channels.groups;
		for (size_t group = 0; group < object.groups.size() && group < values.groups.size(); ++group) {
			auto const& channels = object.groups[group];
			auto const& future = values.groups[group];
			if (current.size() <= group) current.resize(group + 1);
			auto& now = current[group];
			if (now.size() < future.size()) {
				// a channel with no value yet starts from its default one
				for (auto index = now.size(); index < future.size(); ++index)
					now.push_back(index < channels.channels.size() ? default_of(channels.channels[index])
					                                               : future[index]);
			}

			for (size_t channel = 0; channel < future.size(); ++channel) {
				if (now[channel] == future[channel]) continue;
				groups_.push_back(
				    {.group = group,
				     .channel = channel,
				     .from = now[channel],
				     .to = future[channel],
				     .transition = channel < channels.transitions.size() ? channels.transitions[channel] : timing{}});
			}
		}

		for (size_t index = 0; index < object.slot_channels.size() && index < values.slots.size(); ++index) {
			auto const& channel = object.slot_channels[index];
			if (channel.slot >= storage.slots.size()) continue;
			// the state comes last, and takes the slot over from a wire
			drop_wired(channel.slot);
			auto const& now = storage.slots[channel.slot];
			if (now == values.slots[index]) continue;
			slots_.push_back(
			    {.slot = channel.slot, .from = now, .to = values.slots[index], .transition = channel.transition});
		}

		start(storage);
	}

	void animation::to_light(loaded_object const& object, storage& storage, double factor) {
		reset_change();
		auto const now = storage.light.value_or(1.0);
		if (now != factor) light_ = light_track{.from = now, .to = factor, .transition = object.light};
		start(storage);
	}

	void animation::to_wired(loaded_object const& object, storage& storage, size_t slot, slot_value const& value) {
		if (slot >= storage.slots.size() || storage.slots[slot].index() != value.index()) return;

		// the wire comes last, and takes the slot over from the state
		drop_wired(slot);
		std::erase_if(slots_, [slot](slot_track const& track) { return track.slot == slot; });

		auto& now = storage.slots[slot];
		if (now == value) return;
		auto const transition = slot < object.slot_transitions.size() ? object.slot_transitions[slot] : timing{};
		if (end_of(transition) < zero_duration) {
			now = value;
			return;
		}
		wired_.push_back({.track = {.slot = slot, .from = now, .to = value, .transition = transition}});
	}

	bool animation::advance(storage& storage, double seconds) {
		if (!running()) return false;
		auto const step = std::max(seconds, 0.0);

		for (auto& [track, elapsed] : wired_) {
			elapsed += step;
			auto const t = eased(track.transition.easing, timing_input(track.transition, elapsed));
			storage.slots[track.slot] =
			    elapsed >= end_of(track.transition) ? track.to : interpolate(track.from, track.to, t);
		}
		std::erase_if(wired_, [](wired_track const& wired) { return wired.elapsed >= end_of(wired.track.transition); });

		if (duration_ <= 0) return true;

		elapsed_ += step;
		if (elapsed_ >= duration_) {
			finish(storage);
			return true;
		}

		storage.progress = elapsed_ / duration_;
		write(storage);
		return true;
	}

	void animation::complete(storage& storage) {
		for (auto const& wired : wired_)
			storage.slots[wired.track.slot] = wired.track.to;
		wired_.clear();
		if (duration_ > 0) finish(storage);
	}

	void animation::reset() noexcept {
		reset_change();
		wired_.clear();
	}

	void animation::reset_change() noexcept {
		groups_.clear();
		slots_.clear();
		light_.reset();
		duration_ = 0;
		elapsed_ = 0;
	}

	void animation::drop_wired(size_t slot) {
		std::erase_if(wired_, [slot](wired_track const& wired) { return wired.track.slot == slot; });
	}

	void animation::start(storage& storage) {
		double duration = 0;
		for (auto const& track : groups_)
			duration = std::max(duration, end_of(track.transition));
		for (auto const& track : slots_)
			duration = std::max(duration, end_of(track.transition));
		if (light_) duration = std::max(duration, end_of(light_->transition));

		if (duration < zero_duration) {
			finish(storage);
			return;
		}

		duration_ = duration;
		elapsed_ = 0;
		storage.progress = 0;
	}

	void animation::write(storage& storage) const {
		for (auto const& track : groups_) {
			auto const t = eased(track.transition.easing, timing_input(track.transition, elapsed_));
			storage.channels.groups[track.group][track.channel] = interpolate(track.from, track.to, t);
		}
		for (auto const& track : slots_) {
			auto const t = eased(track.transition.easing, timing_input(track.transition, elapsed_));
			storage.slots[track.slot] = interpolate(track.from, track.to, t);
		}
		if (light_) {
			auto const t = eased(light_->transition.easing, timing_input(light_->transition, elapsed_));
			storage.light = light_->from + (light_->to - light_->from) * t;
		}
	}

	void animation::finish(storage& storage) {
		for (auto const& track : groups_)
			storage.channels.groups[track.group][track.channel] = track.to;
		for (auto const& track : slots_)
			storage.slots[track.slot] = track.to;
		if (light_) storage.light = light_->to;
		storage.progress = 1;
		reset_change();
	}
}  // namespace pyxel::gfx::interactions
