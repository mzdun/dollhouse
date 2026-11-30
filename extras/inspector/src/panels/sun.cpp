// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include "panels/sun.hpp"

#include <imgui.h>

#include "application.hpp"

namespace inspector::panels {
	void sun::draw(application& app) {
		if (ImGui::Begin("Sun")) {
			// in tenths of a degree, as the format rounds the values to it
			auto angles = app.sun_aim();
			// typed in with Ctrl+click, a value stays in the range, too
			auto const flags = ImGuiSliderFlags_AlwaysClamp;
			bool changed = ImGui::SliderFloat("Pitch", &angles.pitch, -90.0f, 90.0f, "%.1f\xC2\xB0", flags);
			ImGui::SetItemTooltip("height above the horizon; 90\xC2\xB0 is straight above");
			changed |= ImGui::SliderFloat("Yaw", &angles.yaw, -180.0f, 180.0f, "%.1f\xC2\xB0", flags);
			ImGui::SetItemTooltip("0\xC2\xB0 is in front of the model (+Z), 90\xC2\xB0 on its +X side");
			if (changed) app.aim_sun(angles);
			auto studio = app.studio_yaw();
			if (ImGui::SliderInt("Studio", &studio, -180, 180, "%d\xC2\xB0", flags)) app.set_studio_yaw(studio);
			ImGui::SetItemTooltip("turns the studio around the model, as the yaw turns the sun");
		}
		ImGui::End();
	}
}  // namespace inspector::panels
