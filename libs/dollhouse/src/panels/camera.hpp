// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

namespace house {
	class application;
}  // namespace house

namespace house::panels {
	// The Camera window: the vertical field of view, in degrees, the
	// exposure, the background and the tone map, and where the camera
	// looks, by the compass of the project.
	struct camera {
		static constexpr auto title = "Camera";
		void draw(application& app, bool& open);
	};
}  // namespace house::panels
