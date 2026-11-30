// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include "panels/gpu_perf.hpp"

#include <imgui.h>
#include <format>

#include "application.hpp"

namespace inspector::panels {
	void gpu_perf::draw(application& app) {
		if (ImGui::Begin("GPU Perf")) {
			ImGui::Text("Framerate: %.1f fps", ImGui::GetIO().Framerate);
			auto vsync = app.vsync();
			ImGui::BeginDisabled(!app.can_turn_vsync_off());
			if (ImGui::Checkbox("VSync", &vsync)) app.set_vsync(vsync);
			ImGui::EndDisabled();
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
