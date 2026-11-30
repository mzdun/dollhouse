// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

namespace inspector {
	class application;
}  // namespace inspector

namespace inspector::panels {
	// the Sun window: where the sun is, in tenths of a degree (see
	// pyxel::sun::direction() for the angles), how the studio is turned
	// around the model, the exposure and the brightness of the background,
	// in stops, and the tone map
	struct sun {
		void draw(application& app);
	};
}  // namespace inspector::panels
