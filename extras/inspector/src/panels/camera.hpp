// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

namespace inspector {
	class application;
}  // namespace inspector

namespace inspector::panels {
	struct camera {
		void draw(application& app);
	};
}  // namespace inspector::panels
