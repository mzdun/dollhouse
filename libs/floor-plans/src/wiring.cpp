// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <algorithm>
#include <format>
#include <optional>
#include <plans/wiring.hpp>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

namespace plans {
	namespace {
		namespace ia = pyxel::gfx::interactions;

		std::string_view name_of(ia::slot_type type) noexcept {
			switch (type) {
				case ia::slot_type::floating:
					return "float";
				case ia::slot_type::factor:
					return "factor";
				case ia::slot_type::boolean:
					return "boolean";
				case ia::slot_type::angle:
					return "angle";
				case ia::slot_type::length:
					return "length";
				case ia::slot_type::offset:
					return "offset";
			}
			return "unknown";
		}

		bool sends(ia::slot const& slot) noexcept { return slot.direction != ia::direction::input; }
		bool receives(ia::slot const& slot) noexcept { return slot.direction != ia::direction::output; }

		std::optional<size_t> find_slot(ia::loaded_object const& object, std::string_view name) {
			auto const it = std::ranges::find(object.slots, name, &ia::slot::name);
			if (it == object.slots.end()) return std::nullopt;
			return static_cast<size_t>(it - object.slots.begin());
		}

		// `<node>/<object>.<slot>`, as the project would write it
		std::string reference(std::string_view node, std::string_view object, std::string_view slot) {
			return std::format("{}/{}.{}", node, object, slot);
		}

		class resolver {
		public:
			resolver(resolved_wire& result) : result_{result} {}

			void warn(location const& where, std::string message) {
				result_.diagnostics.push_back(
				    {.level = severity::warning, .where = where, .message = std::move(message)});
			}

			void add(wire_link const& link) {
				if (std::ranges::find(result_.links, link) == result_.links.end()) result_.links.push_back(link);
			}

			// the object of one side of the wire, or a warning
			std::optional<size_t> object_of(pyxel::gfx::loaded_model const& model,
			                                std::string_view node,
			                                slot_name const& side,
			                                location const& where) {
				if (side.object.empty()) {
					auto const first = first_active_object(model);
					if (!first) warn(where, std::format("the model of `{}` has no active objects to wire", node));
					return first;
				}
				auto const found = find_active_object(model, side.object);
				if (!found) warn(where, std::format("the model of `{}` has no active object `{}`", node, side.object));
				return found;
			}

		private:
			resolved_wire& result_;
		};
	}  // namespace

	std::optional<size_t> first_active_object(pyxel::gfx::loaded_model const& model) {
		std::optional<size_t> result{};
		auto const key = [&](size_t index) {
			auto const& object = model.objects[index].object;
			// the least name, the light first, the one declared first
			return std::tuple{std::string_view{object.name}, object.kind != ia::object_kind::light, index};
		};
		for (size_t index = 0; index < model.objects.size(); ++index) {
			if (!result || key(index) < key(*result)) result = index;
		}
		return result;
	}

	std::optional<size_t> find_active_object(pyxel::gfx::loaded_model const& model, std::string_view name) {
		std::optional<size_t> result{};
		for (size_t index = 0; index < model.objects.size(); ++index) {
			auto const& object = model.objects[index].object;
			if (object.name != name) continue;
			if (object.kind == ia::object_kind::light) return index;
			if (!result) result = index;
		}
		return result;
	}

	resolved_wire resolve_wire(wire const& wire,
	                           std::string_view node,
	                           pyxel::gfx::loaded_model const& source,
	                           wire_target const& target,
	                           pyxel::gfx::loaded_model const& receiver) {
		resolved_wire result{};
		resolver wiring{result};

		auto const from = wiring.object_of(source, node, wire.output, wire.where);
		auto const to = wiring.object_of(receiver, target.node, target.input, target.where);
		if (!from || !to) return result;

		auto const& output = source.objects[*from].object;
		auto const& input = receiver.objects[*to].object;

		// automatic wiring: every output slot of the object, to the input
		// slot of the same name and type, if the other object has one
		if (!wire.output.slot) {
			if (target.input.slot) {
				wiring.warn(target.where,
				            std::format("`{}` wires every slot of `{}`, so it cannot name the slot `{}` of `{}`", node,
				                        output.name, *target.input.slot, target.node));
				return result;
			}
			for (size_t slot = 0; slot < output.slots.size(); ++slot) {
				if (!sends(output.slots[slot])) continue;
				auto const other = find_slot(input, output.slots[slot].name);
				if (!other || !receives(input.slots[*other]) || input.slots[*other].type != output.slots[slot].type)
					continue;
				wiring.add({.output_object = *from, .output_slot = slot, .input_object = *to, .input_slot = *other});
			}
			if (result.links.empty()) {
				wiring.warn(target.where, std::format("no slot of `{}/{}` fits a slot of `{}/{}`", node, output.name,
				                                      target.node, input.name));
			}
			return result;
		}

		auto const& output_name = *wire.output.slot;
		auto const out_slot = find_slot(output, output_name);
		if (!out_slot) {
			wiring.warn(wire.where, std::format("`{}/{}` has no slot `{}`", node, output.name, output_name));
			return result;
		}
		if (!sends(output.slots[*out_slot])) {
			wiring.warn(wire.where, std::format("`{}` is an input slot, which sends nothing along a wire",
			                                    reference(node, output.name, output_name)));
			return result;
		}

		// a reference with no slot takes the slot of the same name
		auto const& input_name = target.input.slot.value_or(output_name);
		auto const in_slot = find_slot(input, input_name);
		if (!in_slot) {
			wiring.warn(target.where, std::format("`{}/{}` has no slot `{}`", target.node, input.name, input_name));
			return result;
		}
		if (!receives(input.slots[*in_slot])) {
			wiring.warn(target.where, std::format("`{}` is an output slot, which takes nothing from a wire",
			                                      reference(target.node, input.name, input_name)));
			return result;
		}
		auto const sent = output.slots[*out_slot].type;
		auto const taken = input.slots[*in_slot].type;
		if (sent != taken) {
			wiring.warn(target.where, std::format("`{}` is a {} slot, but `{}` is a {} one",
			                                      reference(node, output.name, output_name), name_of(sent),
			                                      reference(target.node, input.name, input_name), name_of(taken)));
			return result;
		}
		wiring.add({.output_object = *from, .output_slot = *out_slot, .input_object = *to, .input_slot = *in_slot});
		return result;
	}
}  // namespace plans
