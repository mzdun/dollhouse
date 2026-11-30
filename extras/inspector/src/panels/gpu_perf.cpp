// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include "panels/gpu_perf.hpp"

#include <imgui.h>
#include <array>
#include <format>
#include <pyxel/scene.hpp>

#include "application.hpp"

namespace inspector::panels {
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
