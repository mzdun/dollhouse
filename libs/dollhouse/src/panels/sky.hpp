// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <string>

namespace house {
	class application;
}  // namespace house

namespace house::panels {
	// The Sky window: where the sun is and where the seam of the sky box
	// faces, by the compass of the project, kept for the next run.
	struct sky {
		static constexpr auto title = "Sky";
		void draw(application& app, bool& open);
	};

	// the format of an ImGui slider of a compass direction, in degrees,
	// with its point of the compass rose, e.g. "%.1f° SW"
	std::string compass_format(float degrees);
}  // namespace house::panels
