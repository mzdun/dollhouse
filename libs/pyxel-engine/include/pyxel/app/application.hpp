// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <args/parser.hpp>
#include <chrono>
#include <filesystem>
#include <memory>
#include <optional>
#include <pyxel/app/backends.hpp>
#include <pyxel/app/driver.hpp>
#include <pyxel/app/settings.hpp>
#include <pyxel/input/bindings.hpp>
#include <string>
#include <string_view>
#include <vector>

namespace pyxel::app {
	struct application {
		virtual ~application();

		// init(), read_settings(), create_stack(), run(); returns the exit
		// code
		int main(int argc, char* argv[]);
		// the main loop, over the backends given
		int run(stack& backends);

		virtual std::string_view name() const noexcept = 0;
		virtual std::string title() const;
		virtual window_options main_window() const;
		// asked after init(), so command line switches can land here
		virtual driver_hints driver() const { return {}; }  // GCOV_EXCL_LINE

		// true: go on to the loop; false: done already (e.g. --help);
		// an exception: stop with an error
		virtual bool init(::args::args_view const&) { return true; }  // GCOV_EXCL_LINE
		// the application picks its backends here
		virtual std::unique_ptr<stack> create_stack(window_options const& options, driver_hints const& hints) = 0;

		virtual void setup() {}                 // GCOV_EXCL_LINE
		virtual void on_event(event const&) {}  // GCOV_EXCL_LINE
		virtual void update(seconds) {}         // GCOV_EXCL_LINE
		virtual void draw_ui() {}               // GCOV_EXCL_LINE
		virtual void shutdown() {}              // GCOV_EXCL_LINE

		// an exception ended main(); prints "<name>: error: <message>" to
		// stderr, which a WIN32 application on Windows does not have
		virtual void report_error(std::string_view message);

		// leaves the loop before the next frame
		void quit() noexcept { quit_ = true; }

		// ---- settings kept between runs ---------------------------------
		//
		// The loop keeps the window state (`[window]`) and the layout of
		// the UI (`[imgui]`, last) in the file itself; the application adds
		// sections of its own. The file is written soon after a change,
		// whole: with several instances running, the last one writing wins.

		// the file, e.g. ~/.dollhouse-inspector; empty (the default): no
		// settings are kept
		virtual std::filesystem::path settings_path() const { return {}; }
		// the sections of the application, as read by read_settings()
		virtual void load_settings(settings const&) {}  // GCOV_EXCL_LINE
		// replaces the sections of the application in the file as it is
		// now, so it keeps the parts of other instances it wants to
		virtual void save_settings(settings&) const {}  // GCOV_EXCL_LINE
		// something save_settings() writes has changed; the loop writes the
		// file `settings_delay` after the first change, and at the end
		void settings_changed() noexcept;
		static constexpr seconds settings_delay{0.5f};

		// reads the file of settings_path(), for main_window() and
		// load_settings(); main() calls it after init()
		void read_settings();
		// writes the file now, if there is one, changed or not
		void write_settings();
		// as read by read_settings(), or as last written
		std::optional<window_state> const& kept_window_state() const noexcept { return window_state_; }
		// the file of settings_path() as it is now, as other instances may
		// have changed it; empty, if there is none
		settings current_settings() const;

		// what the backends of the running loop tell about themselves,
		// collected again only when they change
		std::vector<info_line> const& backend_info() const noexcept { return backend_info_; }

		// window API; reaches the window only while run() is going (from
		// setup() to shutdown()), does nothing otherwise
		void set_title(std::string const& title);
		// see window::raise()
		void raise_window();
		// see window::open_file(); without a window, `done` gets nothing at
		// once
		void open_file(open_file_options const& options, open_file_callback done);
		// Locks the mouse to the window (see window::lock_mouse()), or lets
		// it go. While it is locked, the UI sees none of the mouse but the
		// releases of its buttons, and the rest goes to the input bindings,
		// for their mouse_look inputs. Losing the focus, or the end of the
		// loop, lets the mouse go. Does nothing without a window.
		void lock_mouse(bool locked);
		bool mouse_locked() const noexcept { return mouse_locked_; }
		// in pixels; empty without a window
		extent pixel_size() const noexcept;
		// in screen coordinates, the unit of the mouse motion; empty
		// without a window
		extent window_size() const noexcept;

		// Fed by the loop with the events the UI does not want for itself
		// (see Event flow in docs/ui-framework-analysis.md), before
		// on_event(); its axis listeners run at the start of each frame,
		// before update(). The application adds its mappings and listeners
		// at any time, e.g. in setup().
		input::bindings& input() noexcept { return input_; }

	private:
		// writes the settings, if they changed long enough ago
		void flush_settings(bool now);

		window* window_{nullptr};
		ui* ui_{nullptr};
		bool quit_{false};
		bool mouse_locked_{false};
		input::bindings input_{};
		std::vector<info_line> backend_info_{};

		std::filesystem::path settings_file_{};
		std::optional<window_state> window_state_{};
		std::optional<std::string> layout_{};
		bool settings_dirty_{false};
		std::chrono::steady_clock::time_point dirty_since_{};
	};
}  // namespace pyxel::app
