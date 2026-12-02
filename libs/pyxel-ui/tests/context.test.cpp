// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gtest/gtest.h>
#include <imgui_impl_null.h>
#include <imgui_internal.h>
#include <cfloat>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <initializer_list>
#include <optional>
#include <pyxel/ui/context.hpp>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace pyxel::ui::testing {
	namespace {
		using null_renderer = init_guard<ImGui_ImplNullRender_Shutdown>;
		using input::key;
		using input::modifier;

		struct fake_window : app::window {
			std::vector<app::cursor> cursors{};
			std::vector<std::optional<app::text_area>> text_inputs{};

			app::window_id id() const noexcept override { return 1; }
			app::extent size() const noexcept override { return {640, 400}; }
			app::extent pixel_size() const noexcept override { return {1280, 800}; }
			float content_scale() const noexcept override { return 2.0f; }
			bool minimized() const noexcept override { return false; }
			void show() override {}
			void set_title(std::string const&) override {}
			void set_cursor(app::cursor shape) override { cursors.push_back(shape); }
			void text_input(std::optional<app::text_area> const& area) override { text_inputs.push_back(area); }
		};

		struct fake_platform : app::platform {
			std::string text{};
			std::optional<app::font_file> font{};
			void poll(std::vector<app::event>&) override {}
			void idle() override {}
			std::optional<app::font_file> ui_font() override { return font; }
			std::string clipboard() const override { return text; }
			void set_clipboard(std::string_view value) override { text = value; }
		};

		std::vector<std::uint8_t> read_file(char const* path) {
			std::ifstream in{path, std::ios::binary};
			// not through std::istreambuf_iterator: inlined at -O2 and up, it
			// trips GCC's -Wnull-dereference inside <streambuf>
			std::ostringstream buffer{};
			buffer << in.rdbuf();
			auto const bytes = std::move(buffer).str();
			return {bytes.begin(), bytes.end()};
		}

		constexpr key operator+(key code, int offset) noexcept {
			return static_cast<key>(static_cast<int>(code) + offset);
		}

		constexpr ImGuiKey operator+(ImGuiKey code, int offset) noexcept {
			return static_cast<ImGuiKey>(static_cast<int>(code) + offset);
		}

		// every key of the engine, with the ImGui key it is
		std::vector<std::pair<key, ImGuiKey>> all_keys() {
			std::vector<std::pair<key, ImGuiKey>> result{
			    {key::escape, ImGuiKey_Escape},
			    {key::enter, ImGuiKey_Enter},
			    {key::tab, ImGuiKey_Tab},
			    {key::backspace, ImGuiKey_Backspace},
			    {key::space, ImGuiKey_Space},
			    {key::minus, ImGuiKey_Minus},
			    {key::equals, ImGuiKey_Equal},
			    {key::insert, ImGuiKey_Insert},
			    {key::del, ImGuiKey_Delete},
			    {key::home, ImGuiKey_Home},
			    {key::end, ImGuiKey_End},
			    {key::page_up, ImGuiKey_PageUp},
			    {key::page_down, ImGuiKey_PageDown},
			    {key::left, ImGuiKey_LeftArrow},
			    {key::right, ImGuiKey_RightArrow},
			    {key::up, ImGuiKey_UpArrow},
			    {key::down, ImGuiKey_DownArrow},
			    {key::left_shift, ImGuiKey_LeftShift},
			    {key::right_shift, ImGuiKey_RightShift},
			    {key::left_ctrl, ImGuiKey_LeftCtrl},
			    {key::right_ctrl, ImGuiKey_RightCtrl},
			    {key::left_alt, ImGuiKey_LeftAlt},
			    {key::right_alt, ImGuiKey_RightAlt},
			    {key::grave, ImGuiKey_GraveAccent},
			    {key::left_bracket, ImGuiKey_LeftBracket},
			    {key::right_bracket, ImGuiKey_RightBracket},
			    {key::backslash, ImGuiKey_Backslash},
			    {key::semicolon, ImGuiKey_Semicolon},
			    {key::apostrophe, ImGuiKey_Apostrophe},
			    {key::comma, ImGuiKey_Comma},
			    {key::period, ImGuiKey_Period},
			    {key::slash, ImGuiKey_Slash},
			    {key::non_us_backslash, ImGuiKey_Oem102},
			    {key::caps_lock, ImGuiKey_CapsLock},
			    {key::scroll_lock, ImGuiKey_ScrollLock},
			    {key::num_lock, ImGuiKey_NumLock},
			    {key::print_screen, ImGuiKey_PrintScreen},
			    {key::pause, ImGuiKey_Pause},
			    {key::menu, ImGuiKey_Menu},
			    {key::left_super, ImGuiKey_LeftSuper},
			    {key::right_super, ImGuiKey_RightSuper},
			    {key::keypad_period, ImGuiKey_KeypadDecimal},
			    {key::keypad_divide, ImGuiKey_KeypadDivide},
			    {key::keypad_multiply, ImGuiKey_KeypadMultiply},
			    {key::keypad_minus, ImGuiKey_KeypadSubtract},
			    {key::keypad_plus, ImGuiKey_KeypadAdd},
			    {key::keypad_enter, ImGuiKey_KeypadEnter},
			    {key::keypad_equals, ImGuiKey_KeypadEqual},
			};
			for (int index = 0; index < 26; ++index)
				result.emplace_back(key::a + index, ImGuiKey_A + index);
			for (int index = 0; index < 10; ++index) {
				result.emplace_back(key::digit_0 + index, ImGuiKey_0 + index);
				result.emplace_back(key::keypad_0 + index, ImGuiKey_Keypad0 + index);
			}
			for (int index = 0; index < 12; ++index) {
				result.emplace_back(key::f1 + index, ImGuiKey_F1 + index);
				result.emplace_back(key::f13 + index, ImGuiKey_F13 + index);
			}
			return result;
		}

		// a context with no file to keep its settings in, drawn by nobody
		struct headless : ::testing::Test {
			fake_platform platform{};
			fake_window window{};
			context ui{{.platform = &platform}};
			// after the context, which it needs to be the current one
			null_renderer renderer{ImGui_ImplNullRender_Init()};

			void SetUp() override { ASSERT_TRUE(renderer); }

			// the events reach ImGui with the next frame
			void frame(std::initializer_list<app::event> events = {}) {
				for (auto const& ev : events)
					ui.handle(ev);
				ui.new_frame(window, app::seconds{0.016f});
			}

			void end() { ui.end_frame(); }
		};
	}  // namespace

	TEST(context, configures_imgui) {
		context ui{{.scale = 2.0f}};
		ASSERT_EQ(ui.get(), ImGui::GetCurrentContext());

		auto const& io = ImGui::GetIO();
		EXPECT_TRUE(io.ConfigFlags & ImGuiConfigFlags_DockingEnable);
		EXPECT_TRUE(io.ConfigFlags & ImGuiConfigFlags_NavEnableKeyboard);
		EXPECT_TRUE(io.BackendFlags & ImGuiBackendFlags_HasMouseCursors);
		EXPECT_FALSE(io.BackendFlags & ImGuiBackendFlags_HasGamepad);
		EXPECT_EQ(2.0f, ImGui::GetStyle().FontScaleDpi);
		EXPECT_EQ(std::string_view{"pyxel-ui"}, io.BackendPlatformName);
		// the layout goes to the loop
		EXPECT_EQ(nullptr, io.IniFilename);
	}

	TEST(context, layout_is_loaded) {
		context ui{};
		ui.load_layout("[Window][panel]\nPos=10,20\nSize=300,200\nCollapsed=0\n");
		auto const saved = ui.save_layout(true);
		ASSERT_TRUE(saved);
		EXPECT_NE(std::string::npos, saved->find("[Window][panel]\nPos=10,20\nSize=300,200\n")) << *saved;
		EXPECT_FALSE(ui.save_layout(false));
	}

	TEST(context, proggy_forever_without_a_font_of_the_os) {
		context ui{};
		auto const& fonts = ImGui::GetIO().Fonts->Fonts;
		ASSERT_EQ(fonts.Size, 1);
		ASSERT_GE(fonts[0]->Sources.Size, 1);
		EXPECT_EQ(std::string_view{fonts[0]->Sources[0]->Name}, "ProggyForever.ttf");
	}

	TEST(context, font_of_the_os) {
		fake_platform platform{};
		platform.font = app::font_file{
		    // longer than ImFontConfig::Name, which keeps the start of it
		    .name = "Proggy Clean, as the font of an OS with very long names",
		    .data = read_file(PYXEL_TEST_FONT),
		    .size = 13.0f,
		};
		ASSERT_FALSE(platform.font->data.empty()) << PYXEL_TEST_FONT;

		context ui{{.platform = &platform}};
		auto const& fonts = ImGui::GetIO().Fonts->Fonts;
		ASSERT_EQ(fonts.Size, 1);
		ASSERT_GE(fonts[0]->Sources.Size, 1);
		auto const* source = fonts[0]->Sources[0];
		auto const name = std::string_view{source->Name};
		EXPECT_EQ(name.size(), sizeof(source->Name) - 1);
		EXPECT_TRUE(platform.font->name.starts_with(name)) << name;
		EXPECT_EQ(source->SizePixels, 13.0f);
	}

	TEST(context, no_docking) {
		context ui{{.docking = false}};
		EXPECT_FALSE(ImGui::GetIO().ConfigFlags & ImGuiConfigFlags_DockingEnable);
	}

	TEST(context, headless_frame) {
		context ui{};
		null_renderer renderer{ImGui_ImplNullRender_Init()};
		ASSERT_TRUE(renderer);

		fake_window window{};
		for (auto dt : {0.0f, 0.25f}) {
			ui.new_frame(window, app::seconds{dt});

			auto const& io = ImGui::GetIO();
			EXPECT_EQ(640.0f, io.DisplaySize.x);
			EXPECT_EQ(400.0f, io.DisplaySize.y);
			EXPECT_EQ(2.0f, io.DisplayFramebufferScale.x);
			EXPECT_EQ(2.0f, io.DisplayFramebufferScale.y);
			EXPECT_GT(io.DeltaTime, 0.0f);

			ImGui::Begin("panel");
			ImGui::TextUnformatted("text");
			ImGui::End();
			ui.end_frame();

			auto const* draw_data = ImGui::GetDrawData();
			ASSERT_NE(nullptr, draw_data);
			EXPECT_TRUE(draw_data->Valid);
		}
		EXPECT_EQ(0.25f, ImGui::GetIO().DeltaTime);
		// a new window is hidden for its first frame, while it gets measured
		EXPECT_GT(ImGui::GetDrawData()->TotalVtxCount, 0);
	}

	TEST_F(headless, keys_go_by_their_labels) {
		// Ctrl and the key typing Z, where the US layout has Y
		frame({app::key_pressed{.key = key::left_ctrl, .modifiers = modifier::ctrl, .label = key::left_ctrl},
		       app::key_pressed{.key = key::y, .modifiers = modifier::ctrl, .label = key::z}});
		EXPECT_TRUE(ImGui::IsKeyDown(ImGuiKey_Z));
		EXPECT_FALSE(ImGui::IsKeyDown(ImGuiKey_Y));
		EXPECT_TRUE(ImGui::IsKeyDown(ImGuiKey_LeftCtrl));
		EXPECT_TRUE(ImGui::GetIO().KeyCtrl);
		EXPECT_FALSE(ImGui::GetIO().KeyShift);
		end();

		frame({app::key_released{.key = key::y, .modifiers = modifier::ctrl, .label = key::z},
		       app::key_released{.key = key::left_ctrl}});
		EXPECT_FALSE(ImGui::IsKeyDown(ImGuiKey_Z));
		EXPECT_FALSE(ImGui::GetIO().KeyCtrl);
		end();

		// with no label, the place
		frame({app::key_pressed{.key = key::keypad_enter, .modifiers = modifier::super}});
		EXPECT_TRUE(ImGui::IsKeyDown(ImGuiKey_KeypadEnter));
		EXPECT_TRUE(ImGui::GetIO().KeySuper);
		end();
	}

	TEST_F(headless, focus_lost_lets_go_of_the_keys) {
		frame({app::key_pressed{.key = key::a}});
		EXPECT_TRUE(ImGui::IsKeyDown(ImGuiKey_A));
		end();

		frame({app::window_focus_lost{}});
		EXPECT_FALSE(ImGui::IsKeyDown(ImGuiKey_A));
		end();
	}

	TEST_F(headless, focus_gained) {
		frame({app::window_focus_lost{}});
		EXPECT_TRUE(ImGui::GetIO().AppFocusLost);
		end();

		frame({app::window_focus_gained{}});
		EXPECT_FALSE(ImGui::GetIO().AppFocusLost);
		end();
	}

	TEST_F(headless, every_key_reaches_imgui) {
		for (auto const& [code, expected] : all_keys()) {
			frame({app::key_pressed{.key = code}});
			EXPECT_TRUE(ImGui::IsKeyDown(expected)) << ImGui::GetKeyName(expected);
			end();

			frame({app::key_released{.key = code}});
			EXPECT_FALSE(ImGui::IsKeyDown(expected)) << ImGui::GetKeyName(expected);
			end();
		}
	}

	TEST_F(headless, unknown_key_only_moves_the_modifiers) {
		frame({app::key_pressed{.key = key::unknown, .modifiers = modifier::shift}});
		EXPECT_TRUE(ImGui::GetIO().KeyShift);
		for (auto const& [code, expected] : all_keys()) {
			if (expected == ImGuiKey_LeftShift || expected == ImGuiKey_RightShift) continue;
			EXPECT_FALSE(ImGui::IsKeyDown(expected)) << ImGui::GetKeyName(expected);
		}
		end();
	}

	TEST_F(headless, events_of_the_loop_are_not_for_imgui) {
		frame({app::quit_requested{}, app::window_close_requested{}, app::window_state_changed{}});
		EXPECT_FALSE(ImGui::GetIO().AppFocusLost);
		end();
	}

	TEST_F(headless, text_typed) {
		frame({app::text_entered{.text = "\xC5\xBC"}});  // z with a dot above
		auto const& queue = ImGui::GetIO().InputQueueCharacters;
		ASSERT_EQ(queue.Size, 1);
		EXPECT_EQ(queue[0], 0x017C);
		end();
	}

	TEST_F(headless, mouse_where_the_pointer_is) {
		frame({app::mouse_moved{.dx = 1.0f, .x = 100.0f, .y = 50.0f}});
		EXPECT_EQ(ImGui::GetIO().MousePos.x, 100.0f);
		EXPECT_EQ(ImGui::GetIO().MousePos.y, 50.0f);
		end();

		frame({app::mouse_button_pressed{.button = input::mouse_button::right, .x = 120.0f, .y = 60.0f}});
		EXPECT_TRUE(ImGui::IsMouseDown(ImGuiMouseButton_Right));
		EXPECT_EQ(ImGui::GetIO().MousePos.x, 120.0f);
		end();

		// dragged outside of the window: the pointer stays known
		frame({app::mouse_left{}});
		EXPECT_EQ(ImGui::GetIO().MousePos.x, 120.0f);
		end();

		frame({app::mouse_button_released{.button = input::mouse_button::right, .x = 700.0f, .y = 60.0f}});
		EXPECT_FALSE(ImGui::IsMouseDown(ImGuiMouseButton_Right));
		end();

		frame({app::mouse_left{}});
		EXPECT_FALSE(ImGui::IsMousePosValid());
		end();
	}

	TEST_F(headless, every_mouse_button) {
		using input::mouse_button;
		static constexpr std::pair<mouse_button, int> buttons[] = {
		    {mouse_button::left, ImGuiMouseButton_Left},
		    {mouse_button::right, ImGuiMouseButton_Right},
		    {mouse_button::middle, ImGuiMouseButton_Middle},
		    {mouse_button::x1, 3},
		    {mouse_button::x2, 4},
		};
		for (auto const& [button, expected] : buttons) {
			frame({app::mouse_button_pressed{.button = button, .x = 10.0f, .y = 10.0f}});
			EXPECT_TRUE(ImGui::IsMouseDown(expected)) << expected;
			end();

			frame({app::mouse_button_released{.button = button, .x = 10.0f, .y = 10.0f}});
			EXPECT_FALSE(ImGui::IsMouseDown(expected)) << expected;
			end();
		}

		// a button ImGui has no place for, e.g. from a newer backend
		frame({app::mouse_button_pressed{.button = static_cast<mouse_button>(42), .x = 30.0f, .y = 40.0f}});
		EXPECT_NE(ImGui::GetIO().MousePos.x, 30.0f);
		for (int index = 0; index < ImGuiMouseButton_COUNT; ++index)
			EXPECT_FALSE(ImGui::IsMouseDown(index)) << index;
		end();
	}

	TEST_F(headless, wants_the_mouse_over_a_panel) {
		EXPECT_FALSE(ui.wants_mouse());
		EXPECT_FALSE(ui.wants_keyboard());

		char buffer[16]{};
		for (int index = 0; index < 3; ++index) {
			frame({app::mouse_moved{.x = 50.0f, .y = 50.0f}});
			ImGui::SetNextWindowPos({10.0f, 10.0f});
			ImGui::SetNextWindowSize({200.0f, 100.0f});
			ImGui::Begin("panel");
			if (index == 0) ImGui::SetKeyboardFocusHere();
			ImGui::InputText("text", buffer, sizeof(buffer));
			ImGui::End();
			end();
		}
		EXPECT_TRUE(ui.wants_mouse());
		EXPECT_TRUE(ui.wants_keyboard());
	}

	TEST_F(headless, wheel_as_the_os_scrolls) {
		frame({app::mouse_wheel_scrolled{.dx = 1.0f, .dy = 2.0f}});
		EXPECT_EQ(ImGui::GetIO().MouseWheel, 2.0f);
		EXPECT_EQ(ImGui::GetIO().MouseWheelH, -1.0f);
		end();

		frame({app::mouse_wheel_scrolled{.dy = 2.0f, .flipped = true}});
		EXPECT_EQ(ImGui::GetIO().MouseWheel, -2.0f);
		end();
	}

	TEST_F(headless, gamepads_merged) {
		using input::gamepad_axis;
		using input::gamepad_button;

		frame({app::gamepad_button_pressed{.gamepad = 1, .button = gamepad_button::south},
		       app::gamepad_axis_moved{.gamepad = 2, .axis = gamepad_axis::left_y, .value = 1.0f},
		       app::gamepad_axis_moved{.gamepad = 2, .axis = gamepad_axis::right_x, .value = -0.1f}});
		EXPECT_TRUE(ImGui::GetIO().BackendFlags & ImGuiBackendFlags_HasGamepad);
		EXPECT_TRUE(ImGui::IsKeyDown(ImGuiKey_GamepadFaceDown));
		// +Y is up on the sticks
		EXPECT_TRUE(ImGui::IsKeyDown(ImGuiKey_GamepadLStickUp));
		EXPECT_FLOAT_EQ(ImGui::GetIO().KeysData[ImGuiKey_GamepadLStickUp - ImGuiKey_NamedKey_BEGIN].AnalogValue, 1.0f);
		EXPECT_FALSE(ImGui::IsKeyDown(ImGuiKey_GamepadLStickDown));
		// in the dead zone
		EXPECT_FALSE(ImGui::IsKeyDown(ImGuiKey_GamepadRStickLeft));
		end();

		frame({app::gamepad_button_released{.gamepad = 1, .button = gamepad_button::south}});
		EXPECT_FALSE(ImGui::IsKeyDown(ImGuiKey_GamepadFaceDown));
		end();

		frame({app::gamepad_button_pressed{.gamepad = 1, .button = gamepad_button::south}});
		end();

		frame({app::gamepad_removed{.gamepad = 1}});
		EXPECT_FALSE(ImGui::IsKeyDown(ImGuiKey_GamepadFaceDown));
		EXPECT_TRUE(ImGui::IsKeyDown(ImGuiKey_GamepadLStickUp));
		end();

		frame({app::gamepad_removed{.gamepad = 2}});
		EXPECT_FALSE(ImGui::GetIO().BackendFlags & ImGuiBackendFlags_HasGamepad);
		EXPECT_FALSE(ImGui::IsKeyDown(ImGuiKey_GamepadLStickUp));
		end();
	}

	TEST_F(headless, cursor_of_the_frame) {
		frame();
		end();
		ASSERT_FALSE(window.cursors.empty());
		EXPECT_EQ(window.cursors.back(), app::cursor::arrow);

		frame();
		ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
		end();
		EXPECT_EQ(window.cursors.back(), app::cursor::pointer);

		frame();
		ImGui::GetIO().MouseDrawCursor = true;
		end();
		EXPECT_EQ(window.cursors.back(), app::cursor::hidden);
	}

	TEST_F(headless, every_cursor_shape) {
		static constexpr std::pair<ImGuiMouseCursor, app::cursor> shapes[] = {
		    {ImGuiMouseCursor_None, app::cursor::hidden},
		    {ImGuiMouseCursor_Arrow, app::cursor::arrow},
		    {ImGuiMouseCursor_TextInput, app::cursor::text},
		    {ImGuiMouseCursor_ResizeAll, app::cursor::move},
		    {ImGuiMouseCursor_ResizeNS, app::cursor::resize_ns},
		    {ImGuiMouseCursor_ResizeEW, app::cursor::resize_ew},
		    {ImGuiMouseCursor_ResizeNESW, app::cursor::resize_nesw},
		    {ImGuiMouseCursor_ResizeNWSE, app::cursor::resize_nwse},
		    {ImGuiMouseCursor_Hand, app::cursor::pointer},
		    {ImGuiMouseCursor_Wait, app::cursor::wait},
		    {ImGuiMouseCursor_Progress, app::cursor::progress},
		    {ImGuiMouseCursor_NotAllowed, app::cursor::not_allowed},
		};
		for (auto const& [shape, expected] : shapes) {
			frame();
			ImGui::SetMouseCursor(shape);
			end();
			ASSERT_FALSE(window.cursors.empty());
			EXPECT_EQ(window.cursors.back(), expected) << shape;
		}

		// a shape the window has no cursor for leaves the last one
		auto const count = window.cursors.size();
		frame();
		ImGui::SetMouseCursor(ImGuiMouseCursor_COUNT);
		end();
		EXPECT_EQ(window.cursors.size(), count);
	}

	TEST_F(headless, cursor_left_to_the_application) {
		ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
		frame();
		end();
		EXPECT_TRUE(window.cursors.empty());
	}

	TEST_F(headless, text_input_while_a_field_has_the_focus) {
		char buffer[16]{};
		for (int index = 0; index < 3; ++index) {
			frame();
			ImGui::Begin("panel");
			if (index == 0) ImGui::SetKeyboardFocusHere();
			ImGui::InputText("text", buffer, sizeof(buffer));
			ImGui::End();
			end();
		}
		ASSERT_FALSE(window.text_inputs.empty());
		ASSERT_TRUE(window.text_inputs.back());
		EXPECT_GT(window.text_inputs.back()->height, 0);

		frame();
		ImGui::Begin("panel");
		ImGui::SetWindowFocus(nullptr);
		ImGui::End();
		end();
		frame();
		end();
		EXPECT_FALSE(window.text_inputs.back());
	}

	TEST_F(headless, clipboard_of_the_platform) {
		platform.text = "from the OS";
		frame();
		EXPECT_EQ(std::string_view{ImGui::GetClipboardText()}, "from the OS");
		ImGui::SetClipboardText("from ImGui");
		EXPECT_EQ(platform.text, "from ImGui");
		end();
	}

	TEST_F(headless, layout_after_a_change) {
		EXPECT_FALSE(ui.save_layout(false));

		std::optional<std::string> saved{};
		// ImGui waits a while after the change; at 16 ms a frame, 30 frames
		// are about 0.5 s
		for (int index = 0; index < 30 && !saved; ++index) {
			frame();
			ImGui::SetNextWindowPos({10.0f, 20.0f});
			ImGui::Begin("panel");
			ImGui::End();
			if (index == 0) ImGui::MarkIniSettingsDirty();
			end();
			saved = ui.save_layout(false);
		}
		ASSERT_TRUE(saved);
		EXPECT_NE(std::string::npos, saved->find("[Window][panel]\nPos=10,20\n")) << *saved;
		EXPECT_FALSE(ui.save_layout(false));
		EXPECT_EQ(saved, ui.save_layout(true));
	}

	TEST_F(headless, layout_after_another_tab) {
		// two tabs of one dock node; the last one docked is selected
		auto const panels = [&](bool build, bool focus_first = false) {
			frame();
			auto const dockspace = ImGui::DockSpaceOverViewport();
			if (focus_first) ImGui::SetNextWindowFocus();
			if (build) {
				ImGui::DockBuilderDockWindow("first", dockspace);
				ImGui::DockBuilderDockWindow("second", dockspace);
				ImGui::DockBuilderFinish(dockspace);
			}
			for (auto const* name : {"first", "second"}) {
				ImGui::Begin(name);
				ImGui::End();
			}
			end();
		};
		// ImGui waits a while after the change; at 16 ms a frame, 30 frames
		// are about 0.5 s
		auto const settled = [&] {
			std::optional<std::string> saved{};
			for (int index = 0; index < 30; ++index) {
				panels(false);
				if (auto text = ui.save_layout(false)) saved = std::move(text);
			}
			return saved;
		};

		panels(true);
		settled();
		auto const* const first = ImGui::FindWindowByName("first");
		ASSERT_NE(nullptr, first);
		ASSERT_NE(nullptr, first->DockNode);
		ASSERT_NE(first->TabId, first->DockNode->SelectedTabId);

		panels(false, true);
		auto const saved = settled();
		ASSERT_TRUE(saved);
		char selected[32]{};
		std::snprintf(selected, sizeof(selected), " Selected=0x%08X", first->TabId);
		EXPECT_NE(std::string::npos, saved->find(selected)) << *saved;
	}
}  // namespace pyxel::ui::testing
