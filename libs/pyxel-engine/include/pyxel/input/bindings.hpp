// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <array>
#include <concepts>
#include <functional>
#include <map>
#include <pyxel/app/backends.hpp>
#include <pyxel/app/event.hpp>
#include <pyxel/input/codes.hpp>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace pyxel::input {
	// A command run once per press, such as "reload". The name is what the
	// listeners and, one day, a configuration file know it by.
	struct action_command {
		std::string_view name;
	};

	// A command with an amount, such as "turn clockwise", read once per
	// frame. The amount is never negative: the opposite way is a command of
	// its own ("turn counter-clockwise"), each with its own inputs.
	struct axis_command {
		std::string_view name;
	};

	// what the inputs of one axis command brought during one frame
	struct axis_value {
		// keys, buttons, sticks and triggers: how far the input was pushed,
		// times how long, in seconds; a key held through the whole frame
		// gives the length of the frame, a stick pushed halfway, half of it
		float held{};
		// the mouse: how far it moved in the direction of the command, in
		// screen coordinates, or how many notches the wheel turned
		float moved{};

		bool operator==(axis_value const&) const noexcept = default;
		explicit operator bool() const noexcept { return held > 0.0f || moved > 0.0f; }
	};

	// one way of a gamepad axis: `+gamepad_axis::left_x` is the left stick
	// pushed to the right, `-gamepad_axis::left_x` to the left
	struct gamepad_direction {
		gamepad_axis axis{};
		bool negative{false};
		bool operator==(gamepad_direction const&) const noexcept = default;
	};

	constexpr gamepad_direction operator+(gamepad_axis axis) noexcept { return {.axis = axis}; }
	constexpr gamepad_direction operator-(gamepad_axis axis) noexcept { return {.axis = axis, .negative = true}; }

	// the mouse moving one way, with any buttons held, or none
	enum class mouse_move : std::uint8_t { left, right, up, down };

	// the mouse moving one way, while it is locked to the window (see
	// bindings::lock_mouse()), with any buttons held, or none
	enum class mouse_look : std::uint8_t { left, right, up, down };

	// the mouse moving one way with a button held:
	// `mouse_button::left + mouse_move::up`
	struct mouse_drag {
		mouse_button button{};
		mouse_move move{};
		bool operator==(mouse_drag const&) const noexcept = default;
	};

	constexpr mouse_drag operator+(mouse_button button, mouse_move move) noexcept {
		return {.button = button, .move = move};
	}

	// the wheel turning one way; up is away from the user
	enum class mouse_wheel : std::uint8_t { up, down, left, right };

	// a key pressed with exactly these modifiers held: `modifier::ctrl + key::r`
	struct chord {
		modifier modifiers{};
		input::key key{};
		bool operator==(chord const&) const noexcept = default;
	};

	constexpr chord operator+(modifier modifiers, key k) noexcept { return {.modifiers = modifiers, .key = k}; }

	using axis_source =
	    std::variant<key, gamepad_button, gamepad_direction, mouse_move, mouse_look, mouse_drag, mouse_wheel>;
	// a key alone is a chord with no modifiers
	// the second click of a double click: `mouse_double_click{mouse_button::left}`;
	// the button alone runs on each of the clicks
	struct mouse_double_click {
		mouse_button button{};
		bool operator==(mouse_double_click const&) const noexcept = default;
	};

	using action_source = std::variant<key, chord, gamepad_button, mouse_button, mouse_double_click>;

	struct axis_mapping {
		axis_source source;
		axis_command command;
	};

	struct action_mapping {
		action_source source;
		action_command command;
	};

	template <typename Source>
	    requires std::constructible_from<axis_source, Source>
	constexpr axis_mapping operator>>(Source source, axis_command command) noexcept {
		return {.source = axis_source{source}, .command = command};
	}

	template <typename Source>
	    requires std::constructible_from<action_source, Source>
	constexpr action_mapping operator>>(Source source, action_command command) noexcept {
		return {.source = action_source{source}, .command = command};
	}

	// The input binding engine (see docs/ui-framework-analysis.md): turns
	// the engine events into commands, as the mappings say, and calls the
	// listeners of the commands. Many inputs may map to one command, and
	// one input to many commands.
	//
	//     input.add_mappings(key::f5 >> cmd::reload,
	//                        key::right >> cmd::turn_clockwise,
	//                        mouse_button::left + mouse_move::right >> cmd::turn_clockwise,
	//                        +gamepad_axis::left_x >> cmd::turn_clockwise);
	//     input.add_listener(cmd::reload, [&] { reload(); });
	//     input.add_listener(cmd::turn_clockwise, [&](axis_value value) { ... });
	class bindings {
	public:
		using action_listener = std::function<void()>;
		using axis_listener = std::function<void(axis_value)>;

		// below this, the sticks and the triggers count as let go; above
		// it, they go from 0 again, so a push starts gently
		static constexpr float stick_dead_zone = 0.2f;
		static constexpr float trigger_dead_zone = 0.1f;

		void add_mapping(axis_mapping const& mapping) { axes_.push_back(mapping); }
		void add_mapping(action_mapping const& mapping) { actions_.push_back(mapping); }
		template <typename... Mapping>
		void add_mappings(Mapping const&... mappings) {
			(add_mapping(mappings), ...);
		}

		template <typename... Sources>
		    requires(std::constructible_from<axis_source, Sources> && ...)
		void add_cmd_mappings(axis_command command, Sources const&... sources) {
			(add_mapping(sources >> command), ...);
		}

		template <typename... Sources>
		    requires(std::constructible_from<action_source, Sources> && ...)
		void add_cmd_mappings(action_command command, Sources const&... sources) {
			(add_mapping(sources >> command), ...);
		}

		void add_listener(action_command const& command, action_listener listener);
		void add_listener(axis_command const& command, axis_listener listener);

		// Takes one event. The action listeners of a press run from here.
		// The application leaves out the presses the UI wants for itself,
		// but not the releases, so nothing stays held.
		void handle(app::event const& event);
		// Ends a frame of `dt`: calls the listeners of each axis command
		// with what its inputs brought since the last update(), if they
		// brought anything, then forgets the motion of the mouse.
		void update(app::seconds dt);
		// what update(dt) would give the listeners of `command` now
		axis_value value(axis_command const& command, app::seconds dt) const;
		// lets go of every key and button, and of the gamepad axes
		void release_all();

		// The mouse is locked to the window: its motion counts for the
		// mouse_look inputs, too. The application tells, as it locks and
		// unlocks the mouse (see app::application::lock_mouse()).
		void lock_mouse(bool locked) noexcept { mouse_locked_ = locked; }
		bool mouse_locked() const noexcept { return mouse_locked_; }

	private:
		struct motion {
			float dx{};
			float dy{};
		};

		static constexpr std::size_t mouse_buttons = 5;

		void press(action_source const& source, modifier modifiers);
		axis_value value_of(axis_source const& source, float dt) const;
		float gamepad_value(gamepad_direction direction) const;

		std::vector<axis_mapping> axes_{};
		std::vector<action_mapping> actions_{};
		std::map<std::string, std::vector<action_listener>, std::less<>> action_listeners_{};
		std::map<std::string, std::vector<axis_listener>, std::less<>> axis_listeners_{};

		std::set<key> keys_{};
		std::array<bool, mouse_buttons> mouse_held_{};
		std::set<std::pair<gamepad_id, gamepad_button>> gamepad_buttons_{};
		std::map<std::pair<gamepad_id, gamepad_axis>, float> gamepad_axes_{};
		// since the last update(): all of it, and the part made while each
		// button was held
		motion mouse_{};
		// the part made while the mouse was locked
		motion look_{};
		std::array<motion, mouse_buttons> drags_{};
		motion wheel_{};
		bool mouse_locked_{false};
	};
}  // namespace pyxel::input
