// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

namespace house {
	class application;
}  // namespace house

namespace house::panels {
	// the Camera window: the vertical field of view, in degrees
	struct camera {
		static constexpr auto title = "Camera";
		void draw(application& app, bool& open);
	};
}  // namespace house::panels
