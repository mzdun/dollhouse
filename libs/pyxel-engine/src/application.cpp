// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <charconv>
#include <cstdio>
#include <exception>
#include <format>
#include <print>
#include <pyxel/app/application.hpp>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace pyxel::app {
	namespace {
		bool closes(event const& ev, window_id main_window) noexcept {
			return std::visit(
			    [main_window]<typename Event>(Event const& e) {
				    if constexpr (std::is_same_v<Event, quit_requested>) {
					    return true;
				    } else if constexpr (std::is_same_v<Event, window_close_requested>) {
					    return e.window == main_window;
				    } else {
					    return false;
				    }
			    },
			    ev);
		}

		// the mouse, but the releases of its buttons, so nothing stays held
		// in the UI
		bool is_mouse_input(event const& ev) noexcept {
			return std::holds_alternative<mouse_button_pressed>(ev) || std::holds_alternative<mouse_moved>(ev) ||
			       std::holds_alternative<mouse_wheel_scrolled>(ev) || std::holds_alternative<mouse_left>(ev);
		}

		// the UI sees everything, but the mouse locked to the window
		bool reaches_ui(event const& ev, bool mouse_locked) noexcept { return !mouse_locked || !is_mouse_input(ev); }

		// the presses and the motion the UI wants stay with the UI; the
		// releases, the gamepads and the loss of the focus go on, so
		// nothing stays held; the mouse locked to the window is not the
		// UI's to want
		bool reaches_bindings(event const& ev, ui const* layer, bool mouse_locked) noexcept {
			if (!layer) return true;
			return std::visit(
			    [layer, mouse_locked]<typename Event>(Event const&) {
				    if constexpr (std::is_same_v<Event, key_pressed>) {
					    return !layer->wants_keyboard();
				    } else if constexpr (std::is_same_v<Event, mouse_button_pressed> ||
				                         std::is_same_v<Event, mouse_moved> ||
				                         std::is_same_v<Event, mouse_wheel_scrolled>) {
					    return mouse_locked || !layer->wants_mouse();
				    } else {
					    return true;
				    }
			    },
			    ev);
		}

		bool loses_focus(event const& ev, window_id main_window) noexcept {
			auto const* lost = std::get_if<window_focus_lost>(&ev);
			return lost && lost->window == main_window;
		}
		bool changes_window(event const& ev, window_id main_window) noexcept {
			auto const* changed = std::get_if<window_state_changed>(&ev);
			return changed && changed->window == main_window;
		}

		// the raw sections of the file; the layout of the UI is not ours to
		// read, so it goes last, and takes the rest of the file
		constexpr auto layout_section = std::string_view{"imgui"};
		constexpr auto window_section = std::string_view{"window"};

		settings parse_settings(std::filesystem::path const& path) {
			auto const text = read_text(path);
			return text ? settings::parse(*text, {layout_section}) : settings{};
		}

		std::optional<rect> rect_of(std::optional<std::string_view> value) {
			if (!value) return std::nullopt;
			auto const words = split_words(*value);
			if (words.size() != 4) return std::nullopt;

			int numbers[4]{};
			for (size_t index = 0; index < 4; ++index) {
				auto const& word = words[index];
				auto const [end, ec] = std::from_chars(word.data(), word.data() + word.size(), numbers[index]);
				if (ec != std::errc{} || end != word.data() + word.size()) return std::nullopt;
			}

			rect const result{.x = numbers[0], .y = numbers[1], .width = numbers[2], .height = numbers[3]};
			if (result.empty()) return std::nullopt;
			return result;
		}

		std::string text_of(rect const& area) {
			return std::format("{} {} {} {}", area.x, area.y, area.width, area.height);
		}

		std::optional<window_state> window_state_of(settings_section const* section) {
			if (!section) return std::nullopt;
			auto const normal = rect_of(section->get("normal"));
			if (!normal) return std::nullopt;
			// GCOV_EXCL_START
			return window_state{
			    // GCOV_EXCL_STOP
			    .normal = *normal,
			    .maximized = rect_of(section->get("maximized")),
			    .mode = section->get("mode") == "maximized" ? window_mode::maximized : window_mode::normal,
			};
		}

		void write_window_state(settings_section& section, window_state const& state) {
			section.entries.clear();
			section.set("mode", state.mode == window_mode::maximized ? "maximized" : "normal");
			section.set("normal", text_of(state.normal));
			if (state.maximized) section.set("maximized", text_of(*state.maximized));
		}
	}  // namespace

	window::~window() = default;
	info_source::~info_source() = default;
	platform::~platform() = default;
	renderer::~renderer() = default;

	std::span<output_mode const> renderer::outputs() const noexcept {
		static constexpr output_mode only_sdr[] = {output_mode::sdr};
		return only_sdr;
	}
	ui::~ui() = default;
	stack::~stack() = default;

	void stack::collect_info(std::vector<info_line>& lines) {
		renderer().describe(lines);
		platform().describe(lines);
		if (auto const* layer = ui()) layer->describe(lines);
	}

	std::uint64_t stack::info_revision() {
		auto const* layer = ui();
		return platform().revision() + renderer().revision() + (layer ? layer->revision() : 0);
	}
	application::~application() = default;

	std::string application::title() const { return std::string{name()}; }

	window_options application::main_window() const { return {.title = title()}; }

	void application::set_title(std::string const& title) {
		if (window_) window_->set_title(title);
	}

	void application::raise_window() {
		if (window_) window_->raise();
	}

	void application::open_file(open_file_options const& options, open_file_callback done) {
		if (!window_) {
			done(std::nullopt);
			return;
		}
		window_->open_file(options, std::move(done));
	}

	void application::report_error(std::string_view message) { std::println(stderr, "{}: error: {}", name(), message); }

	void application::lock_mouse(bool locked) {
		if (!window_ || locked == mouse_locked_) return;
		window_->lock_mouse(locked);
		mouse_locked_ = locked;
		input_.lock_mouse(locked);
	}

	extent application::pixel_size() const noexcept { return window_ ? window_->pixel_size() : extent{}; }

	extent application::window_size() const noexcept { return window_ ? window_->size() : extent{}; }

	void application::settings_changed() noexcept {
		if (settings_dirty_) return;
		settings_dirty_ = true;
		dirty_since_ = std::chrono::steady_clock::now();
	}

	void application::read_settings() {
		settings_file_ = settings_path();
		if (settings_file_.empty()) return;

		auto const file = parse_settings(settings_file_);
		window_state_ = window_state_of(file.find(window_section));
		if (auto const* layout = file.find(layout_section); layout && layout->raw) layout_ = *layout->raw;
		load_settings(file);
	}

	settings application::current_settings() const {
		if (settings_file_.empty()) return {};
		return parse_settings(settings_file_);
	}

	void application::write_settings() {
		settings_dirty_ = false;
		if (settings_file_.empty()) return;

		// the other sections, as the other instances left them
		auto file = parse_settings(settings_file_);
		save_settings(file);

		if (window_) {
			if (auto state = window_->state()) window_state_ = std::move(state);
		}
		if (window_state_)
			write_window_state(file.section(window_section), *window_state_);
		else
			file.erase(window_section);

		file.erase(layout_section);
		if (layout_) file.sections.push_back({.name = std::string{layout_section}, .raw = *layout_});

		// nothing to do, if the OS does not let it; the next change tries
		// again
		static_cast<void>(write_text(settings_file_, file.text()));
	}

	void application::flush_settings(bool now) {
		if (ui_) {
			if (auto layout = ui_->save_layout(now); layout && layout != layout_) {
				layout_ = std::move(layout);
				settings_changed();
			}
		}
		if (!settings_dirty_) return;
		if (now || std::chrono::steady_clock::now() - dirty_since_ >= settings_delay) write_settings();
	}

	int application::main(int argc, char* argv[]) {
		try {
			if (!init(::args::from_main(argc, argv))) return 0;
			read_settings();
			auto options = main_window();
			if (!options.state) options.state = window_state_;
			auto const backends = create_stack(options, driver());
			return run(*backends);
		} catch (std::exception const& e) {
			report_error(e.what());
		}
		return 1;
	}

	int application::run(stack& backends) {
		using clock = std::chrono::steady_clock;

		auto& platform = backends.platform();
		auto& window = backends.window();
		auto& renderer = backends.renderer();
		auto* const ui = backends.ui();

		std::uint64_t info_revision{};
		auto const refresh_info = [&] {
			info_revision = backends.info_revision();
			backend_info_.clear();
			backends.collect_info(backend_info_);
		};

		// the window outlives the loop, but not necessarily the application;
		// it keeps no mouse locked
		struct forget_window {
			application& self;
			~forget_window() {
				self.lock_mouse(false);
				self.window_ = nullptr;
				self.ui_ = nullptr;
			}
		} const forget{*this};
		window_ = &window;
		ui_ = ui;

		quit_ = false;
		refresh_info();
		if (ui && layout_) ui->load_layout(*layout_);
		setup();

		// the UI taking the keyboard (the gamepad's menu or window selector,
		// Ctrl+Tab) takes the focus from the view, so the locked mouse lets
		// go, as Esc would not reach it anymore; only a change counts, as
		// the click locking the mouse takes the focus from the UI a frame
		// later
		bool ui_had_keyboard = false;
		auto const watch_ui_focus = [&] {
			auto const has_keyboard = ui->wants_keyboard();
			if (has_keyboard && !ui_had_keyboard) lock_mouse(false);
			ui_had_keyboard = has_keyboard;
		};

		auto last = clock::now();
		auto const frame = [&] {
			auto const now = clock::now();
			seconds const dt = now - last;
			last = now;

			if (backends.info_revision() != info_revision) refresh_info();
			input_.update(dt);
			update(dt);
			if (ui) {
				ui->new_frame(window, dt);
				draw_ui();
				ui->end_frame();
				watch_ui_focus();
			}
			renderer.render();
		};

		// frames drawn from inside poll(); an exception must not go through
		// the platform's C code, so it waits for poll() to return
		std::exception_ptr live_error{};
		platform.set_live_redraw([&] {
			if (quit_ || live_error || window.minimized()) return;
			try {
				frame();
			} catch (...) {
				live_error = std::current_exception();
			}
		});
		struct forget_redraw {
			app::platform& platform;
			~forget_redraw() { platform.set_live_redraw({}); }
		} const forget_live{platform};

		std::vector<event> events{};
		while (true) {
			events.clear();
			platform.poll(events);
			if (live_error) std::rethrow_exception(live_error);
			for (auto const& ev : events) {
				if (closes(ev, window.id())) quit();
				if (changes_window(ev, window.id())) settings_changed();
				if (ui && reaches_ui(ev, mouse_locked_)) ui->handle(ev);
				if (reaches_bindings(ev, ui, mouse_locked_)) input_.handle(ev);
				on_event(ev);
				if (loses_focus(ev, window.id())) lock_mouse(false);
			}
			if (quit_) break;

			if (window.minimized()) {
				input_.release_all();
				flush_settings(false);
				platform.idle();
				last = clock::now();
				continue;
			}

			frame();
			flush_settings(false);
		}

		shutdown();
		flush_settings(true);
		renderer.wait_idle();
		return 0;
	}
}  // namespace pyxel::app
