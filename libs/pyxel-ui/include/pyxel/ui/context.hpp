// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <imgui.h>
#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <pyxel/app/backends.hpp>
#include <pyxel/handles.hpp>
#include <string>
#include <string_view>

namespace pyxel::ui {
	using imgui_context_ptr = c_ptr<ImGuiContext, ImGui::DestroyContext>;
	static_assert(sizeof(imgui_context_ptr) == sizeof(ImGuiContext*));

	struct context_options {
		// the content scale of the display, see app::window::content_scale()
		float scale{1.0f};
		bool docking{true};
		// the clipboard and the UI font of the OS; with none, ImGui keeps a
		// clipboard of its own, and the font is ProggyForever
		app::platform* platform{};
	};

	// The Dear ImGui context of the application, with its style, font (the
	// one of the OS, or ProggyForever) and docking. It is fed from the
	// engine events, in place of a platform backend of ImGui, and sends the
	// cursor shape and the text input back to the window of the frame. It
	// hands over the draw data (ImGui::GetDrawData()) at the end of each
	// frame and does not draw it, so it runs with no window and no GPU. The
	// layout goes to the loop, which keeps it with the settings; there is
	// no imgui.ini.
	class context : public app::ui {
	public:
		explicit context(context_options const& options = {});
		~context() override;

		context(context const&) = delete;
		context& operator=(context const&) = delete;

		void handle(app::event const& ev) override;
		void new_frame(app::window& target, app::seconds dt) override;
		void end_frame() override;
		// as ImGui tells it after the last frame
		bool wants_mouse() const noexcept override;
		bool wants_keyboard() const noexcept override;
		// ImGui's .ini text: the windows, the tables and the docks
		void load_layout(std::string_view text) override;
		std::optional<std::string> save_layout(bool always) override;

		// how long ImGui waits after a change of the layout, before it
		// lets save_layout() have it, in seconds
		static constexpr float layout_saving_rate = 0.25f;

		ImGuiContext* get() const noexcept { return ctx_.get(); }

	private:
		// what a gamepad holds, for ImGui's navigation; the gamepads are
		// merged, as if they were one
		struct gamepad_state {
			std::uint32_t buttons{};
			std::array<float, 6> axes{};
		};

		static char const* get_clipboard(ImGuiContext*);
		static void set_clipboard(ImGuiContext*, char const* text);
		static void set_ime_data(ImGuiContext*, ImGuiViewport*, ImGuiPlatformImeData* data);

		void handle_gamepads();
		void watch_selected_tabs();

		imgui_context_ptr ctx_;
		app::platform* platform_{};
		// the window of the frame going on; empty between the frames
		app::window* target_{};
		// the text get_clipboard() hands over, kept until the next call
		std::string clipboard_{};
		// the mouse buttons held, one bit for each ImGuiMouseButton
		unsigned mouse_buttons_{};
		std::map<input::gamepad_id, gamepad_state> gamepads_{};
		// the selected tabs of the dock nodes, hashed, as of the last frame
		std::optional<ImGuiID> selected_tabs_{};
	};
}  // namespace pyxel::ui
