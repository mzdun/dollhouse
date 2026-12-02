// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <pyxel/gfx/animator.hpp>
#include <string_view>
#include <utility>
#include <variant>

using namespace std::literals;

namespace pyxel::gfx::interactions {
	namespace {
		// the value of the slot of the name, if it has the type T
		template <typename T>
		T slot_of(loaded_object const& object, storage const& storage, std::string_view name, T def) {
			for (size_t index = 0; index < object.slots.size() && index < storage.slots.size(); ++index) {
				if (object.slots[index].name != name) continue;
				if (auto const* value = std::get_if<T>(&storage.slots[index])) return *value;
				break;
			}
			return def;
		}

		// the update expression of a light source, `enabled ? intensity : 0`
		double light_intensity(loaded_object const& object, storage const& storage) {
			if (!slot_of(object, storage, "enabled"sv, true)) return 0.0;
			return slot_of(object, storage, "intensity"sv, factor_t{1.0}).value;
		}

		bool sends(slot const& declared) noexcept { return declared.direction != direction::input; }
	}  // namespace

	void animator::reset(loaded_model const& model) {
		storage_.clear();
		storage_.reserve(model.objects.size());
		for (auto const& object : model.objects)
			storage_.push_back(object.object.storage);
		animations_.assign(storage_.size(), {});
		light_targets_.assign(storage_.size(), std::nullopt);
		slots_at_tick_.clear();
		requests_.clear();
		signals_.clear();
		since_tick_ = 0;
		immediate_ = false;
		changed_ = false;
	}

	void animator::start(loaded_model const& model) {
		if (storage_.size() != model.objects.size()) reset(model);

		// the storage may have been restored since reset(): the light
		// sources take the intensity factor of their slots at once
		for (size_t index = 0; index < storage_.size(); ++index) {
			auto const& object = model.objects[index].object;
			animations_[index].reset();
			if (object.kind != object_kind::light) continue;
			storage_[index].light = light_intensity(object, storage_[index]);
			light_targets_[index] = storage_[index].light;
		}

		signals_.clear();
		remember_slots();
		register_all(model);

		immediate_ = true;
		for (unsigned index = 0; index < burst; ++index)
			run_tick(model);
		immediate_ = false;
		since_tick_ = 0;
	}

	bool animator::update(loaded_model const& model, double seconds) {
		if (storage_.size() != model.objects.size()) return false;
		changed_ = false;

		for (size_t index = 0; index < animations_.size(); ++index)
			changed_ = animations_[index].advance(storage_[index], seconds) || changed_;

		since_tick_ += seconds > 0 ? seconds : 0.0;
		unsigned taken = 0;
		while (since_tick_ >= tick) {
			if (taken == ticks_per_update) {
				since_tick_ = 0;
				break;
			}
			since_tick_ -= tick;
			++taken;
			run_tick(model);
		}

		return changed_;
	}

	void animator::act(size_t object, std::ptrdiff_t action) {
		if (object >= storage_.size()) return;
		requests_.push_back({.object = object, .action = action});
	}

	void animator::go_to(size_t object, size_t state) {
		if (object >= storage_.size()) return;
		requests_.push_back({.object = object, .state = state});
	}

	bool animator::set_slot(loaded_model const& model, size_t object, size_t slot, slot_value const& value) {
		if (object >= storage_.size() || object >= model.objects.size() || slot >= storage_[object].slots.size())
			return false;
		auto const& declared = model.objects[object].object.slots;
		// only the states set an output slot
		if (slot >= declared.size() || declared[slot].direction == direction::output) return false;
		auto& current = storage_[object].slots[slot];
		if (current == value || current.index() != value.index()) return false;
		current = value;
		return true;
	}

	void animator::run_tick(loaded_model const& model) {
		if (slots_at_tick_.size() != storage_.size()) remember_slots();
		deliver(model);
		take_requests(model);
		update_lights(model);
		register_changes(model);
		remember_slots();
	}

	void animator::deliver(loaded_model const& model) {
		auto const signals = std::move(signals_);
		signals_.clear();
		// in the order the changes were registered: by object, then by
		// slot, so the last of several signals to one slot is always the
		// same one
		for (auto const& [object, slot, value] : signals) {
			if (object >= model.objects.size()) continue;
			for (auto const& wire : model.objects[object].object.wires) {
				if (wire.from != slot || wire.object >= storage_.size()) continue;
				auto& target = storage_[wire.object].slots;
				if (wire.slot >= target.size() || target[wire.slot].index() != value.index()) continue;
				target[wire.slot] = value;
			}
		}
	}
	void animator::take_requests(loaded_model const& model) {
		auto const requests = std::move(requests_);
		requests_.clear();
		for (auto const& request : requests) {
			auto const& object = model.objects[request.object].object;
			auto& storage = storage_[request.object];
			if (!storage.state || *storage.state >= object.states.size()) continue;

			auto state = request.state;
			if (request.action) {
				// a state with no actions has no edges; during a transition,
				// the state is already the target, so the edge from it turns
				// back
				auto const& machine = object.states[*storage.state].machine;
				auto const edge = machine.find(*request.action);
				if (edge == machine.end()) continue;
				state = edge->second;
			} else if (state == *storage.state || state >= object.states.size()) {
				continue;
			}

			animations_[request.object].to_state(object, storage, state);
			settle(request.object);
			changed_ = true;
		}
	}

	void animator::update_lights(loaded_model const& model) {
		for (size_t index = 0; index < storage_.size(); ++index) {
			auto const& object = model.objects[index].object;
			if (object.kind != object_kind::light) continue;

			auto& storage = storage_[index];
			auto const factor = light_intensity(object, storage);
			if (light_targets_[index] == factor) continue;
			light_targets_[index] = factor;
			animations_[index].to_light(object, storage, factor);
			settle(index);
			changed_ = true;
		}
	}

	void animator::register_changes(loaded_model const& model) {
		for (size_t index = 0; index < storage_.size(); ++index) {
			auto const& object = model.objects[index].object;
			auto const& slots = storage_[index].slots;
			auto const& before = slots_at_tick_[index];
			for (size_t slot = 0; slot < slots.size() && slot < object.slots.size(); ++slot) {
				if (!sends(object.slots[slot])) continue;
				if (slot < before.size() && before[slot] == slots[slot]) continue;
				signals_.push_back({.object = index, .slot = slot, .value = slots[slot]});
			}
		}
	}

	void animator::register_all(loaded_model const& model) {
		for (size_t index = 0; index < storage_.size(); ++index) {
			auto const& object = model.objects[index].object;
			auto const& slots = storage_[index].slots;
			for (size_t slot = 0; slot < slots.size() && slot < object.slots.size(); ++slot) {
				if (sends(object.slots[slot]))
					signals_.push_back({.object = index, .slot = slot, .value = slots[slot]});
			}
		}
	}

	void animator::settle(size_t object) {
		auto& animation = animations_[object];
		if (immediate_ && animation.running()) animation.advance(storage_[object], animation.duration());
	}

	void animator::remember_slots() {
		slots_at_tick_.resize(storage_.size());
		for (size_t index = 0; index < storage_.size(); ++index)
			slots_at_tick_[index] = storage_[index].slots;
	}
}  // namespace pyxel::gfx::interactions
