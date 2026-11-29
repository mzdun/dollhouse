// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <algorithm>
#include <optional>
#include <pyxel/app/window.hpp>
#include <vector>

namespace pyxel::app {
	namespace {
		// the display the rectangle shares the most with; none, if it is
		// outside of all of them
		std::optional<size_t> display_of(rect const& area, std::vector<rect> const& displays) noexcept {
			std::optional<size_t> result{};
			long long best = 0;
			for (size_t index = 0; index < displays.size(); ++index) {
				auto const shared = displays[index].overlap(area);
				if (shared > best) {
					best = shared;
					result = index;
				}
			}
			return result;
		}
	}  // namespace

	long long rect::overlap(rect const& other) const noexcept {
		auto const left = std::max(x, other.x);
		auto const right = std::min(x + width, other.x + other.width);
		auto const top = std::max(y, other.y);
		auto const bottom = std::min(y + height, other.y + other.height);
		if (right <= left || bottom <= top) return 0;
		return static_cast<long long>(right - left) * static_cast<long long>(bottom - top);
	}

	window_state fit_on_displays(window_state const& state,
	                             frame_size const& frame,
	                             std::vector<rect> const& displays) {
		if (displays.empty() || state.normal.empty()) return state;

		auto const outside = rect{
		    .x = state.normal.x - frame.left,
		    .y = state.normal.y - frame.top,
		    .width = state.normal.width + frame.left + frame.right,
		    .height = state.normal.height + frame.top + frame.bottom,
		};

		std::optional<size_t> home{};
		if (state.mode == window_mode::maximized && state.maximized) home = display_of(*state.maximized, displays);
		if (!home) home = display_of(outside, displays);
		if (home && displays[*home].contains(outside)) return state;

		auto const& display = displays[home.value_or(0)];
		auto const width = std::min(outside.width, display.width);
		auto const height = std::min(outside.height, display.height);

		rect moved{.width = width, .height = height};
		if (display.overlap(outside) > 0) {
			moved.x = std::clamp(outside.x, display.x, display.x + display.width - width);
			moved.y = std::clamp(outside.y, display.y, display.y + display.height - height);
		} else {
			moved.x = display.x + (display.width - width) / 2;
			moved.y = display.y + (display.height - height) / 2;
		}

		auto result = state;
		result.normal = {
		    .x = moved.x + frame.left,
		    .y = moved.y + frame.top,
		    .width = std::max(moved.width - frame.left - frame.right, 1),
		    .height = std::max(moved.height - frame.top - frame.bottom, 1),
		};
		return result;
	}
}  // namespace pyxel::app
