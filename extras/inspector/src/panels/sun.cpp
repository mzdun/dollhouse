// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include "panels/sun.hpp"

#include <imgui.h>

#include "application.hpp"

namespace inspector::panels {
	void sun::draw(application& app) {
		if (ImGui::Begin("Sun")) {
			auto angles = app.sun_aim();
			// typed in with Ctrl+click, a value stays in the range, too
			auto const flags = ImGuiSliderFlags_AlwaysClamp;
			bool changed = ImGui::SliderInt("Pitch", &angles.pitch, -90, 90, "%d\xC2\xB0", flags);
			ImGui::SetItemTooltip("height above the horizon; 90\xC2\xB0 is straight above");
			changed |= ImGui::SliderInt("Yaw", &angles.yaw, -180, 180, "%d\xC2\xB0", flags);
			ImGui::SetItemTooltip("0\xC2\xB0 is in front of the model (+Z), 90\xC2\xB0 on its +X side");
			if (changed) app.aim_sun(angles);

			ImGui::Separator();
			auto stops = app.exposure_stops();
			if (ImGui::SliderFloat("Exposure", &stops, -4.0f, 4.0f, "%+.1f EV", flags)) app.set_exposure(stops);
			ImGui::SetItemTooltip("in stops: every +1 EV doubles the brightness");
		}
		ImGui::End();
	}
}  // namespace inspector::panels
