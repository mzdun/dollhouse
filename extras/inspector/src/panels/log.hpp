// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <string>
#include <utility>
#include <vector>

namespace inspector::panels {
	// The Log window: everything Inspector had to say, from the start, in
	// a read-only pane scrolling both ways, with the scrollbars shown when
	// the lines need them. While the pane is scrolled to its end, it
	// follows the new lines.
	struct log {
		enum class severity { info, error };

		struct line {
			severity level{severity::info};
			std::string text{};
		};

		void write(std::string text) { lines_.push_back({.level = severity::info, .text = std::move(text)}); }
		void error(std::string text) { lines_.push_back({.level = severity::error, .text = std::move(text)}); }
		std::vector<line> const& lines() const noexcept { return lines_; }

		void draw();

	private:
		std::vector<line> lines_{};
		// the lines drawn the last time, to follow the new ones
		size_t drawn_{};
	};
}  // namespace inspector::panels
