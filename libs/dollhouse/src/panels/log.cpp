// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include "panels/log.hpp"

#include <imgui.h>

namespace house::panels {
	namespace {
		// the theme of ImGui has no colors for warnings and errors
		constexpr ImVec4 warning_color{0xD9 / 255.0f, 0x9A / 255.0f, 0x1E / 255.0f, 1.0f};  // #D99A1E
		constexpr ImVec4 error_color{0xFF / 255.0f, 0x33 / 255.0f, 0x33 / 255.0f, 1.0f};    // #FF3333

		ImVec4 const* color_of(log::severity level) noexcept {
			switch (level) {
				case log::severity::warning:
					return &warning_color;
				case log::severity::error:
					return &error_color;
				case log::severity::note:
					break;
			}
			return nullptr;
		}
	}  // namespace

	void log::draw(bool& open) {
		if (ImGui::Begin(title, &open)) {
			// the pane takes the whole window, and scrolls on its own
			if (ImGui::BeginChild("lines", ImVec2{0.0f, 0.0f}, ImGuiChildFlags_None,
			                      ImGuiWindowFlags_HorizontalScrollbar)) {
				// at the end before the new lines came: stays at the end
				auto const follow = ImGui::GetScrollY() >= ImGui::GetScrollMaxY();
				for (auto const& [level, text] : lines_) {
					auto const* color = color_of(level);
					if (color) ImGui::PushStyleColor(ImGuiCol_Text, *color);
					ImGui::TextUnformatted(text.data(), text.data() + text.size());
					if (color) ImGui::PopStyleColor();
				}
				if (follow && lines_.size() != drawn_) ImGui::SetScrollHereY(1.0f);
				drawn_ = lines_.size();
			}
			ImGui::EndChild();
		}
		ImGui::End();
	}
}  // namespace house::panels
