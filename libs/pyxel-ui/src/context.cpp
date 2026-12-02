// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <imgui_internal.h>
#include <algorithm>
#include <cfloat>
#include <cstddef>
#include <cstring>
#include <optional>
#include <pyxel/ui/context.hpp>
#include <string>
#include <type_traits>
#include <utility>
#include <variant>

namespace pyxel::ui {
	namespace {
		constexpr float fallback_dt = 1.0f / 60.0f;
		// SDL_gamepad.h suggests 8000 of 32767; ImGui's own backends use it
		constexpr float stick_dead_zone = 8000.0f / 32767.0f;

		template <class... Ts>
		struct overloaded : Ts... {
			using Ts::operator()...;
		};

		ImGuiKey to_imgui(input::key code) noexcept {
			using input::key;
			if (code >= key::a && code <= key::z)
				return static_cast<ImGuiKey>(ImGuiKey_A + (static_cast<int>(code) - static_cast<int>(key::a)));
			if (code >= key::digit_0 && code <= key::digit_9)
				return static_cast<ImGuiKey>(ImGuiKey_0 + (static_cast<int>(code) - static_cast<int>(key::digit_0)));
			if (code >= key::f1 && code <= key::f12)
				return static_cast<ImGuiKey>(ImGuiKey_F1 + (static_cast<int>(code) - static_cast<int>(key::f1)));
			if (code >= key::f13 && code <= key::f24)
				return static_cast<ImGuiKey>(ImGuiKey_F13 + (static_cast<int>(code) - static_cast<int>(key::f13)));
			if (code >= key::keypad_0 && code <= key::keypad_9) {
				return static_cast<ImGuiKey>(ImGuiKey_Keypad0 +
				                             (static_cast<int>(code) - static_cast<int>(key::keypad_0)));
			}

			switch (code) {
				case key::escape:
					return ImGuiKey_Escape;
				case key::enter:
					return ImGuiKey_Enter;
				case key::tab:
					return ImGuiKey_Tab;
				case key::backspace:
					return ImGuiKey_Backspace;
				case key::space:
					return ImGuiKey_Space;
				case key::minus:
					return ImGuiKey_Minus;
				case key::equals:
					return ImGuiKey_Equal;
				case key::insert:
					return ImGuiKey_Insert;
				case key::del:
					return ImGuiKey_Delete;
				case key::home:
					return ImGuiKey_Home;
				case key::end:
					return ImGuiKey_End;
				case key::page_up:
					return ImGuiKey_PageUp;
				case key::page_down:
					return ImGuiKey_PageDown;
				case key::left:
					return ImGuiKey_LeftArrow;
				case key::right:
					return ImGuiKey_RightArrow;
				case key::up:
					return ImGuiKey_UpArrow;
				case key::down:
					return ImGuiKey_DownArrow;
				case key::left_shift:
					return ImGuiKey_LeftShift;
				case key::right_shift:
					return ImGuiKey_RightShift;
				case key::left_ctrl:
					return ImGuiKey_LeftCtrl;
				case key::right_ctrl:
					return ImGuiKey_RightCtrl;
				case key::left_alt:
					return ImGuiKey_LeftAlt;
				case key::right_alt:
					return ImGuiKey_RightAlt;
				case key::grave:
					return ImGuiKey_GraveAccent;
				case key::left_bracket:
					return ImGuiKey_LeftBracket;
				case key::right_bracket:
					return ImGuiKey_RightBracket;
				case key::backslash:
					return ImGuiKey_Backslash;
				case key::semicolon:
					return ImGuiKey_Semicolon;
				case key::apostrophe:
					return ImGuiKey_Apostrophe;
				case key::comma:
					return ImGuiKey_Comma;
				case key::period:
					return ImGuiKey_Period;
				case key::slash:
					return ImGuiKey_Slash;
				case key::non_us_backslash:
					return ImGuiKey_Oem102;
				case key::caps_lock:
					return ImGuiKey_CapsLock;
				case key::scroll_lock:
					return ImGuiKey_ScrollLock;
				case key::num_lock:
					return ImGuiKey_NumLock;
				case key::print_screen:
					return ImGuiKey_PrintScreen;
				case key::pause:
					return ImGuiKey_Pause;
				case key::menu:
					return ImGuiKey_Menu;
				case key::left_super:
					return ImGuiKey_LeftSuper;
				case key::right_super:
					return ImGuiKey_RightSuper;
				case key::keypad_period:
					return ImGuiKey_KeypadDecimal;
				case key::keypad_divide:
					return ImGuiKey_KeypadDivide;
				case key::keypad_multiply:
					return ImGuiKey_KeypadMultiply;
				case key::keypad_minus:
					return ImGuiKey_KeypadSubtract;
				case key::keypad_plus:
					return ImGuiKey_KeypadAdd;
				case key::keypad_enter:
					return ImGuiKey_KeypadEnter;
				case key::keypad_equals:
					return ImGuiKey_KeypadEqual;
				default:
					return ImGuiKey_None;
			}
		}

		// the shortcuts go by the label of the key, see app::key_pressed
		ImGuiKey to_imgui(input::key key, input::key label) noexcept {
			return to_imgui(label != input::key::unknown ? label : key);
		}

		int to_imgui(input::mouse_button button) noexcept {
			switch (button) {
				case input::mouse_button::left:
					return ImGuiMouseButton_Left;
				case input::mouse_button::right:
					return ImGuiMouseButton_Right;
				case input::mouse_button::middle:
					return ImGuiMouseButton_Middle;
				case input::mouse_button::x1:
					return 3;
				case input::mouse_button::x2:
					return 4;
			}
			return -1;
		}

		std::optional<app::cursor> to_cursor(ImGuiMouseCursor cursor) noexcept {
			switch (cursor) {
				case ImGuiMouseCursor_None:
					return app::cursor::hidden;
				case ImGuiMouseCursor_Arrow:
					return app::cursor::arrow;
				case ImGuiMouseCursor_TextInput:
					return app::cursor::text;
				case ImGuiMouseCursor_ResizeAll:
					return app::cursor::move;
				case ImGuiMouseCursor_ResizeNS:
					return app::cursor::resize_ns;
				case ImGuiMouseCursor_ResizeEW:
					return app::cursor::resize_ew;
				case ImGuiMouseCursor_ResizeNESW:
					return app::cursor::resize_nesw;
				case ImGuiMouseCursor_ResizeNWSE:
					return app::cursor::resize_nwse;
				case ImGuiMouseCursor_Hand:
					return app::cursor::pointer;
				case ImGuiMouseCursor_Wait:
					return app::cursor::wait;
				case ImGuiMouseCursor_Progress:
					return app::cursor::progress;
				case ImGuiMouseCursor_NotAllowed:
					return app::cursor::not_allowed;
				default:
					return std::nullopt;
			}
		}

		bool has(input::modifier mods, input::modifier flag) noexcept {
			using U = std::underlying_type_t<input::modifier>;
			return (static_cast<U>(mods) & static_cast<U>(flag)) != 0;
		}

		void add_key(ImGuiIO& io, input::key key, input::key label, input::modifier mods, bool down) {
			io.AddKeyEvent(ImGuiMod_Ctrl, has(mods, input::modifier::ctrl));
			io.AddKeyEvent(ImGuiMod_Shift, has(mods, input::modifier::shift));
			io.AddKeyEvent(ImGuiMod_Alt, has(mods, input::modifier::alt));
			io.AddKeyEvent(ImGuiMod_Super, has(mods, input::modifier::super));
			if (auto const imgui_key = to_imgui(key, label); imgui_key != ImGuiKey_None)
				io.AddKeyEvent(imgui_key, down);
		}

		void add_mouse_button(ImGuiIO& io, unsigned& held, input::mouse_button button, float x, float y, bool down) {
			auto const index = to_imgui(button);
			if (index < 0) return;
			io.AddMouseSourceEvent(ImGuiMouseSource_Mouse);
			io.AddMousePosEvent(x, y);
			io.AddMouseButtonEvent(index, down);
			auto const bit = 1u << static_cast<unsigned>(index);
			held = down ? held | bit : held & ~bit;
		}

		constexpr std::uint32_t bit_of(input::gamepad_button button) noexcept {
			return std::uint32_t{1} << static_cast<unsigned>(button);
		}

		constexpr std::size_t index_of(input::gamepad_axis axis) noexcept { return static_cast<std::size_t>(axis); }

		// 0 in the dead zone, 1 at the end, as ImGui's own backends have it
		float past_dead_zone(float value) noexcept {
			return std::clamp((value - stick_dead_zone) / (1.0f - stick_dead_zone), 0.0f, 1.0f);
		}

		struct gamepad_key {
			ImGuiKey key{};
			input::gamepad_button button{};
		};

		constexpr gamepad_key gamepad_buttons[] = {
		    {ImGuiKey_GamepadStart, input::gamepad_button::start},
		    {ImGuiKey_GamepadBack, input::gamepad_button::back},
		    {ImGuiKey_GamepadFaceLeft, input::gamepad_button::west},
		    {ImGuiKey_GamepadFaceRight, input::gamepad_button::east},
		    {ImGuiKey_GamepadFaceUp, input::gamepad_button::north},
		    {ImGuiKey_GamepadFaceDown, input::gamepad_button::south},
		    {ImGuiKey_GamepadDpadLeft, input::gamepad_button::dpad_left},
		    {ImGuiKey_GamepadDpadRight, input::gamepad_button::dpad_right},
		    {ImGuiKey_GamepadDpadUp, input::gamepad_button::dpad_up},
		    {ImGuiKey_GamepadDpadDown, input::gamepad_button::dpad_down},
		    {ImGuiKey_GamepadL1, input::gamepad_button::left_shoulder},
		    {ImGuiKey_GamepadR1, input::gamepad_button::right_shoulder},
		    {ImGuiKey_GamepadL3, input::gamepad_button::left_stick},
		    {ImGuiKey_GamepadR3, input::gamepad_button::right_stick},
		};

		// a direction of a stick, or a trigger: the axis, which way it is
		// pushed, and whether it has a dead zone
		struct gamepad_analog {
			ImGuiKey key;
			input::gamepad_axis axis;
			float sign;
			bool stick;
		};

		// the sticks have +Y up (see input::gamepad_axis)
		constexpr gamepad_analog gamepad_analogs[] = {
		    {ImGuiKey_GamepadL2, input::gamepad_axis::left_trigger, 1.0f, false},
		    {ImGuiKey_GamepadR2, input::gamepad_axis::right_trigger, 1.0f, false},
		    {ImGuiKey_GamepadLStickLeft, input::gamepad_axis::left_x, -1.0f, true},
		    {ImGuiKey_GamepadLStickRight, input::gamepad_axis::left_x, 1.0f, true},
		    {ImGuiKey_GamepadLStickUp, input::gamepad_axis::left_y, 1.0f, true},
		    {ImGuiKey_GamepadLStickDown, input::gamepad_axis::left_y, -1.0f, true},
		    {ImGuiKey_GamepadRStickLeft, input::gamepad_axis::right_x, -1.0f, true},
		    {ImGuiKey_GamepadRStickRight, input::gamepad_axis::right_x, 1.0f, true},
		    {ImGuiKey_GamepadRStickUp, input::gamepad_axis::right_y, 1.0f, true},
		    {ImGuiKey_GamepadRStickDown, input::gamepad_axis::right_y, -1.0f, true},
		};
	}  // namespace

	namespace {
		// The font of the OS, if the platform knows it, or else
		// ProggyForever, embedded in ImGui. The atlas keeps the data of the
		// font for as long as it lives, and frees it with IM_FREE.
		void add_font(ImGuiIO& io, app::platform* platform) {
			if (auto font = platform ? platform->ui_font() : std::nullopt; font && !font->data.empty()) {
				auto const size = static_cast<int>(font->data.size());
				auto* data = IM_ALLOC(font->data.size());
				std::memcpy(data, font->data.data(), font->data.size());

				// zeroed, the name ends with a NUL, however long it is
				ImFontConfig config{};
				auto const name_size = std::min(font->name.size(), sizeof(config.Name) - 1);
				std::memcpy(config.Name, font->name.data(), name_size);
				config.FontNo = font->index;
				if (io.Fonts->AddFontFromMemoryTTF(data, size, font->size, &config)) return;
			}
			io.Fonts->AddFontDefaultVector();
		}
	}  // namespace

	context::context(context_options const& options) : platform_{options.platform} {
		IMGUI_CHECKVERSION();
		ctx_.reset(ImGui::CreateContext());

		ImGuiIO& io = ImGui::GetIO();
		io.BackendPlatformName = "pyxel-ui";
		io.BackendFlags |= ImGuiBackendFlags_HasMouseCursors;
		// the layout goes to the loop (see save_layout()), not to a file
		// of its own; asked for soon after it changes
		io.IniFilename = nullptr;
		io.IniSavingRate = layout_saving_rate;
		io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
		if (options.docking) io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
		add_font(io, platform_);

		ImGuiPlatformIO& platform_io = ImGui::GetPlatformIO();
		if (platform_) {
			platform_io.Platform_GetClipboardTextFn = get_clipboard;
			platform_io.Platform_SetClipboardTextFn = set_clipboard;
			platform_io.Platform_ClipboardUserData = this;
		}
		platform_io.Platform_SetImeDataFn = set_ime_data;
		platform_io.Platform_ImeUserData = this;

		ImGui::StyleColorsDark();  // TODO: follow the OS theme

		ImGuiStyle& style = ImGui::GetStyle();
		style.ScaleAllSizes(options.scale);
		style.FontScaleDpi = options.scale;
	}

	context::~context() = default;

	void context::handle(app::event const& ev) {
		ImGui::SetCurrentContext(ctx_.get());
		ImGuiIO& io = ImGui::GetIO();

		std::visit(overloaded{
		               [&](app::window_focus_gained const&) { io.AddFocusEvent(true); },
		               [&](app::window_focus_lost const&) { io.AddFocusEvent(false); },
		               [&](app::key_pressed const& e) { add_key(io, e.key, e.label, e.modifiers, true); },
		               [&](app::key_released const& e) { add_key(io, e.key, e.label, e.modifiers, false); },
		               [&](app::text_entered const& e) { io.AddInputCharactersUTF8(e.text.c_str()); },
		               [&](app::mouse_moved const& e) {
			               io.AddMouseSourceEvent(ImGuiMouseSource_Mouse);
			               io.AddMousePosEvent(e.x, e.y);
		               },
		               [&](app::mouse_left const&) {
			               // a drag goes on outside of the window; the OS keeps
			               // sending where the pointer is until it is let go
			               if (!mouse_buttons_) io.AddMousePosEvent(-FLT_MAX, -FLT_MAX);
		               },
		               [&](app::mouse_button_pressed const& e) {
			               add_mouse_button(io, mouse_buttons_, e.button, e.x, e.y, true);
		               },
		               [&](app::mouse_button_released const& e) {
			               add_mouse_button(io, mouse_buttons_, e.button, e.x, e.y, false);
		               },
		               [&](app::mouse_wheel_scrolled const& e) {
			               // as the OS has it, with +X to the left
			               auto const flip = e.flipped ? -1.0f : 1.0f;
			               io.AddMouseSourceEvent(ImGuiMouseSource_Mouse);
			               io.AddMouseWheelEvent(-e.dx * flip, e.dy * flip);
		               },
		               [&](app::gamepad_button_pressed const& e) {
			               gamepads_[e.gamepad].buttons |= bit_of(e.button);
			               handle_gamepads();
		               },
		               [&](app::gamepad_button_released const& e) {
			               gamepads_[e.gamepad].buttons &= ~bit_of(e.button);
			               handle_gamepads();
		               },
		               [&](app::gamepad_axis_moved const& e) {
			               gamepads_[e.gamepad].axes[index_of(e.axis)] = e.value;
			               handle_gamepads();
		               },
		               [&](app::gamepad_removed const& e) {
			               gamepads_.erase(e.gamepad);
			               handle_gamepads();
		               },
		               [](auto const&) {},
		           },
		           ev);
	}

	// Every gamepad is merged into the one ImGui knows: a button is held, if
	// any gamepad holds it, a stick is pushed as far as the farthest one.
	void context::handle_gamepads() {
		ImGuiIO& io = ImGui::GetIO();
		if (gamepads_.empty()) {
			io.BackendFlags &= ~ImGuiBackendFlags_HasGamepad;
		} else {
			io.BackendFlags |= ImGuiBackendFlags_HasGamepad;
		}

		for (auto const& [key, button] : gamepad_buttons) {
			auto const held = std::ranges::any_of(
			    gamepads_, [bit = bit_of(button)](auto const& pad) { return (pad.second.buttons & bit) != 0; });
			io.AddKeyEvent(key, held);
		}

		for (auto const& [key, axis, sign, stick] : gamepad_analogs) {
			float value = 0.0f;
			for (auto const& [id, pad] : gamepads_) {
				auto const pushed = pad.axes[index_of(axis)] * sign;
				value = std::max(value, stick ? past_dead_zone(pushed) : std::clamp(pushed, 0.0f, 1.0f));
			}
			io.AddKeyAnalogEvent(key, value > 0.1f, value);
		}
	}

	void context::new_frame(app::window& target, app::seconds dt) {
		ImGui::SetCurrentContext(ctx_.get());
		target_ = &target;

		auto const size = target.size();
		auto const pixels = target.pixel_size();

		ImGuiIO& io = ImGui::GetIO();
		io.DisplaySize = ImVec2{static_cast<float>(size.width), static_cast<float>(size.height)};
		if (size.width > 0 && size.height > 0) {
			io.DisplayFramebufferScale = ImVec2{static_cast<float>(pixels.width) / static_cast<float>(size.width),
			                                    static_cast<float>(pixels.height) / static_cast<float>(size.height)};
		}
		io.DeltaTime = dt.count() > 0.0f ? dt.count() : fallback_dt;

		ImGui::NewFrame();
	}

	// ImGui::Render() tells set_ime_data() about the text input; the cursor
	// is the one of the frame, unless the application draws it itself
	void context::end_frame() {
		ImGui::SetCurrentContext(ctx_.get());
		watch_selected_tabs();
		ImGui::Render();

		ImGuiIO const& io = ImGui::GetIO();
		if (target_ && !(io.ConfigFlags & ImGuiConfigFlags_NoMouseCursorChange)) {
			auto const shape =
			    io.MouseDrawCursor ? std::optional{app::cursor::hidden} : to_cursor(ImGui::GetMouseCursor());
			if (shape) target_->set_cursor(*shape);
		}
		target_ = nullptr;
	}

	// ImGui keeps the selected tab of each dock node in the layout, but
	// choosing another tab does not mark the layout as changed, so the
	// choice would be saved only with the next change of something else
	void context::watch_selected_tabs() {
		ImGuiID hash = 0;
		for (auto const& entry : ctx_->DockContext.Nodes.Data) {
			auto const* const node = static_cast<ImGuiDockNode const*>(entry.val_p);
			if (!node) continue;
			hash = ImHashData(&node->ID, sizeof(node->ID), hash);
			hash = ImHashData(&node->SelectedTabId, sizeof(node->SelectedTabId), hash);
		}
		if (selected_tabs_ && *selected_tabs_ != hash) ImGui::MarkIniSettingsDirty();
		selected_tabs_ = hash;
	}

	void context::load_layout(std::string_view text) {
		ImGui::SetCurrentContext(ctx_.get());
		ImGui::LoadIniSettingsFromMemory(text.data(), text.size());
	}

	std::optional<std::string> context::save_layout(bool always) {
		ImGui::SetCurrentContext(ctx_.get());
		ImGuiIO& io = ImGui::GetIO();
		if (!always && !io.WantSaveIniSettings) return std::nullopt;
		io.WantSaveIniSettings = false;
		return std::string{ImGui::SaveIniSettingsToMemory()};
	}

	bool context::wants_mouse() const noexcept {
		ImGui::SetCurrentContext(ctx_.get());
		return ImGui::GetIO().WantCaptureMouse;
	}

	bool context::wants_keyboard() const noexcept {
		ImGui::SetCurrentContext(ctx_.get());
		return ImGui::GetIO().WantCaptureKeyboard;
	}

	char const* context::get_clipboard(ImGuiContext*) {
		auto* self = static_cast<context*>(ImGui::GetPlatformIO().Platform_ClipboardUserData);
		self->clipboard_ = self->platform_->clipboard();
		return self->clipboard_.c_str();
	}

	void context::set_clipboard(ImGuiContext*, char const* text) {
		auto const* self = static_cast<context*>(ImGui::GetPlatformIO().Platform_ClipboardUserData);
		self->platform_->set_clipboard(text ? text : "");
	}

	// ImGui calls it from the end of a frame, only when something changes
	void context::set_ime_data(ImGuiContext*, ImGuiViewport*, ImGuiPlatformImeData* data) {
		auto const* self = static_cast<context*>(ImGui::GetPlatformIO().Platform_ImeUserData);
		if (!self->target_) return;
		if (!data->WantVisible && !data->WantTextInput) {
			self->target_->text_input(std::nullopt);
			return;
		}
		self->target_->text_input(app::text_area{
		    .x = static_cast<int>(data->InputPos.x),
		    .y = static_cast<int>(data->InputPos.y),
		    .width = 1,
		    .height = static_cast<int>(data->InputLineHeight),
		});
	}
}  // namespace pyxel::ui
