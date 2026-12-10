// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <filesystem>
#include <memory>
#include <optional>
#include <pyxel/app/application.hpp>
#include <pyxel/camera.hpp>
#include <pyxel/free_flight.hpp>
#include <pyxel/handoff.hpp>
#include <pyxel/scene.hpp>
#include <pyxel/sun.hpp>
#include <span>
#include <string>
#include <string_view>

#include "controls.hpp"
#include "loader.hpp"
#include "options.hpp"
#include "panels/camera.hpp"
#include "panels/gpu_perf.hpp"
#include "panels/log.hpp"

namespace pyxel::sdl3::gpu {
	class scene_pass;
}  // namespace pyxel::sdl3::gpu

namespace house {
	// the vertical field of view, in degrees, as the cameras of Planner
	// allow it
	inline constexpr float min_fov_y = 30.0f;
	inline constexpr float max_fov_y = 110.0f;
	// the default of the cameras of a project (see Cameras in
	// docs/plans-schema.md)
	inline constexpr float default_fov_y = 60.0f;

	class application : public pyxel::app::application {
	public:
		std::string_view name() const noexcept override;
		std::string title() const override;

		bool init(::args::args_view const& args) override;
		pyxel::app::driver_hints driver() const override { return options_.driver; }
		std::unique_ptr<pyxel::app::stack> create_stack(pyxel::app::window_options const& options,
		                                                pyxel::app::driver_hints const& hints) override;

		void setup() override;
		void update(pyxel::app::seconds) override;
		void draw_ui() override;
		void shutdown() override;
		void report_error(std::string_view message) override;

		// ~/.dollhouse: the panels shown, the field of view and the
		// rendering options of the GPU Perf panel
		std::filesystem::path settings_path() const override;
		void load_settings(pyxel::app::settings const& file) override;
		void save_settings(pyxel::app::settings& file) const override;

		// for the panels
		unsigned verbose_level() const noexcept { return options_.verbose; }
		bool loading() const noexcept { return loader_.loading(); }
		// see pyxel::app::renderer; set_vsync() keeps the choice in the
		// settings, for the next run
		bool vsync() const noexcept { return renderer_ && renderer_->vsync(); }
		bool can_turn_vsync_off() const noexcept { return renderer_ && renderer_->can_turn_vsync_off(); }
		void set_vsync(bool on);
		// as in use: off, while the one chosen is not in
		// antialiasing_modes(); the choice is kept in the settings, as the
		// VSync
		pyxel::antialiasing antialiasing() const noexcept;
		void set_antialiasing(pyxel::antialiasing mode);
		// what the GPU can do, off first; empty before the stack is created
		std::span<pyxel::antialiasing const> antialiasing_modes() const noexcept;
		// see scene_pass::set_anisotropy(); 1 is off; kept in the settings,
		// as the VSync
		unsigned anisotropy() const noexcept { return anisotropy_; }
		void set_anisotropy(unsigned max);
		// see pyxel::app::renderer; kept in the settings, as the VSync
		unsigned frames_in_flight() const noexcept { return renderer_ ? renderer_->frames_in_flight() : 2; }
		void set_frames_in_flight(unsigned count);
		// see pyxel::app::renderer; the output chosen and the levels are
		// kept in the settings, as the VSync, and an output the window
		// cannot show falls back to SDR
		pyxel::app::output_mode output() const noexcept {
			return renderer_ ? renderer_->output() : pyxel::app::output_mode::sdr;
		}
		void set_output(pyxel::app::output_mode mode);
		// what the window can show, SDR first; empty before the stack is
		// created
		std::span<pyxel::app::output_mode const> output_modes() const noexcept {
			if (!renderer_) return {};
			return renderer_->outputs();
		}
		// in use: as set, or the display's
		pyxel::app::hdr_levels levels() const noexcept {
			return renderer_ ? renderer_->levels() : pyxel::app::hdr_levels{};
		}
		// none: the display's, as they change
		std::optional<pyxel::app::hdr_levels> const& custom_levels() const noexcept { return levels_; }
		void set_levels(std::optional<pyxel::app::hdr_levels> const& levels);
		pyxel::camera const& camera() const noexcept { return camera_; }
		// the vertical field of view, in degrees, from min_fov_y to
		// max_fov_y; kept in the settings
		float fov_y() const noexcept { return fov_y_; }
		void set_fov_y(float degrees);

	private:
		void draw_menu();
		// the panels shown, each closed with its own button or from the
		// View menu
		void draw_panels();
		// shows the dialog for opening a project, unless it is open
		// already; the answer comes in update()
		void choose_project();
		// opens the project of `path`, a root file or its directory; only
		// loads it again, if it is the one opened already
		void open_project(std::filesystem::path const& path);
		// the shortcuts of controls.hpp
		void bind_controls();
		// hands the camera over to the scene, after it changes or the
		// window gets a new size
		void update_camera();
		// hands house_ over to the scene; with `frame`, points the camera at
		// all of it
		void show_house(bool frame);
		void update_title();
		// --register: the .house files open with this executable
		void register_file_type();
		// --unregister: undoes --register for this user
		void unregister_file_type();

		options options_{};
		pyxel::gfx::loaded_model house_{};
		unsigned long long project_cookie_{};
		// the project the camera was last pointed at; a new house of the same
		// project leaves the camera where it is
		std::optional<std::filesystem::path> framed_project_{};
		// the default one, for now
		pyxel::sun sun_{};
		// the camera flown by the user, and what the view looks like now, from
		// it; no project, no cameras of its own
		pyxel::free_flight flight_{};
		flight_speeds speeds_{default_flight_speeds()};
		pyxel::camera camera_{};
		float fov_y_{default_fov_y};
		bool camera_changed_{false};
		pyxel::app::extent frame_size_{};
		// owned by the stack from create_stack(), which outlives setup() to
		// shutdown(), where it is used
		pyxel::sdl3::gpu::scene_pass* scene_{nullptr};
		pyxel::app::renderer* renderer_{nullptr};
		// as chosen in the GPU Perf panel, or in the last run; the renderer
		// keeps it on, when it cannot turn it off
		bool vsync_{true};
		// as chosen, or in the last run; scene_pass falls back to off, when
		// the GPU cannot do it
		pyxel::antialiasing antialiasing_{pyxel::antialiasing::off};
		// as chosen, or in the last run
		unsigned anisotropy_{1};
		unsigned frames_in_flight_{2};
		pyxel::app::output_mode output_{pyxel::app::output_mode::sdr};
		std::optional<pyxel::app::hdr_levels> levels_{};
		// the answer of the dialog of choose_project(), which may come on
		// another thread, even after the application is gone
		std::shared_ptr<pyxel::handoff<std::optional<std::filesystem::path>>> chosen_{
		    std::make_shared<pyxel::handoff<std::optional<std::filesystem::path>>>()};
		// the dialog is open
		bool choosing_{false};
		// the panels shown, as the View menu ticks them
		bool show_camera_{true};
		bool show_perf_{true};
		bool show_log_{true};
		panels::log log_{};
		panels::gpu_perf perf_panel_{};
		panels::camera camera_panel_{};
		// last: its thread stops before anything else here is gone
		loader loader_{};
	};
}  // namespace house
