// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include <algorithm>
#include <fakes.hpp>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace pyxel::app::testing {
	using ::testing::ElementsAre;
	using ::testing::IsEmpty;

	struct test_app : application {
		journal& log;
		std::function<void(test_app&)> on_update{};
		std::function<std::unique_ptr<stack>()> make_stack{};
		bool init_result{true};
		std::optional<driver_hints> hints{};
		driver_hints received_hints{.preferred_api = gpu_api::native};
		std::optional<window_options> received_options{};

		explicit test_app(journal& log) : log{log} {}

		std::string_view name() const noexcept override { return "test-app"; }
		bool init(::args::args_view const&) override {
			log.push_back("init");
			return init_result;
		}
		driver_hints driver() const override { return hints ? *hints : application::driver(); }
		std::unique_ptr<stack> create_stack(window_options const& options, driver_hints const& driver) override {
			log.push_back("create_stack(" + options.title + ")");
			received_hints = driver;
			received_options = options;
			if (!make_stack) throw std::runtime_error{"no backends"};
			return make_stack();
		}
		void setup() override { log.push_back("setup"); }
		void on_event(event const& ev) override {
			log.push_back(std::holds_alternative<quit_requested>(ev) ? "event(quit)" : "event(close)");
		}
		void update(seconds) override {
			log.push_back("update");
			if (on_update) on_update(*this);
		}
		void draw_ui() override { log.push_back("draw_ui"); }
		void shutdown() override { log.push_back("shutdown"); }
	};

	TEST(loop, quits_before_first_frame) {
		journal log{};
		fake_stack backends{log};
		test_app app{log};

		EXPECT_EQ(0, app.run(backends));
		EXPECT_THAT(log, ElementsAre("describe", "setup", "poll", "event(quit)", "shutdown", "wait_idle"));
	}

	TEST(loop, frame_order) {
		journal log{};
		fake_stack backends{log};
		backends.platform_.script = {{}};
		test_app app{log};

		app.run(backends);
		EXPECT_THAT(log, ElementsAre("describe", "setup", "poll", "update", "new_frame", "draw_ui", "end_frame",
		                             "render", "poll", "event(quit)", "shutdown", "wait_idle"));
	}

	TEST(loop, no_ui) {
		journal log{};
		fake_stack backends{log};
		backends.with_ui = false;
		backends.platform_.script = {{}};
		test_app app{log};

		app.run(backends);
		EXPECT_THAT(log, ElementsAre("describe", "setup", "poll", "update", "render", "poll", "event(quit)", "shutdown",
		                             "wait_idle"));
	}

	TEST(loop, closing_other_window_goes_on) {
		journal log{};
		fake_stack backends{log};
		backends.platform_.script = {{window_close_requested{.window = 99}},
		                             {window_close_requested{.window = backends.window_.id_}}};
		test_app app{log};
		app.on_update = [](test_app& self) { self.log.push_back("(frame)"); };

		app.run(backends);
		EXPECT_THAT(
		    log, ElementsAre("describe", "setup", "poll", "event(close)", "update", "(frame)", "new_frame", "draw_ui",
		                     "end_frame", "render", "poll", "event(close)", "shutdown", "wait_idle"));
	}

	TEST(loop, minimized_idles) {
		journal log{};
		fake_stack backends{log};
		backends.window_.minimized_ = true;
		backends.platform_.script = {{}, {}};
		test_app app{log};

		app.run(backends);
		EXPECT_THAT(log, ElementsAre("describe", "setup", "poll", "idle", "poll", "idle", "poll", "event(quit)",
		                             "shutdown", "wait_idle"));
	}

	TEST(loop, quit_from_update_finishes_frame) {
		journal log{};
		fake_stack backends{log};
		backends.platform_.script = {{}, {}, {}};
		test_app app{log};
		app.on_update = [](test_app& self) { self.quit(); };

		app.run(backends);
		EXPECT_THAT(log, ElementsAre("describe", "setup", "poll", "update", "new_frame", "draw_ui", "end_frame",
		                             "render", "poll", "shutdown", "wait_idle"));
	}

	TEST(loop, live_redraw_draws_inside_poll) {
		journal log{};
		fake_stack backends{log};
		backends.platform_.script = {{}};
		backends.platform_.live_redraws = 1;
		test_app app{log};

		app.run(backends);
		EXPECT_THAT(log, ElementsAre("describe", "setup", "poll", "update", "new_frame", "draw_ui", "end_frame",
		                             "render", "update", "new_frame", "draw_ui", "end_frame", "render", "poll",
		                             "event(quit)", "shutdown", "wait_idle"));
		EXPECT_FALSE(backends.platform_.redraw);
	}

	TEST(loop, live_redraw_skipped_while_minimized) {
		journal log{};
		fake_stack backends{log};
		backends.window_.minimized_ = true;
		backends.platform_.script = {{}};
		backends.platform_.live_redraws = 1;
		test_app app{log};

		app.run(backends);
		EXPECT_THAT(log,
		            ElementsAre("describe", "setup", "poll", "idle", "poll", "event(quit)", "shutdown", "wait_idle"));
	}

	TEST(loop, live_redraw_error_leaves_poll) {
		journal log{};
		fake_stack backends{log};
		backends.platform_.script = {{}};
		backends.platform_.live_redraws = 2;
		test_app app{log};
		app.on_update = [](test_app&) { throw std::runtime_error{"update failed"}; };

		EXPECT_THROW(app.run(backends), std::runtime_error);
		// the second live frame is not tried, and the event batch of that
		// poll never reaches the application
		EXPECT_THAT(log, ElementsAre("describe", "setup", "poll", "update"));
		EXPECT_FALSE(backends.platform_.redraw);
	}

	TEST(loop, can_run_again) {
		journal log{};
		fake_stack backends{log};
		test_app app{log};
		app.on_update = [](test_app& self) { self.quit(); };

		backends.platform_.script = {{}, {}};
		app.run(backends);
		log.clear();
		backends.platform_.script = {{}, {}};
		app.run(backends);
		EXPECT_THAT(log, ElementsAre("describe", "setup", "poll", "update", "new_frame", "draw_ui", "end_frame",
		                             "render", "poll", "shutdown", "wait_idle"));
	}

	TEST(loop, backend_info_is_cached) {
		journal log{};
		fake_stack backends{log};
		backends.renderer_.info = {{.source = "GPU", .label = "Driver", .value = "fake"}};
		backends.platform_.script = {{}, {}, {}};
		test_app app{log};
		int frame{};
		app.on_update = [&](test_app& self) {
			++frame;
			if (frame == 1) {
				EXPECT_EQ(2u, self.backend_info().size());
				backends.renderer_.info = {{.source = "GPU", .label = "Driver", .value = "other"}};
				backends.renderer_.info_revision = 1;
			} else if (frame >= 2) {
				ASSERT_EQ(2u, self.backend_info().size());
				EXPECT_EQ((info_line{.source = "GPU", .label = "Driver", .value = "other"}), self.backend_info()[0]);
				EXPECT_EQ((info_line{.source = "UI", .label = "Name", .value = "fake"}), self.backend_info()[1]);
			}
		};

		app.run(backends);
		EXPECT_EQ(3, frame);
		EXPECT_EQ(2, std::ranges::count(log, "describe"));
	}

	TEST(loop, set_title_reaches_window_while_running) {
		journal log{};
		fake_stack backends{log};
		backends.platform_.script = {{}};
		test_app app{log};

		app.set_title("before");
		EXPECT_THAT(backends.window_.title_, IsEmpty());

		app.on_update = [](test_app& self) { self.set_title("during"); };
		app.run(backends);
		EXPECT_EQ("during", backends.window_.title_);

		app.set_title("after");
		EXPECT_EQ("during", backends.window_.title_);
	}

	TEST(loop, window_api_reaches_window_while_running) {
		journal log{};
		fake_stack backends{log};
		backends.platform_.script = {{}};
		test_app app{log};

		std::vector<std::optional<std::filesystem::path>> chosen{};
		auto const ask = [&](test_app& self) {
			self.open_file({.location = "models"},
			               [&](std::optional<std::filesystem::path> path) { chosen.push_back(std::move(path)); });
		};

		app.raise_window();
		ask(app);
		EXPECT_EQ((extent{}), app.pixel_size());
		EXPECT_EQ((extent{}), app.window_size());

		app.on_update = [&](test_app& self) {
			self.raise_window();
			ask(self);
			EXPECT_EQ((extent{1280, 800}), self.pixel_size());
			EXPECT_EQ((extent{640, 400}), self.window_size());
		};
		app.run(backends);

		EXPECT_EQ(1, backends.window_.raised_);
		EXPECT_EQ(std::filesystem::path{"models"}, backends.window_.dialog_at_);
		EXPECT_THAT(chosen, ElementsAre(std::nullopt, std::filesystem::path{"chosen.glb"}));
	}

	TEST(loop, renderer_outputs_sdr_by_default) {
		journal log{};
		fake_renderer renderer{log};
		EXPECT_THAT(renderer.outputs(), ElementsAre(output_mode::sdr));
	}

	TEST(loop, ui_keeps_the_input_it_wants) {
		static constexpr input::action_command click{"click"};
		static constexpr input::action_command type{"type"};
		static constexpr input::axis_command drag{"drag"};

		journal log{};
		test_app app{log};
		auto backends = std::make_unique<fake_stack>(log);
		auto& stack = *backends;
		stack.ui_.mouse_wanted = true;
		stack.platform_.script = {
		    {mouse_button_pressed{.button = input::mouse_button::left}, key_pressed{.key = input::key::a}},
		    {mouse_button_released{.button = input::mouse_button::left}, mouse_moved{.dx = 5.0f}},
		};

		int clicks = 0;
		int keys = 0;
		float dragged = 0.0f;
		app.input().add_mappings(input::mouse_button::left >> click, input::key::a >> type,
		                         input::mouse_move::right >> drag);
		app.input().add_listener(click, [&] { ++clicks; });
		app.input().add_listener(type, [&] { ++keys; });
		app.input().add_listener(drag, [&](input::axis_value value) { dragged += value.moved; });

		app.run(stack);
		EXPECT_EQ(clicks, 0);
		EXPECT_EQ(keys, 1);
		EXPECT_EQ(dragged, 0.0f);
		// the UI sees all of them, and the quit at the end
		EXPECT_EQ(stack.ui_.handled.size(), 5u);
	}

	TEST(loop, locked_mouse_skips_the_ui) {
		static constexpr input::action_command lock{"lock"};
		static constexpr input::axis_command look{"look"};

		journal log{};
		test_app app{log};
		auto backends = std::make_unique<fake_stack>(log);
		auto& stack = *backends;
		stack.platform_.script = {
		    {mouse_button_pressed{.button = input::mouse_button::left}},
		    {mouse_button_released{.button = input::mouse_button::left}, mouse_moved{.dx = 5.0f},
		     mouse_wheel_scrolled{.dy = 1.0f}, mouse_left{}, key_pressed{.key = input::key::a}},
		};

		float looked = 0.0f;
		app.input().add_mappings(input::mouse_button::left >> lock, input::mouse_look::right >> look);
		app.input().add_listener(lock, [&] {
			app.lock_mouse(true);
			// the UI took the press, but the motion is not its anymore
			stack.ui_.mouse_wanted = true;
		});
		app.input().add_listener(look, [&](input::axis_value value) { looked += value.moved; });

		app.lock_mouse(true);  // no window yet
		EXPECT_FALSE(app.mouse_locked());

		app.run(stack);
		EXPECT_EQ(looked, 5.0f);
		// the press, the release, the key and the quit
		EXPECT_EQ(stack.ui_.handled.size(), 4u);
		// the end of the loop lets the mouse go
		EXPECT_THAT(stack.window_.mouse_locks_, ElementsAre(true, false));
		EXPECT_FALSE(app.mouse_locked());
		EXPECT_FALSE(app.input().mouse_locked());
	}

	TEST(loop, focus_lost_unlocks_the_mouse) {
		journal log{};
		test_app app{log};
		auto backends = std::make_unique<fake_stack>(log);
		auto& stack = *backends;
		stack.platform_.script = {{}, {window_focus_lost{.window = 8}}, {window_focus_lost{.window = 7}}, {}};

		int frame = 0;
		std::vector<bool> locked{};
		app.on_update = [&](test_app& self) {
			if (frame++ == 0) self.lock_mouse(true);
			locked.push_back(self.mouse_locked());
		};

		app.run(stack);
		// another window losing the focus changes nothing
		EXPECT_THAT(locked, ElementsAre(true, true, false, false));
		EXPECT_THAT(stack.window_.mouse_locks_, ElementsAre(true, false));
	}

	TEST(loop, ui_taking_the_keyboard_unlocks_the_mouse) {
		journal log{};
		test_app app{log};
		auto backends = std::make_unique<fake_stack>(log);
		auto& stack = *backends;
		stack.platform_.script = {{}, {}, {}, {}, {}};

		// the click locks the mouse while a panel still has the keyboard;
		// the UI lets it go, then the gamepad's menu takes it again
		static constexpr bool wanted[] = {true, true, false, true, true};
		int frame = 0;
		std::vector<bool> locked{};
		app.on_update = [&](test_app& self) {
			if (frame == 1) self.lock_mouse(true);
			locked.push_back(self.mouse_locked());
			stack.ui_.keyboard_wanted = wanted[frame++];
		};

		app.run(stack);
		EXPECT_THAT(locked, ElementsAre(false, true, true, true, false));
		EXPECT_THAT(stack.window_.mouse_locks_, ElementsAre(true, false));
		EXPECT_FALSE(app.input().mouse_locked());
	}

	TEST(main, init_hands_over) {
		journal log{};
		test_app app{log};
		app.init_result = false;

		char arg0[] = "test-app";
		char* argv[] = {arg0, nullptr};
		EXPECT_EQ(0, app.main(1, argv));
		EXPECT_THAT(log, ElementsAre("init"));
	}

	TEST(main, failing_backends) {
		journal log{};
		test_app app{log};

		char arg0[] = "test-app";
		char* argv[] = {arg0, nullptr};
		EXPECT_EQ(1, app.main(1, argv));
		EXPECT_THAT(log, ElementsAre("init", "create_stack(test-app)"));
	}

	TEST(main, failure_reaches_report_error) {
		struct reporting_app : test_app {
			using test_app::test_app;
			void report_error(std::string_view message) override {
				log.push_back("report_error(" + std::string{message} + ")");
			}
		};

		journal log{};
		reporting_app app{log};

		char arg0[] = "test-app";
		char* argv[] = {arg0, nullptr};
		EXPECT_EQ(1, app.main(1, argv));
		EXPECT_THAT(log, ElementsAre("init", "create_stack(test-app)", "report_error(no backends)"));
	}

	TEST(main, default_driver_hints) {
		journal log{};
		test_app plain{log};

		char arg0[] = "test-app";
		char* argv[] = {arg0, nullptr};
		EXPECT_EQ(1, plain.main(1, argv));
		EXPECT_EQ((driver_hints{}), plain.received_hints);
		EXPECT_EQ(gpu_api::vulkan, plain.received_hints.preferred_api);
	}

	TEST(main, driver_hints_reach_the_stack) {
		journal log{};
		test_app app{log};
		app.hints = {.preferred_api = gpu_api::native};

		char arg0[] = "test-app";
		char* argv[] = {arg0, nullptr};
		EXPECT_EQ(1, app.main(1, argv));
		EXPECT_EQ(*app.hints, app.received_hints);
	}

	TEST(main, runs_the_loop) {
		journal log{};
		test_app app{log};
		app.make_stack = [&log] { return std::make_unique<fake_stack>(log); };

		char arg0[] = "test-app";
		char* argv[] = {arg0, nullptr};
		EXPECT_EQ(0, app.main(1, argv));
		EXPECT_THAT(log, ElementsAre("init", "create_stack(test-app)", "describe", "setup", "poll", "event(quit)",
		                             "shutdown", "wait_idle"));
	}

	TEST(main, default_window) {
		journal log{};
		test_app app{log};
		auto const options = app.main_window();
		EXPECT_EQ("test-app", options.title);
		EXPECT_EQ((extent{1280, 800}), options.size);
		EXPECT_THAT(log, IsEmpty());
	}

	namespace {
		struct settings_app : test_app {
			std::filesystem::path file{};
			std::string value{"saved"};
			std::optional<std::string> loaded{};

			using test_app::test_app;

			std::filesystem::path settings_path() const override { return file; }
			void load_settings(settings const& kept) override {
				if (auto const* section = kept.find("app")) {
					if (auto const kept_value = section->get("value")) loaded = std::string{*kept_value};
				}
			}
			void save_settings(settings& kept) const override { kept.section("app").set("value", value); }
		};

		struct temp_dir {
			std::filesystem::path path{std::filesystem::temp_directory_path() / "pyxel-loop-settings-test"};

			temp_dir() {
				std::error_code ignored{};
				std::filesystem::remove_all(path, ignored);
				std::filesystem::create_directories(path);
			}
			~temp_dir() {
				std::error_code ignored{};
				std::filesystem::remove_all(path, ignored);
			}
		};
	}  // namespace

	TEST(settings, read_before_the_loop) {
		temp_dir dir{};
		journal log{};
		settings_app app{log};
		app.file = dir.path / ".settings";
		ASSERT_TRUE(write_text(app.file,
		                       "[app]\n"
		                       "value = from the file\n"
		                       "[window]\n"
		                       "mode = maximized\n"
		                       "normal = 10 20 300 200\n"
		                       "maximized = -8 -8 1936 1056\n"
		                       "[imgui]\n"
		                       "[Window][A]\n"
		                       "Pos=1,2\n"));

		app.read_settings();
		EXPECT_EQ("from the file", app.loaded);
		EXPECT_EQ((window_state{.normal = {.x = 10, .y = 20, .width = 300, .height = 200},
		                        .maximized = rect{.x = -8, .y = -8, .width = 1936, .height = 1056},
		                        .mode = window_mode::maximized}),
		          app.kept_window_state());

		fake_stack backends{log};
		app.run(backends);
		EXPECT_EQ("[Window][A]\nPos=1,2\n", backends.ui_.loaded_layout);
	}

	TEST(settings, bad_window_state) {
		temp_dir dir{};
		journal log{};
		settings_app app{log};
		app.file = dir.path / ".settings";
		for (auto const* text : {"[window]\nmode = normal\n", "[window]\nnormal = 1 2 3\n",
		                         "[window]\nnormal = 1 2 3 0\n", "[window]\nnormal = 1 2 3 x\n"}) {
			ASSERT_TRUE(write_text(app.file, text));
			app.read_settings();
			EXPECT_FALSE(app.kept_window_state()) << text;
		}
	}

	TEST(settings, written_at_the_end_after_a_change) {
		temp_dir dir{};
		journal log{};
		settings_app app{log};
		app.file = dir.path / ".settings";
		ASSERT_TRUE(write_text(app.file,
		                       "[other]\n"
		                       "of another instance = kept\n"
		                       "[window]\n"
		                       "mode = maximized\n"
		                       "normal = 10 20 300 200\n"
		                       "[imgui]\n"
		                       "[Window][A]\n"));
		app.read_settings();

		fake_stack backends{log};
		backends.window_.state_ = window_state{.normal = {.x = 30, .y = 40, .width = 500, .height = 400}};
		backends.platform_.script = {{window_state_changed{.window = 99}}};
		app.run(backends);
		// nothing changed for this application
		EXPECT_EQ(
		    "[other]\n"
		    "of another instance = kept\n"
		    "[window]\n"
		    "mode = maximized\n"
		    "normal = 10 20 300 200\n"
		    "[imgui]\n"
		    "[Window][A]\n",
		    read_text(app.file));

		backends.platform_.script = {{window_state_changed{.window = backends.window_.id_}}};
		backends.ui_.layout = "[Window][B]\n";
		app.run(backends);
		EXPECT_EQ(
		    "[other]\n"
		    "of another instance = kept\n"
		    "\n"
		    "[window]\n"
		    "mode = normal\n"
		    "normal = 30 40 500 400\n"
		    "\n"
		    "[app]\n"
		    "value = saved\n"
		    "\n"
		    "[imgui]\n"
		    "[Window][B]\n",
		    read_text(app.file));
		EXPECT_EQ(backends.window_.state_, app.kept_window_state());
	}

	TEST(settings, written_after_the_layout_changes) {
		temp_dir dir{};
		journal log{};
		settings_app app{log};
		app.file = dir.path / ".settings";
		app.read_settings();

		fake_stack backends{log};
		backends.ui_.layout = "[Window][C]\n";
		backends.ui_.layout_changed = true;
		app.run(backends);
		EXPECT_EQ(
		    "[app]\n"
		    "value = saved\n"
		    "\n"
		    "[imgui]\n"
		    "[Window][C]\n",
		    read_text(app.file));
	}

	TEST(settings, no_file_without_a_path) {
		journal log{};
		settings_app app{log};
		app.read_settings();
		EXPECT_FALSE(app.loaded);

		fake_stack backends{log};
		backends.ui_.layout = "[Window][C]\n";
		backends.ui_.layout_changed = true;
		app.settings_changed();
		app.run(backends);
		app.write_settings();
	}

	TEST(settings, current_settings_read_the_file_again) {
		temp_dir dir{};
		journal log{};
		settings_app app{log};
		EXPECT_EQ(settings{}, app.current_settings());  // no path, no file

		app.file = dir.path / ".settings";
		app.read_settings();
		ASSERT_TRUE(write_text(app.file, "[other]\nvalue = by another instance\n"));
		auto const current = app.current_settings();
		auto const* other = current.find("other");
		ASSERT_NE(nullptr, other);
		EXPECT_EQ("by another instance", other->get("value"));
	}

	TEST(main, opens_the_window_where_it_was_left) {
		temp_dir dir{};
		journal log{};
		settings_app app{log};
		app.file = dir.path / ".settings";
		ASSERT_TRUE(write_text(app.file, "[window]\nnormal = 10 20 300 200\n"));
		app.make_stack = [&log] { return std::make_unique<fake_stack>(log); };

		char arg0[] = "test-app";
		char* argv[] = {arg0, nullptr};
		EXPECT_EQ(0, app.main(1, argv));
		ASSERT_TRUE(app.received_options);
		EXPECT_EQ((window_state{.normal = {.x = 10, .y = 20, .width = 300, .height = 200}}),
		          app.received_options->state);
	}
}  // namespace pyxel::app::testing
