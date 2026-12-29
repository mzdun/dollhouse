// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <filesystem>
#include <functional>
#include <optional>
#include <pyxel/app/event.hpp>
#include <string>
#include <vector>

namespace pyxel::app {
	struct extent {
		int width{};
		int height{};

		bool operator==(extent const&) const noexcept = default;
	};

	// in screen coordinates
	struct rect {
		int x{};
		int y{};
		int width{};
		int height{};

		bool operator==(rect const&) const noexcept = default;

		bool empty() const noexcept { return width <= 0 || height <= 0; }
		bool contains(rect const& other) const noexcept {
			return other.x >= x && other.y >= y && other.x + other.width <= x + width &&
			       other.y + other.height <= y + height;
		}
		// the area the two have in common; 0, if they do not meet
		long long overlap(rect const& other) const noexcept;
	};

	// a minimized window is kept as a normal one, so it comes back as one
	enum class window_mode {
		normal,
		maximized,
	};

	// Where the window is, kept between runs. The rectangles are of the
	// inside of the window, without its frame and title bar.
	struct window_state {
		// where the window is, when it is neither maximized nor minimized;
		// also, where it goes back to from the maximized mode
		rect normal{};
		// where it was, the last time it was maximized: the display it
		// takes in the maximized mode
		std::optional<rect> maximized{};
		window_mode mode{window_mode::normal};

		bool operator==(window_state const&) const noexcept = default;
	};

	// the width of the frame of a window on each side, the title bar
	// included in the top one
	struct frame_size {
		int top{};
		int left{};
		int bottom{};
		int right{};

		bool operator==(frame_size const&) const noexcept = default;
	};

	// Where to open a window kept as `state`, so it is seen on the displays
	// there are now (`displays`: the areas they leave for the windows, the
	// primary one first). With its frame inside one of the displays, it
	// stays where it was. Otherwise, it is made smaller, if needed, and
	// moved onto the display it shares the most with; with none, onto the
	// primary one, in the middle. In the maximized mode, onto the display
	// it was maximized on, if that one is still there.
	window_state fit_on_displays(window_state const& state, frame_size const& frame, std::vector<rect> const& displays);

	struct window_options {
		std::string title{};
		// in screen coordinates at the scale of 1.0; the backend scales it
		// for the display the window opens on
		extent size{1280, 800};
		// as the window was left in an earlier run; it takes the place of
		// the size, and the backend fits it on the displays it has now
		std::optional<window_state> state{};
	};

	// the shape of the mouse pointer over the window
	enum class cursor {
		arrow,
		text,
		move,
		resize_ns,
		resize_ew,
		// from the top right corner to the bottom left one
		resize_nesw,
		// from the top left corner to the bottom right one
		resize_nwse,
		pointer,
		wait,
		// busy, but still taking clicks
		progress,
		not_allowed,
		hidden,
	};

	// where the text goes, in screen coordinates, so the OS can show its
	// input method (the candidates of an IME) next to it
	struct text_area {
		int x{};
		int y{};
		int width{};
		int height{};

		bool operator==(text_area const&) const noexcept = default;
	};

	// a kind of file the dialog offers, e.g. "glTF models" with "glb;gltf":
	// the extensions without the dots, separated by semicolons, or "*" for
	// any file
	struct file_filter {
		std::string name{};
		std::string pattern{};

		bool operator==(file_filter const&) const = default;
	};

	struct open_file_options {
		// in the order the dialog lists them; the first one is chosen
		std::vector<file_filter> filters{};
		// the folder, or the file in its folder, the dialog starts at; empty
		// leaves it to the OS
		std::filesystem::path location{};
	};

	// the file chosen; empty, if the dialog was cancelled or could not be
	// shown
	using open_file_callback = std::function<void(std::optional<std::filesystem::path>)>;

	// the window is only a window: no camera, HUD or font lives here
	struct window {
		virtual ~window();

		virtual window_id id() const noexcept = 0;
		// in screen coordinates, the unit of mouse positions
		virtual extent size() const noexcept = 0;
		// in pixels of the drawable surface
		virtual extent pixel_size() const noexcept = 0;
		// the scale the UI should use on the window's display
		virtual float content_scale() const noexcept = 0;
		virtual bool minimized() const noexcept = 0;
		virtual void show() = 0;
		// UTF-8
		virtual void set_title(std::string const& title) = 0;
		// Brings the window to the front, restoring it, when it is
		// minimized. The OS may keep the focus where it is (it does not let
		// a process steal it), and only make the window ask for it.
		virtual void raise() {}                                              // GCOV_EXCL_LINE
		virtual void set_cursor(cursor shape) { static_cast<void>(shape); }  // GCOV_EXCL_LINE
		// With `locked`, hides the pointer and holds it in the window; the
		// mouse keeps sending its motion, past the edges of the window,
		// too. Without it, lets the pointer go.
		virtual void lock_mouse(bool locked) { static_cast<void>(locked); }  // GCOV_EXCL_LINE
		// With an area, the window takes text, sent as text_entered (and,
		// on some OSes, opens a keyboard on the screen); with none, it
		// stops.
		virtual void text_input(std::optional<text_area> const& area) { static_cast<void>(area); }  // GCOV_EXCL_LINE
		// where the window is now, to open it there in the next run (see
		// window_state_changed); empty, if the backend does not know it
		virtual std::optional<window_state> state() const { return std::nullopt; }  // GCOV_EXCL_LINE
		// Shows the dialog of the OS for opening one file, over the window,
		// and returns at once. `done` gets the answer once the user gives
		// it, on any thread, possibly before this call returns; it must not
		// throw, and must not touch anything gone by then. Without
		// a dialog, it gets nothing at once.
		// GCOV_EXCL_START
		virtual void open_file(open_file_options const& options, open_file_callback done) {
			static_cast<void>(options);
			done(std::nullopt);
		}
		// GCOV_EXCL_STOP
	};
}  // namespace pyxel::app
