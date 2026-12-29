// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <chrono>
#include <cstdint>
#include <functional>
#include <optional>
#include <pyxel/app/event.hpp>
#include <pyxel/app/window.hpp>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace pyxel::app {
	using seconds = std::chrono::duration<float>;

	// one fact about a backend, shown as "[source] label: value"
	struct info_line {
		std::string source{};
		std::string label{};
		std::string value{};

		bool operator==(info_line const&) const noexcept = default;
	};

	// a part of the stack telling what it runs on (driver, present mode);
	// the facts change rarely, if ever, so they get cached: revision() moves
	// on each time describe() would give something new
	struct info_source {
		virtual ~info_source();

		virtual void describe(std::vector<info_line>&) const {}
		virtual std::uint64_t revision() const noexcept { return 0; }
	};

	// A font of the OS, as its file has it (TrueType or OpenType).
	struct font_file {
		// the name of the family, e.g. "Segoe UI"
		std::string name{};
		std::vector<std::uint8_t> data{};
		// the height of a line, the ascent and the descent, in pixels at
		// the scale of 1.0; the size Dear ImGui takes
		float size{};
		// of the font in the file, for a TrueType or OpenType collection
		std::uint32_t index{};
	};

	// the OS side: the event queue of the whole process
	struct platform : info_source {
		~platform() override;

		// appends the pending events, translated into engine events
		virtual void poll(std::vector<event>& events) = 0;
		// called instead of a frame, when there is nothing to draw
		virtual void idle() = 0;

		// While the OS holds on to the event queue (on Windows, the user
		// resizing or moving a window), poll() does not return. A platform,
		// which is told about it, calls `redraw` from inside poll(), so the
		// window keeps drawing. An empty function removes it.
		virtual void set_live_redraw(std::function<void()> redraw) { static_cast<void>(redraw); }  // GCOV_EXCL_LINE

		// the font the OS shows its own UI with; empty, if the platform
		// does not know it, and the UI keeps a font of its own
		virtual std::optional<font_file> ui_font() { return std::nullopt; }  // GCOV_EXCL_LINE

		// the text on the clipboard of the OS, UTF-8; empty, if it has none
		virtual std::string clipboard() const { return {}; }                            // GCOV_EXCL_LINE
		virtual void set_clipboard(std::string_view text) { static_cast<void>(text); }  // GCOV_EXCL_LINE
	};

	// How the frames are encoded for the display. The values are the ones
	// the shaders take.
	enum class output_mode : std::uint32_t {
		// sRGB, up to the white of the display
		sdr = 0,
		// scRGB: linear, with the primaries of sRGB, 1 being 80 nits; HDR
		// above the paper white
		hdr_linear = 1,
		// HDR10: the primaries of BT.2020 and the PQ curve of SMPTE ST 2084,
		// up to 10000 nits
		hdr10 = 2,
	};

	// how bright the HDR output is, in nits (cd/m²)
	struct hdr_levels {
		// the white of the SDR content: a white surface of the scene, at the
		// exposure, and the UI
		float paper_white{80.0f};
		// the brightest the display shows; the tone map fits the highlights
		// under it; no lower than paper_white
		float peak{80.0f};

		bool operator==(hdr_levels const&) const = default;
	};

	// the GPU side: draws one frame into the window it was attached to
	struct renderer : info_source {
		~renderer() override;

		virtual void render() = 0;
		virtual void wait_idle() = 0;

		// The frames wait for the display's refresh; on at the start. With
		// it off, the backend picks the fastest present mode it has, and
		// tells which one through describe().
		virtual bool vsync() const noexcept { return true; }  // GCOV_EXCL_LINE
		// the window has a present mode, which does not wait for the
		// refresh
		virtual bool can_turn_vsync_off() const noexcept { return false; }  // GCOV_EXCL_LINE
		// from the next frame on; without can_turn_vsync_off(), the VSync
		// stays on
		virtual void set_vsync(bool on) { static_cast<void>(on); }  // GCOV_EXCL_LINE

		// How many frames may wait for the GPU, before the next one waits
		// for the first of them: more for a steadier framerate, fewer for
		// less latency. 2 at the start.
		static constexpr unsigned min_frames_in_flight = 1;
		static constexpr unsigned max_frames_in_flight = 3;
		virtual unsigned frames_in_flight() const noexcept { return 2; }  // GCOV_EXCL_LINE
		// from the next frame on, clamped to [min_frames_in_flight,
		// max_frames_in_flight]; a backend which cannot change it keeps 2
		virtual void set_frames_in_flight(unsigned count) { static_cast<void>(count); }  // GCOV_EXCL_LINE

		// The output modes the window can show, sdr first; known from the
		// start.
		virtual std::span<output_mode const> outputs() const noexcept;
		// sdr at the start
		virtual output_mode output() const noexcept { return output_mode::sdr; }  // GCOV_EXCL_LINE
		// from the next frame on; a mode not in outputs() falls back to sdr
		virtual void set_output(output_mode mode) { static_cast<void>(mode); }  // GCOV_EXCL_LINE

		// The levels of an HDR output: as set, or the display's, when none
		// are set; unused by sdr.
		virtual hdr_levels levels() const noexcept { return display_levels(); }  // GCOV_EXCL_LINE
		// as the system has them for the display of the window: the white
		// it shows the SDR windows with and its peak
		virtual hdr_levels display_levels() const noexcept { return {}; }  // GCOV_EXCL_LINE
		// none: the display's, as they change
		virtual void set_levels(std::optional<hdr_levels> levels) { static_cast<void>(levels); }  // GCOV_EXCL_LINE
	};

	// the UI layer as seen by the loop; pyxel-ui implements it with Dear
	// ImGui, the application's draw_ui() runs between the two calls
	struct ui : info_source {
		~ui() override;

		// sees every event, before the input bindings
		virtual void handle(event const& ev) { static_cast<void>(ev); }  // GCOV_EXCL_LINE
		// the cursor shape and the text input of the frame go back to the
		// target, before end_frame() returns
		virtual void new_frame(window& target, seconds dt) = 0;
		virtual void end_frame() = 0;

		// The UI wants the mouse or the keyboard for itself, as of the
		// last frame (the pointer is over a panel, a text field has the
		// focus). The presses and the motion it wants do not reach the
		// input bindings; the releases always do.
		virtual bool wants_mouse() const noexcept { return false; }     // GCOV_EXCL_LINE
		virtual bool wants_keyboard() const noexcept { return false; }  // GCOV_EXCL_LINE

		// The layout of the UI (where the panels are), as text, kept between
		// runs. The loop loads it before the first frame and asks for it
		// after each one: with `always`, the layout as it is now; without
		// it, only once it changed, empty otherwise.
		// GCOV_EXCL_START
		virtual void load_layout(std::string_view text) { static_cast<void>(text); }
		virtual std::optional<std::string> save_layout(bool always) {
			static_cast<void>(always);
			return std::nullopt;
		}
		// GCOV_EXCL_STOP
	};

	// the backends picked by the application, alive for the whole loop;
	// the implementation owns them and destroys them in the right order
	struct stack {
		virtual ~stack();

		virtual app::platform& platform() noexcept = 0;
		virtual app::window& window() noexcept = 0;
		virtual app::renderer& renderer() noexcept = 0;
		virtual app::ui* ui() noexcept { return nullptr; }  // GCOV_EXCL_LINE

		// the lines of the renderer, the platform and the UI, in that order
		void collect_info(std::vector<info_line>& lines);
		// moves on, when collect_info() would give something new
		std::uint64_t info_revision();
	};
}  // namespace pyxel::app
