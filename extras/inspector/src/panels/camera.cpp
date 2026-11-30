// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include "panels/camera.hpp"

#include <imgui.h>

#include "application.hpp"

namespace inspector::panels {
	void camera::draw(application& app) {
		if (ImGui::Begin("Camera")) {
			// typed in with Ctrl+click, a value stays in the range, too
			auto const flags = ImGuiSliderFlags_AlwaysClamp;
			auto stops = app.exposure_stops();
			if (ImGui::SliderFloat("Exposure", &stops, -4.0f, 4.0f, "%+.1f EV", flags)) app.set_exposure(stops);
			ImGui::SetItemTooltip("in stops: every +1 EV doubles the brightness");
			auto background = app.background_stops();
			if (ImGui::SliderFloat("Background", &background, -4.0f, 4.0f, "%+.1f EV", flags))
				app.set_background(background);
			ImGui::SetItemTooltip(
			    "the sky behind the model, in stops; at 0, most of it is as bright as a grey card in the sun");

			// in the order of pyxel::tone_map
			static constexpr char const* tone_maps[] = {"None", "Neutral", "ACES", "Reinhard"};
			auto tone = static_cast<int>(app.tone_map());
			if (ImGui::Combo("Tone map", &tone, tone_maps, IM_ARRAYSIZE(tone_maps)))
				app.set_tone_map(static_cast<pyxel::tone_map>(tone));
			ImGui::SetItemTooltip(
			    "how the brightness is fit on the screen: Neutral keeps the colors, ACES is filmic, Reinhard "
			    "flattens, None clips at white");

			ImGui::Separator();

			// in tenths of a degree, as the format rounds the values to it
			auto angles = app.camera_aim();
			bool changed = ImGui::SliderFloat("Pitch", &angles.pitch, -90.0f, 90.0f, "%.1f\xC2\xB0", flags);
			ImGui::SetItemTooltip("height above the model; 90\xC2\xB0 is straight above");
			changed |= ImGui::SliderFloat("Yaw", &angles.yaw, -180.0f, 180.0f, "%.1f\xC2\xB0", flags);
			ImGui::SetItemTooltip("0\xC2\xB0 is in front of the model (+Z), 90\xC2\xB0 on its +X side");
			if (changed) app.aim_camera(angles);
		}
		ImGui::End();
	}
}  // namespace inspector::panels
