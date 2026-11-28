// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

namespace inspector {
	class application;
}  // namespace inspector

namespace inspector::panels {
	// the Sun window: where the sun is, in whole degrees (see
	// pyxel::sun::direction() for the angles)
	struct sun {
		void draw(application& app);
	};
}  // namespace inspector::panels
