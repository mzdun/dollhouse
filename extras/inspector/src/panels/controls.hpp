// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

namespace inspector {
	class application;
}  // namespace inspector

namespace inspector::panels {
	// the Controls window: the light sources of the loaded model, each in a
	// tree node of its own under the Lights header, with the controls of
	// its slots and the groups glowing with it
	struct controls {
		void draw(application& app);
	};
}  // namespace inspector::panels
