// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include "panels/camera.hpp"

#include <imgui.h>

#include "application.hpp"

namespace house::panels {
	void camera::draw(application& app, bool& open) {
		if (ImGui::Begin(title, &open)) {
			// typed in with Ctrl+click, a value stays in the range, too
			auto fov_y = app.fov_y();
			if (ImGui::SliderFloat("FOVy", &fov_y, min_fov_y, max_fov_y, "%.1f\xC2\xB0", ImGuiSliderFlags_AlwaysClamp))
				app.set_fov_y(fov_y);
			ImGui::SetItemTooltip(
			    "the vertical field of view, from the bottom of the view to the top; the horizontal one follows from "
			    "the shape of the window");
		}
		ImGui::End();
	}
}  // namespace house::panels
