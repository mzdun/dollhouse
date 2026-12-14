// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

namespace house {
	// The crosshair of the Planner, in the middle of the main viewport, on
	// its background draw list: over the house, under every window of the
	// UI. Each pixel of the 19x19 sprite takes whole pixels of the frame,
	// as many as the scale of the display rounds to, so it stays sharp.
	void draw_crosshair();
}  // namespace house
