// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <algorithm>
#include <cmath>
#include <functional>
#include <map>
#include <pyxel/input/bindings.hpp>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace pyxel::input {
	namespace {
		template <class... Ts>
		struct overloaded : Ts... {
			using Ts::operator()...;
		};

		constexpr std::size_t index_of(mouse_button button) noexcept { return static_cast<std::size_t>(button); }

		constexpr bool is_trigger(gamepad_axis axis) noexcept {
			return axis == gamepad_axis::left_trigger || axis == gamepad_axis::right_trigger;
		}

		// the part of a motion going `move`'s way, never negative; +Y is down
		float along(float dx, float dy, mouse_move move) noexcept {
			switch (move) {
				case mouse_move::left:
					return std::max(-dx, 0.0f);
				case mouse_move::right:
					return std::max(dx, 0.0f);
				case mouse_move::up:
					return std::max(-dy, 0.0f);
				case mouse_move::down:
					return std::max(dy, 0.0f);
			}
			return 0.0f;
		}

		float along(float dx, float dy, mouse_look look) noexcept {
			switch (look) {
				case mouse_look::left:
					return along(dx, dy, mouse_move::left);
				case mouse_look::right:
					return along(dx, dy, mouse_move::right);
				case mouse_look::up:
					return along(dx, dy, mouse_move::up);
				case mouse_look::down:
					return along(dx, dy, mouse_move::down);
			}
			return 0.0f;
		}

		// the wheel has +Y away from the user, so up is +Y
		float along(float dx, float dy, mouse_wheel turn) noexcept {
			switch (turn) {
				case mouse_wheel::left:
					return std::max(-dx, 0.0f);
				case mouse_wheel::right:
					return std::max(dx, 0.0f);
				case mouse_wheel::up:
					return std::max(dy, 0.0f);
				case mouse_wheel::down:
					return std::max(-dy, 0.0f);
			}
			return 0.0f;
		}

		float past_dead_zone(float value, float dead_zone) noexcept {
			if (value <= dead_zone) return 0.0f;
			return std::min((value - dead_zone) / (1.0f - dead_zone), 1.0f);
		}

		template <typename Listener>
		void add_to(std::map<std::string, std::vector<Listener>, std::less<>>& listeners,
		            std::string_view name,
		            Listener listener) {
			auto it = listeners.find(name);
			if (it == listeners.end()) it = listeners.emplace(std::string{name}, std::vector<Listener>{}).first;
			it->second.push_back(std::move(listener));
		}
	}  // namespace

	void bindings::add_listener(action_command const& command, action_listener listener) {
		add_to(action_listeners_, command.name, std::move(listener));
	}

	void bindings::add_listener(axis_command const& command, axis_listener listener) {
		add_to(axis_listeners_, command.name, std::move(listener));
	}

	void bindings::handle(app::event const& event) {
		std::visit(
		    overloaded{
		        [this](app::window_focus_lost const&) { release_all(); },
		        [this](app::key_pressed const& ev) {
			        keys_.insert(ev.key);
			        if (!ev.repeat) press(ev.key, ev.modifiers);
		        },
		        [this](app::key_released const& ev) { keys_.erase(ev.key); },
		        [this](app::mouse_button_pressed const& ev) {
			        auto const index = index_of(ev.button);
			        if (index >= mouse_buttons) return;
			        mouse_held_[index] = true;
			        press(ev.button, modifier::none);
			        // a fourth click in a row makes another double click
			        if (ev.clicks > 1 && ev.clicks % 2 == 0) press(mouse_double_click{ev.button}, modifier::none);
		        },
		        [this](app::mouse_button_released const& ev) {
			        auto const index = index_of(ev.button);
			        if (index < mouse_buttons) mouse_held_[index] = false;
		        },
		        [this](app::mouse_moved const& ev) {
			        mouse_.dx += ev.dx;
			        mouse_.dy += ev.dy;
			        if (mouse_locked_) {
				        look_.dx += ev.dx;
				        look_.dy += ev.dy;
			        }
			        for (std::size_t index = 0; index < mouse_buttons; ++index) {
				        if (!mouse_held_[index]) continue;
				        drags_[index].dx += ev.dx;
				        drags_[index].dy += ev.dy;
			        }
		        },
		        [this](app::mouse_wheel_scrolled const& ev) {
			        wheel_.dx += ev.dx;
			        wheel_.dy += ev.dy;
		        },
		        [this](app::gamepad_button_pressed const& ev) {
			        if (gamepad_buttons_.insert({ev.gamepad, ev.button}).second) press(ev.button, modifier::none);
		        },
		        [this](app::gamepad_button_released const& ev) { gamepad_buttons_.erase({ev.gamepad, ev.button}); },
		        [this](app::gamepad_axis_moved const& ev) { gamepad_axes_[{ev.gamepad, ev.axis}] = ev.value; },
		        [this](app::gamepad_removed const& ev) {
			        std::erase_if(gamepad_buttons_, [&](auto const& held) { return held.first == ev.gamepad; });
			        std::erase_if(gamepad_axes_, [&](auto const& axis) { return axis.first.first == ev.gamepad; });
		        },
		        [](auto const&) {},
		    },
		    event);
	}

	void bindings::update(app::seconds dt) {
		for (auto const& [name, listeners] : axis_listeners_) {
			auto const amount = value(axis_command{name}, dt);
			if (!amount) continue;
			for (auto const& listener : listeners)
				listener(amount);
		}
		mouse_ = {};
		look_ = {};
		drags_ = {};
		wheel_ = {};
	}

	axis_value bindings::value(axis_command const& command, app::seconds dt) const {
		auto const seconds = std::max(dt.count(), 0.0f);
		axis_value result{};
		for (auto const& mapping : axes_) {
			if (mapping.command.name != command.name) continue;
			auto const part = value_of(mapping.source, seconds);
			result.held += part.held;
			result.moved += part.moved;
		}
		// two inputs held at once do not go twice as fast
		result.held = std::min(result.held, seconds);
		return result;
	}

	void bindings::release_all() {
		keys_.clear();
		mouse_held_ = {};
		gamepad_buttons_.clear();
		gamepad_axes_.clear();
	}

	void bindings::press(action_source const& source, modifier modifiers) {
		// a key alone needs no modifiers held
		auto const pressed =
		    std::visit(overloaded{
		                   [&](key k) { return action_source{chord{.modifiers = modifiers, .key = k}}; },
		                   [](auto const& other) { return action_source{other}; },
		               },
		               source);
		for (auto const& mapping : actions_) {
			// GCOV_EXCL_START
			auto const matches = std::visit(overloaded{
			                                    // GCOV_EXCL_STOP
			                                    [&](key k) { return pressed == action_source{chord{.key = k}}; },
			                                    [&](auto const& other) { return pressed == action_source{other}; },
			                                },
			                                mapping.source);
			if (!matches) continue;
			auto const it = action_listeners_.find(mapping.command.name);
			if (it == action_listeners_.end()) continue;
			for (auto const& listener : it->second)
				listener();
		}
	}

	axis_value bindings::value_of(axis_source const& source, float dt) const {
		return std::visit(
		    overloaded{
		        [&](key k) { return axis_value{.held = keys_.contains(k) ? dt : 0.0f}; },
		        [&](gamepad_button button) {
			        auto const held = std::ranges::any_of(gamepad_buttons_,
			                                              [&](auto const& entry) { return entry.second == button; });
			        return axis_value{.held = held ? dt : 0.0f};
		        },
		        [&](gamepad_direction direction) { return axis_value{.held = gamepad_value(direction) * dt}; },
		        [&](mouse_move move) { return axis_value{.moved = along(mouse_.dx, mouse_.dy, move)}; },
		        [&](mouse_look look) { return axis_value{.moved = along(look_.dx, look_.dy, look)}; },
		        [&](mouse_drag drag) {
			        auto const index = index_of(drag.button);
			        if (index >= mouse_buttons) return axis_value{};
			        auto const& part = drags_[index];
			        return axis_value{.moved = along(part.dx, part.dy, drag.move)};
		        },
		        [&](mouse_wheel turn) { return axis_value{.moved = along(wheel_.dx, wheel_.dy, turn)}; },
		    },
		    source);
	}

	float bindings::gamepad_value(gamepad_direction direction) const {
		// with more than one gamepad, the one pushed the farthest
		auto const dead_zone = is_trigger(direction.axis) ? trigger_dead_zone : stick_dead_zone;
		float result = 0.0f;
		for (auto const& [id, value] : gamepad_axes_) {
			if (id.second != direction.axis) continue;
			auto const signed_value = direction.negative ? -value : value;
			result = std::max(result, past_dead_zone(signed_value, dead_zone));
		}
		return result;
	}
}  // namespace pyxel::input
