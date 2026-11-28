// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <pyxel/gfx/interactions.hpp>
#include <utility>
#include <variant>

namespace pyxel::gfx::interactions {
	state& state::transform(group_name const& group, group_transformation const& change) {
		groups[group].push_back(change);
		return *this;
	}

	state& state::transform(group_name const& group, std::span<group_transformation const> changes) {
		auto& list = groups[group];
		list.insert(list.end(), changes.begin(), changes.end());
		return *this;
	}

	slot_value retagged(slot_value const& value, slot_type type) noexcept {
		auto const* floating = std::get_if<floating_t>(&value);
		auto const* factor = std::get_if<factor_t>(&value);
		if (!floating && !factor) return value;
		auto const number = floating ? floating->value : factor->value;
		if (type == slot_type::factor) return factor_t{number};
		if (type == slot_type::floating) return floating_t{number};
		return value;
	}

	state& state::set(slot_name const& slot, slot_value const& value) {
		slots[slot].push_back({.set = value});
		return *this;
	}

	transitions& transitions::for_all(transition rule) {
		defaults = std::move(rule);
		return *this;
	}

	transitions& transitions::for_group(group_name group, transition rule) {
		groups.insert_or_assign(std::move(group), std::move(rule));
		return *this;
	}

	transitions& transitions::for_slot(slot_name slot, transition rule) {
		slots.insert_or_assign(std::move(slot), std::move(rule));
		return *this;
	}
}  // namespace pyxel::gfx::interactions
