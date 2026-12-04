// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

namespace house {
	class application;
}  // namespace house

namespace house::panels {
	// The GPU Perf window: the frame rate, the VSync switch, the
	// antialiasing, the output, whether the project is loading, and with
	// -v, what the backends report and where the camera is; values
	// changing at run time, not lines of the log.
	struct gpu_perf {
		static constexpr auto title = "GPU Perf";
		void draw(application& app, bool& open);
	};
}  // namespace house::panels
