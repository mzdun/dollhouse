// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include "panels/gpu_perf.hpp"

#include <imgui.h>
#include <algorithm>
#include <array>
#include <format>
#include <optional>
#include <pyxel/app/backends.hpp>
#include <pyxel/scene.hpp>
#include <string>

#include "application.hpp"

namespace inspector::panels {
	using namespace std::literals;

	namespace {
		// the output mode, and for HDR, the paper white and the peak
		void draw_output(application& app) {
			// by the values of pyxel::app::output_mode
			constexpr std::array output_labels{"SDR", "HDR (scRGB)", "HDR10 (PQ)"};
			auto const label_of = [&](pyxel::app::output_mode mode) {
				auto const index = static_cast<size_t>(mode);
				return index < output_labels.size() ? output_labels[index] : "?";
			};
			auto const current = app.output();
			// only the modes the window can show
			if (ImGui::BeginCombo("Output", label_of(current))) {
				for (auto const mode : app.output_modes()) {
					auto const selected = mode == current;
					if (ImGui::Selectable(label_of(mode), selected)) app.set_output(mode);
					if (selected) ImGui::SetItemDefaultFocus();
				}
				ImGui::EndCombo();
			}
			if (current == pyxel::app::output_mode::sdr) return;

			auto from_display = !app.custom_levels();
			if (ImGui::Checkbox("Levels of the display", &from_display)) {
				// the display's, as a start for the sliders
				app.set_levels(from_display ? std::nullopt : std::optional{app.levels()});
			}
			auto levels = app.levels();
			ImGui::BeginDisabled(from_display);
			auto changed = ImGui::SliderFloat("Paper white", &levels.paper_white, 80.0f, 500.0f, "%.0f nits",
			                                  ImGuiSliderFlags_Logarithmic);
			changed |= ImGui::SliderFloat("Peak", &levels.peak, levels.paper_white, 10000.0f, "%.0f nits",
			                              ImGuiSliderFlags_Logarithmic);
			if (changed) {
				levels.peak = std::max(levels.peak, levels.paper_white);
				app.set_levels(levels);
			}
			ImGui::EndDisabled();
		}
	}  // namespace

	void gpu_perf::draw(application& app) {
		if (ImGui::Begin("GPU Perf")) {
			ImGui::Text("Framerate: %.1f fps", static_cast<double>(ImGui::GetIO().Framerate));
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

			draw_output(app);
			if (app.loading()) ImGui::TextUnformatted("Loading...");
			ImGui::TextUnformatted("Aiming at:");
			ImGui::SameLine();
			if (auto const aimed = app.aimed_object(); aimed && *aimed < app.model().objects.size()) {
				ImGui::TextUnformatted(app.model().objects[*aimed].object.name.c_str());
			} else {
				ImGui::TextDisabled("%s", "(nothing)");
			}

			if (app.verbose_level() > 0) {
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
