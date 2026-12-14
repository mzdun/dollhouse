// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include "crosshair.hpp"

#include <imgui.h>
#include <algorithm>
#include <array>
#include <cmath>

namespace house {
	namespace {
		// a span of the sprite, in its pixels: from the left and the top, up
		// to, but not including, the right and the bottom
		struct span {
			int left;
			int top;
			int right;
			int bottom;
		};

		// the sprite is 19 pixels across, with its middle on the pixel 9;
		// four bars with a gap of five pixels around the middle
		constexpr int sprite_size = 19;

		// the black outline of each bar, one pixel around its white
		constexpr std::array outlines{
		    span{8, 0, 11, 7},    // up
		    span{8, 12, 11, 19},  // down
		    span{0, 8, 7, 11},    // left
		    span{12, 8, 19, 11},  // right
		};

		constexpr std::array bars{
		    span{9, 1, 10, 6},
		    span{9, 13, 10, 18},
		    span{1, 9, 6, 10},
		    span{13, 9, 18, 10},
		};
	}  // namespace

	void draw_crosshair() {
		auto* viewport = ImGui::GetMainViewport();
		auto* list = ImGui::GetBackgroundDrawList(viewport);
		auto const scale = ImGui::GetIO().DisplayFramebufferScale;

		// in the pixels of the frame: the size of a pixel of the sprite and
		// its top-left corner, on whole pixels
		auto const unit_x = std::max(1.0f, std::round(scale.x));
		auto const unit_y = std::max(1.0f, std::round(scale.y));
		auto const center_x = (viewport->Pos.x + viewport->Size.x / 2) * scale.x;
		auto const center_y = (viewport->Pos.y + viewport->Size.y / 2) * scale.y;
		auto const left = std::round(center_x - unit_x * sprite_size / 2);
		auto const top = std::round(center_y - unit_y * sprite_size / 2);

		// back in the coordinates of ImGui
		auto const corner = [&](int x, int y) {
			return ImVec2{(left + static_cast<float>(x) * unit_x) / scale.x,
			              (top + static_cast<float>(y) * unit_y) / scale.y};
		};
		auto const fill = [&](auto const& spans, ImU32 color) {
			for (auto const& [l, t, r, b] : spans)
				list->AddRectFilled(corner(l, t), corner(r, b), color);
		};
		fill(outlines, IM_COL32(0, 0, 0, 255));
		fill(bars, IM_COL32(255, 255, 255, 255));
	}
}  // namespace house
