// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include "panels/log.hpp"

#include <imgui.h>

namespace inspector::panels {
	namespace {
		// #800; the theme of ImGui has no color for errors
		constexpr ImVec4 error_color{0x88 / 255.0f, 0.0f, 0.0f, 1.0f};
	}  // namespace

	void log::draw() {
		if (ImGui::Begin("Log")) {
			// the pane takes the whole window, and scrolls on its own
			if (ImGui::BeginChild("lines", ImVec2{0.0f, 0.0f}, ImGuiChildFlags_None,
			                      ImGuiWindowFlags_HorizontalScrollbar)) {
				// at the end before the new lines came: stays at the end
				auto const follow = ImGui::GetScrollY() >= ImGui::GetScrollMaxY();
				for (auto const& [level, text] : lines_) {
					if (level == severity::error) ImGui::PushStyleColor(ImGuiCol_Text, error_color);
					ImGui::TextUnformatted(text.data(), text.data() + text.size());
					if (level == severity::error) ImGui::PopStyleColor();
				}
				if (follow && lines_.size() != drawn_) ImGui::SetScrollHereY(1.0f);
				drawn_ = lines_.size();
			}
			ImGui::EndChild();
		}
		ImGui::End();
	}
}  // namespace inspector::panels
