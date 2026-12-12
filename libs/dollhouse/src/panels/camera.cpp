// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include "panels/camera.hpp"

#include <imgui.h>

#include "application.hpp"
#include "panels/sky.hpp"

namespace house::panels {
	void camera::draw(application& app, bool& open) {
		if (ImGui::Begin(title, &open)) {
			// typed in with Ctrl+click, a value stays in the range, too
			auto const flags = ImGuiSliderFlags_AlwaysClamp;

			auto fov_y = app.fov_y();
			if (ImGui::SliderFloat("FOVy", &fov_y, min_fov_y, max_fov_y, "%.1f\xC2\xB0", flags)) app.set_fov_y(fov_y);
			ImGui::SetItemTooltip(
			    "the vertical field of view, from the bottom of the view to the top; the horizontal one follows from "
			    "the shape of the window");

			auto stops = app.exposure_stops();
			if (ImGui::SliderFloat("Exposure", &stops, -max_stops, max_stops, "%+.1f EV", flags))
				app.set_exposure(stops);
			ImGui::SetItemTooltip("in stops, over the exposure of the light: every +1 EV doubles the brightness");

			ImGui::BeginDisabled(!app.has_sky());
			auto background = app.background_stops();
			if (ImGui::SliderFloat("Background", &background, -max_stops, max_stops, "%+.1f EV", flags))
				app.set_background(background);
			ImGui::SetItemTooltip("the sky box behind the house, in stops, over the brightness of its light");
			ImGui::EndDisabled();

			// in the order of pyxel::tone_map
			static constexpr char const* tone_maps[] = {"None", "Neutral", "ACES", "Reinhard"};
			auto tone = static_cast<int>(app.tone_map());
			if (ImGui::Combo("Tone map", &tone, tone_maps, IM_ARRAYSIZE(tone_maps)))
				app.set_tone_map(static_cast<pyxel::tone_map>(tone));
			ImGui::SetItemTooltip(
			    "how the brightness is fit on the screen: Neutral keeps the colors, ACES is filmic, Reinhard "
			    "flattens, None clips at white");

			ImGui::Separator();

			auto const aim = app.camera_aim();
			auto yaw = static_cast<float>(aim.yaw.count());
			auto pitch = static_cast<float>(aim.pitch.count());
			bool changed = ImGui::SliderFloat("Yaw", &yaw, 0.0f, 360.0f, compass_format(yaw).c_str(), flags);
			ImGui::SetItemTooltip("where the camera looks, clockwise from the north of the project");
			changed |= ImGui::SliderFloat("Pitch", &pitch, -90.0f, 90.0f, "%.1f\xC2\xB0", flags);
			ImGui::SetItemTooltip("how far up the camera looks; negative looks down");
			if (changed) app.aim_camera({.yaw = plans::as_deg(yaw), .pitch = plans::as_deg(pitch)});

			ImGui::BeginDisabled(!app.has_house());
			if (ImGui::Button("Reset")) app.reset_camera();
			ImGui::EndDisabled();
			ImGui::SetItemTooltip(
			    "%+.1f EV, no change to the background, the Neutral tone map, and the camera on the +Y side of the "
			    "plan, 45\xC2\xB0 up, looking back at the house",
			    default_exposure_stops);
		}
		ImGui::End();
	}
}  // namespace house::panels
