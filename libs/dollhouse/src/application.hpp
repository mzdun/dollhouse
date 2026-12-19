// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <plans/settings.hpp>
#include <plans/sky_box.hpp>
#include <plans/values.hpp>
#include <pyxel/app/application.hpp>
#include <pyxel/camera.hpp>
#include <pyxel/free_flight.hpp>
#include <pyxel/gfx/animator.hpp>
#include <pyxel/handoff.hpp>
#include <pyxel/math/glm.hpp>
#include <pyxel/scene.hpp>
#include <pyxel/sky_builder.hpp>
#include <pyxel/sun.hpp>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "controls.hpp"
#include "loader.hpp"
#include "options.hpp"
#include "panels/camera.hpp"
#include "panels/gpu_perf.hpp"
#include "panels/log.hpp"
#include "panels/sky.hpp"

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
	// the Reset of the Sky panel: the sun of the Inspector, close to the
	// default of pyxel::sun, and the seam of the sky box in the south
	inline constexpr plans::compass_aim default_sun{.yaw = plans::as_deg(18.4), .pitch = plans::as_deg(51.7)};
	// The Reset of the Camera panel. The light of a sky box shows a white
	// surface facing the sun as pyxel::sun does: with its ambient light of
	// 0.2, at about 1.2 / π, which 2^1.4 brings up to about 1, as in the
	// Inspector.
	inline constexpr float default_exposure_stops = 1.4f;
	// the range of the exposure and the background, either way
	inline constexpr float max_stops = 8.0f;
	// the camera framing the house from the +Y of the plan, 45° up, looking
	// back at it; +Y of the plan is +Z of the world
	inline constexpr glm::vec3 default_camera_side{0.0f, 1.0f, 1.0f};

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

		// ~/.dollhouse: the panels shown, the field of view, the rendering
		// options of the GPU Perf panel, the light of the Sky panel, the
		// exposure and tone map of the Camera panel, and where the camera of
		// each project was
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
		// The Sky panel, kept in the settings: the sun and the seam of the
		// sky box, by the compass of the project, in place of the sun of
		// its `sky-box`. The intensity and the ambience still come from
		// the project, or its HDR picture.
		plans::compass_aim const& sun_aim() const noexcept { return sun_aim_; }
		void aim_sun(plans::compass_aim const& aim);
		// a sky map of the project is shown, to turn and to brighten
		bool has_sky() const noexcept { return sky_map_ != nullptr; }
		// the compass direction of the seam of the sky box (see
		// plans::default_seam)
		plans::angle sky_yaw() const noexcept { return sky_yaw_; }
		void set_sky_yaw(plans::angle yaw);
		// default_sun and plans::default_seam
		void reset_sky();

		// The Camera panel. The exposure, over the one of the light, the
		// background, over the brightness of the sky box, and the tone map
		// are kept in the settings.
		float exposure_stops() const noexcept { return exposure_stops_; }
		void set_exposure(float stops);
		float background_stops() const noexcept { return background_stops_; }
		void set_background(float stops);
		pyxel::tone_map tone_map() const noexcept { return tone_map_; }
		void set_tone_map(pyxel::tone_map tone);
		// where the camera looks, by the compass of the project
		plans::compass_aim camera_aim() const noexcept;
		// turns the camera where it stands
		void aim_camera(plans::compass_aim const& aim);
		// a house to frame with reset_camera()
		bool has_house() const noexcept { return framed_project_.has_value(); }
		// default_exposure_stops, no change to the background, the neutral
		// tone map, and the camera on default_camera_side of the house
		void reset_camera();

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
		// The ids of the models in the scene: the house, then the external
		// models, each after its id from the loader.
		static constexpr size_t house_scene_id = 0;
		static constexpr size_t scene_id(size_t external) noexcept { return external + 1; }
		// the draws and the lights of house_, and of the external models
		// loaded so far, at every node placing them, posed by its animator
		void show_draws();
		// Takes the house of a run. With `keep`, for a house of the project
		// shown, the external models loaded already stay, by their paths,
		// until the run loads them again, and so do the states of the
		// nodes placing them, by the names of the nodes (the unnamed ones,
		// by the order they place the same model in): a new plan resets
		// the walls and the floors, not the furniture.
		void place_house(loaded& next, bool keep);
		// The startup phase of the external model of the id, run once and
		// handed to the animator of every node placing it, which starts
		// over, but the ones `kept` (by the indices of placed_); returns the
		// plan it took.
		pyxel::gfx::interactions::burst_plan start_placements(size_t model, std::vector<bool> const& kept = {});
		// The wires of the project between the nodes of placed_, each one
		// waiting for the models on both of its sides; the house must be
		// placed, and its animators started.
		void plan_wires();
		// connects the wires whose models are both loaded now, with the
		// warnings for what does not fit in the log
		void connect_wires();
		// the active object under the crosshair, while the mouse is locked,
		// found again when the camera, the house or the poses change
		void update_aim();
		// the outline of the object under the crosshair, as it is posed now
		void update_highlight();
		// locks the mouse, or, locked, takes the default action of the
		// object under the crosshair
		void activate_object();
		// Hands house_ over to the scene; `alone` drops the other models, the
		// external ones of an older run. With `frame`, puts the camera where
		// the last run of the project left it, or as reset_camera() does.
		void show_house(bool frame, bool alone);
		// the camera on default_camera_side of house_
		void frame_house();
		// hands the sky box of the project over to the scene, or, with none,
		// the viewer's own sun, with no sky map
		void show_sky(loaded_sky const* sky);
		// hands the light of the panels over to the scene
		void relight();
		void update_title();
		// --register: the .house files open with this executable
		void register_file_type();
		// --unregister: undoes --register for this user
		void unregister_file_type();

		options options_{};
		// the house, where its external models are placed, and the ones
		// loaded so far, by their ids from the loader
		pyxel::gfx::loaded_model house_{};
		std::vector<loaded::flatten_node> placed_{};
		// one per placed_: the storage of the active objects of its model,
		// their transitions and the signals on its wires; started once the
		// model is loaded
		std::vector<pyxel::gfx::interactions::animator> animators_{};
		// one reference of a wire, from the node `from` of placed_ to the node
		// `to`, both waiting for their models
		struct pending_wire {
			size_t from{};
			size_t wire{};    // into the wires of the node
			size_t target{};  // into the inputs of the wire
			size_t to{};
		};
		std::vector<pending_wire> pending_wires_{};
		// the connections of the wires, by the indices of placed_, and the
		// clock of all the animators, which sends signals along them
		std::vector<pyxel::gfx::interactions::placed_wire> wires_{};
		pyxel::gfx::interactions::circuit circuit_{};
		// the lines about the wires logged in this run, as a run may place
		// the same house twice
		std::set<std::string> wire_lines_{};
		// the object under the crosshair, of the node `placement` of placed_
		std::optional<pyxel::placed_aim> aimed_{};
		bool aim_changed_{true};
		bool aimed_locked_{false};
		std::map<size_t, pyxel::gfx::loaded_model> externals_{};
		// the revisions of the imports of externals_, by the same ids: a
		// model handed over again, unchanged, is not placed again
		std::map<size_t, unsigned long long> revisions_{};
		// the paths of the external models of the house, by their ids
		std::vector<std::filesystem::path> model_paths_{};
		unsigned long long project_cookie_{};
		// the project the camera was last pointed at; a new house of the same
		// project leaves the camera where it is
		std::optional<std::filesystem::path> framed_project_{};
		// the viewer's own, for a project without a sky box
		pyxel::sun sun_{};
		// the light of the project: the sky box with its map, if it can be
		// shown, and its north, from its house
		std::optional<plans::sky> sky_box_{};
		std::shared_ptr<pyxel::built_sky const> sky_map_{};
		plans::angle north_{plans::settings::default_north};
		// the Sky and the Camera panels, as chosen, or in the last run
		plans::compass_aim sun_aim_{default_sun};
		plans::angle sky_yaw_{plans::default_seam};
		float exposure_stops_{default_exposure_stops};
		float background_stops_{};
		pyxel::tone_map tone_map_{pyxel::tone_map::neutral};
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
		bool show_sky_{true};
		panels::log log_{};
		panels::gpu_perf perf_panel_{};
		panels::camera camera_panel_{};
		panels::sky sky_panel_{};
		// last: its thread stops before anything else here is gone
		loader loader_{};
	};
}  // namespace house
