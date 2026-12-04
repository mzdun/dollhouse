// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <string>
#include <utility>
#include <vector>

namespace house::panels {
	// The Log window: everything Dollhouse had to say, from the start, in
	// a read-only pane scrolling both ways, with the scrollbars shown when
	// the lines need them. While the pane is scrolled to its end, it
	// follows the new lines.
	struct log {
		static constexpr auto title = "Log";

		// a note in the color of the text, a warning in amber, an error
		// in red
		enum class severity { note, warning, error };

		struct line {
			severity level{severity::note};
			std::string text{};
		};

		void add(severity level, std::string text) { lines_.push_back({.level = level, .text = std::move(text)}); }
		void note(std::string text) { add(severity::note, std::move(text)); }
		void warning(std::string text) { add(severity::warning, std::move(text)); }
		void error(std::string text) { add(severity::error, std::move(text)); }
		std::vector<line> const& lines() const noexcept { return lines_; }

		void draw(bool& open);

	private:
		std::vector<line> lines_{};
		// the lines drawn the last time, to follow the new ones
		size_t drawn_{};
	};
}  // namespace house::panels
