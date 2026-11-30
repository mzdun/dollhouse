// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

namespace inspector {
	class application;
}  // namespace inspector

namespace inspector::panels {
	// The GPU Perf window: the frame rate, the VSync switch, the
	// antialiasing, whether a model is loading, and with -v, what the
	// backends report, where the camera and the sun are; values changing at
	// run time, not lines of the log.
	struct gpu_perf {
		void draw(application& app);
	};
}  // namespace inspector::panels
