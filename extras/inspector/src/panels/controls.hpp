// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <cstddef>
#include <optional>

namespace inspector {
	class application;
}  // namespace inspector

namespace inspector::panels {
	// the Controls window: the light sources of the loaded model, each in a
	// tree node of its own under the Lights header, with the controls of
	// its slots and the groups glowing with it
	struct controls {
		void draw(application& app);
		// on the next draw: brings the window of the object to the front,
		// opens its tree node and scrolls to it
		void go_to(size_t object) noexcept { go_to_ = object; }

	private:
		std::optional<size_t> go_to_{};
	};
}  // namespace inspector::panels
