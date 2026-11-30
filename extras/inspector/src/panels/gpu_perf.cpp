// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include "panels/gpu_perf.hpp"

#include <imgui.h>
#include <array>
#include <format>
#include <pyxel/app/backends.hpp>
#include <pyxel/scene.hpp>
#include <string>

#include "application.hpp"

namespace inspector::panels {
	using namespace std::literals;

	void gpu_perf::draw(application& app) {
		if (ImGui::Begin("GPU Perf")) {
			ImGui::Text("Framerate: %.1f fps", ImGui::GetIO().Framerate);
			auto vsync = app.vsync();
			ImGui::BeginDisabled(!app.can_turn_vsync_off());
			if (ImGui::Checkbox("VSync", &vsync)) app.set_vsync(vsync);
			ImGui::EndDisabled();

			// by the values of pyxel::antialiasing
			constexpr std::array antialiasing_labels{"Off", "FXAA (fast approximate)", "TAA (temporal)"};
			auto const label_of = [&](pyxel::antialiasing mode) {
				auto const index = static_cast<size_t>(mode);
				return index < antialiasing_labels.size() ? antialiasing_labels[index] : "?";
			};
			auto const current = app.antialiasing();
			// only the modes the GPU can do
			if (ImGui::BeginCombo("Antialiasing", label_of(current))) {
				for (auto const mode : app.antialiasing_modes()) {
					auto const selected = mode == current;
					if (ImGui::Selectable(label_of(mode), selected)) app.set_antialiasing(mode);
					if (selected) ImGui::SetItemDefaultFocus();
				}
				ImGui::EndCombo();
			}

			constexpr std::array anisotropy_levels{1u, 2u, 4u, 8u, 16u};
			auto const anisotropy_label = [](unsigned level) { return level > 1 ? std::format("{}x", level) : "Off"s; };
			auto const anisotropy = app.anisotropy();
			if (ImGui::BeginCombo("Anisotropic filtering", anisotropy_label(anisotropy).c_str())) {
				for (auto const level : anisotropy_levels) {
					auto const selected = level == anisotropy;
					if (ImGui::Selectable(anisotropy_label(level).c_str(), selected)) app.set_anisotropy(level);
					if (selected) ImGui::SetItemDefaultFocus();
				}
				ImGui::EndCombo();
			}

			// fewer for less latency, more for a steadier framerate
			auto frames = static_cast<int>(app.frames_in_flight());
			if (ImGui::SliderInt("Frames in flight", &frames,
			                     static_cast<int>(pyxel::app::renderer::min_frames_in_flight),
			                     static_cast<int>(pyxel::app::renderer::max_frames_in_flight)))
				app.set_frames_in_flight(static_cast<unsigned>(frames));
			if (app.loading()) ImGui::TextUnformatted("Loading...");
			if (app.verbose()) {
				for (auto const& [source, label, value] : app.backend_info())
					ImGui::Text("[%s] %s: %s", source.c_str(), label.c_str(), value.c_str());
				auto const& camera = app.camera();
				ImGui::TextUnformatted(
				    std::format("[Camera] eye: {:.3f}, {:.3f}, {:.3f}", camera.eye.x, camera.eye.y, camera.eye.z)
				        .c_str());
				ImGui::TextUnformatted(std::format("[Camera] target: {:.3f}, {:.3f}, {:.3f}", camera.target.x,
				                                   camera.target.y, camera.target.z)
				                           .c_str());
				ImGui::TextUnformatted(
				    std::format("[Camera] near/far: {:.3f} / {:.3f}", camera.near_plane, camera.far_plane).c_str());
				auto const& sun = app.sun();
				ImGui::TextUnformatted(
				    std::format("[Sun] towards: {:.3f}, {:.3f}, {:.3f}", sun.towards.x, sun.towards.y, sun.towards.z)
				        .c_str());
			}
		}
		ImGui::End();
	}
}  // namespace inspector::panels
