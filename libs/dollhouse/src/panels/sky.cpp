// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include "panels/sky.hpp"

#include <imgui.h>
#include <array>
#include <cmath>
#include <format>
#include <string>
#include <string_view>

#include "application.hpp"

namespace house::panels {
	using namespace std::literals;

	std::string compass_format(float degrees) {
		// as plans-schema.md spells them
		static constexpr std::array points{"N"sv, "NNE"sv, "NE"sv, "ENE"sv, "E"sv, "ESE"sv, "SE"sv, "SSE"sv,
		                                   "S"sv, "SSW"sv, "SW"sv, "WSW"sv, "W"sv, "WNW"sv, "NW"sv, "NNW"sv};
		auto const count = static_cast<long>(points.size());
		auto const index = ((std::lround(degrees / 22.5f) % count) + count) % count;
		return std::format("%.1f\xC2\xB0 {}", points[static_cast<size_t>(index)]);
	}

	namespace {
		float float_of(plans::angle value) noexcept { return static_cast<float>(value.count()); }
	}  // namespace

	void sky::draw(application& app, bool& open) {
		if (ImGui::Begin(title, &open)) {
			// typed in with Ctrl+click, a value stays in the range, too
			auto const flags = ImGuiSliderFlags_AlwaysClamp;

			auto const aim = app.sun_aim();
			auto yaw = float_of(aim.yaw);
			auto pitch = float_of(aim.pitch);
			bool changed = ImGui::SliderFloat("Sun yaw", &yaw, 0.0f, 360.0f, compass_format(yaw).c_str(), flags);
			ImGui::SetItemTooltip(
			    "where the sun is, clockwise from the north of the project: 0\xC2\xB0 is north, 90\xC2\xB0 east, "
			    "180\xC2\xB0 south and 270\xC2\xB0 west");
			changed |= ImGui::SliderFloat("Sun pitch", &pitch, -90.0f, 90.0f, "%.1f\xC2\xB0", flags);
			ImGui::SetItemTooltip(
			    "height above the horizon; 90\xC2\xB0 is straight above, and below the horizon, the sun of a sky box "
			    "lights nothing");
			if (changed) app.aim_sun({.yaw = plans::as_deg(yaw), .pitch = plans::as_deg(pitch)});

			ImGui::BeginDisabled(!app.has_sky());
			auto sky_yaw = float_of(app.sky_yaw());
			if (ImGui::SliderFloat("Sky yaw", &sky_yaw, 0.0f, 360.0f, compass_format(sky_yaw).c_str(), flags))
				app.set_sky_yaw(plans::as_deg(sky_yaw));
			ImGui::SetItemTooltip(
			    "where the seam of the sky box faces: the front of a cube, where the edges of a panorama meet; it "
			    "turns the sky, not the sun");
			ImGui::EndDisabled();

			if (ImGui::Button("Reset")) app.reset_sky();
			ImGui::SetItemTooltip(
			    "the sun %.1f\xC2\xB0 clockwise from north, %.1f\xC2\xB0 up, and the seam in the south",
			    default_sun.yaw.count(), default_sun.pitch.count());
		}
		ImGui::End();
	}
}  // namespace house::panels
