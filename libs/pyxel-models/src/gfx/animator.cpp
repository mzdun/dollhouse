// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <algorithm>
#include <optional>
#include <pyxel/gfx/animator.hpp>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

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

		// the slots of the model as one list, with the wires between them
		class wire_graph {
		public:
			explicit wire_graph(loaded_model const& model) {
				first_.reserve(model.objects.size());
				size_t count = 0;
				for (auto const& active : model.objects) {
					first_.push_back(count);
					count += active.object.slots.size();
				}
				next_.resize(count);
				for (size_t object = 0; object < model.objects.size(); ++object) {
					auto const& loaded = model.objects[object].object;
					for (auto const& wire : loaded.wires) {
						if (wire.from >= loaded.slots.size() || wire.object >= model.objects.size() ||
						    wire.slot >= model.objects[wire.object].object.slots.size())
							continue;
						next_[first_[object] + wire.from].push_back(first_[wire.object] + wire.slot);
					}
				}
			}

			size_t size() const noexcept { return next_.size(); }
			std::vector<size_t> const& wires_of(size_t node) const noexcept { return next_[node]; }

			slot_ref ref_of(size_t node) const noexcept {
				auto const it = std::ranges::upper_bound(first_, node);
				auto const object = static_cast<size_t>(it - first_.begin()) - 1;
				return {.object = object, .slot = node - first_[object]};
			}

		private:
			std::vector<size_t> first_{};
			std::vector<std::vector<size_t>> next_{};
		};

		// the greedy line: from every slot, the wire with the longest way on
		class greedy_lines {
		public:
			explicit greedy_lines(wire_graph const& graph)
			    : graph_{graph}, mark_(graph.size(), mark::new_one), depth_(graph.size()), next_(graph.size()) {
				for (size_t node = 0; node < graph.size(); ++node)
					visit(node);
			}

			std::optional<size_t> next(size_t node) const noexcept { return next_[node]; }

		private:
			enum class mark { new_one, on_the_way, done };

			// depth-first; a wire back to a slot on the way closes a cycle,
			// longer than any line coming to an end, so the line takes it
			void visit(size_t node) {
				if (mark_[node] != mark::new_one) return;
				mark_[node] = mark::on_the_way;
				for (auto const target : graph_.wires_of(node)) {
					visit(target);
					auto const depth = mark_[target] == mark::on_the_way ? cycle_ : depth_[target] + 1;
					if (next_[node] && depth <= depth_[node]) continue;
					depth_[node] = depth;
					next_[node] = target;
				}
				mark_[node] = mark::done;
			}

			wire_graph const& graph_;
			// longer than any line with no cycle, which has fewer hops than
			// there are slots
			size_t cycle_{graph_.size() + 1};
			std::vector<mark> mark_;
			std::vector<size_t> depth_;
			std::vector<std::optional<size_t>> next_;
		};

		struct line {
			size_t length{};
			std::optional<size_t> met_at{};
		};

		// Floyd's hare and tortoise along the greedy line from `start`
		line run_line(greedy_lines const& lines, size_t start) {
			auto tortoise = start;
			auto hare = start;
			size_t hops = 0;
			for (size_t steps = 1;; ++steps) {
				for (int leap = 0; leap < 2; ++leap) {
					auto const next = lines.next(hare);
					if (!next) return {.length = hops};
					hare = *next;
					++hops;
				}
				tortoise = *lines.next(tortoise);
				if (tortoise == hare) return {.length = steps, .met_at = hare};
			}
		}
	}  // namespace

	burst_plan plan_burst(loaded_model const& model) {
		wire_graph const graph{model};
		greedy_lines const lines{graph};

		burst_plan result{};
		std::vector<bool> on_cycle(graph.size(), false);
		for (size_t node = 0; node < graph.size(); ++node) {
			// only the output slots and the variables have wires
			if (graph.wires_of(node).empty()) continue;
			auto const [length, met_at] = run_line(lines, node);
			result.ticks = std::max(result.ticks, static_cast<unsigned>(length));
			if (!met_at || on_cycle[*met_at]) continue;

			// once per cycle, wherever the lines run into it
			auto at = *met_at;
			do {
				on_cycle[at] = true;
				at = *lines.next(at);
			} while (at != *met_at);
			result.cycles.push_back(graph.ref_of(*met_at));
		}
		return result;
	}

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
		received_.clear();
		since_tick_ = 0;
		immediate_ = false;
		changed_ = false;
	}

	burst_plan animator::start(loaded_model const& model) {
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

		auto plan = plan_burst(model);
		immediate_ = true;
		for (unsigned index = 0; index < plan.ticks; ++index)
			run_tick(model);
		immediate_ = false;
		since_tick_ = 0;
		return plan;
	}

	bool animator::advance(loaded_model const& model, double seconds) {
		if (storage_.size() != model.objects.size()) return false;
		auto changed = false;
		for (size_t index = 0; index < animations_.size(); ++index)
			changed = animations_[index].advance(storage_[index], seconds) || changed;
		return changed;
	}

	bool animator::step(loaded_model const& model) {
		if (storage_.size() != model.objects.size()) return false;
		changed_ = false;
		run_tick(model);
		return changed_;
	}

	void animator::receive(size_t object, size_t slot, slot_value value) {
		received_.push_back({.object = object, .slot = slot, .value = std::move(value)});
	}

	bool animator::update(loaded_model const& model, double seconds) {
		if (storage_.size() != model.objects.size()) return false;
		changed_ = advance(model, seconds);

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
				if (wire.from == slot) apply(model, wire.object, wire.slot, value);
			}
		}

		// the wires from outside the model come after its own
		auto const received = std::move(received_);
		received_.clear();
		for (auto const& [object, slot, value] : received)
			apply(model, object, slot, value);
	}

	void animator::apply(loaded_model const& model, size_t object, size_t slot, slot_value const& value) {
		if (object >= storage_.size() || object >= model.objects.size()) return;
		auto const& receiver = model.objects[object].object;
		auto& storage = storage_[object];
		auto& target = storage.slots;
		if (slot >= target.size() || target[slot].index() != value.index()) return;

		// an input slot takes the value at once, a variable moves to it with
		// the transition of its channel; only the states set an output slot
		auto const kind = slot < receiver.slots.size() ? receiver.slots[slot].direction : direction::input;
		if (kind == direction::output) return;
		if (kind != direction::variable) {
			target[slot] = value;
			return;
		}
		animations_[object].to_wired(receiver, storage, slot, value);
		settle(object);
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
		if (immediate_) animations_[object].complete(storage_[object]);
	}

	void animator::remember_slots() {
		slots_at_tick_.resize(storage_.size());
		for (size_t index = 0; index < storage_.size(); ++index)
			slots_at_tick_[index] = storage_[index].slots;
	}

	bool circuit::update(std::span<loaded_model const* const> models,
	                     std::span<animator> animators,
	                     std::span<placed_wire const> wires,
	                     double seconds) {
		auto const count = std::min(models.size(), animators.size());
		auto changed = false;
		for (size_t index = 0; index < count; ++index) {
			if (models[index]) changed = animators[index].advance(*models[index], seconds) || changed;
		}

		since_tick_ += seconds > 0 ? seconds : 0.0;
		unsigned taken = 0;
		while (since_tick_ >= animator::tick) {
			if (taken == animator::ticks_per_update) {
				since_tick_ = 0;
				break;
			}
			since_tick_ -= animator::tick;
			++taken;

			for (size_t index = 0; index < count; ++index) {
				if (models[index]) changed = animators[index].step(*models[index]) || changed;
			}
			// what the tick registered, for the next one on the other side
			for (auto const& wire : wires) {
				auto const from = wire.output_placement;
				auto const to = wire.input_placement;
				if (from >= count || to >= count || !models[from] || !models[to]) continue;
				for (auto const& [object, slot, value] : animators[from].sent()) {
					if (object == wire.output.object && slot == wire.output.slot)
						animators[to].receive(wire.input.object, wire.input.slot, value);
				}
			}
		}
		return changed;
	}

	void circuit::send_current(std::span<animator> animators, placed_wire const& wire) {
		if (wire.output_placement >= animators.size() || wire.input_placement >= animators.size()) return;
		auto const& storage = animators[wire.output_placement].storage();
		if (wire.output.object >= storage.size()) return;
		auto const& slots = storage[wire.output.object].slots;
		if (wire.output.slot >= slots.size()) return;
		animators[wire.input_placement].receive(wire.input.object, wire.input.slot, slots[wire.output.slot]);
	}
}  // namespace pyxel::gfx::interactions
