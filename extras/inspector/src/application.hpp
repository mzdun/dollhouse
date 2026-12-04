// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <filesystem>
#include <memory>
#include <optional>
#include <pyxel/app/application.hpp>
#include <pyxel/app/claim.hpp>
#include <pyxel/camera.hpp>
#include <pyxel/gfx/animator.hpp>
#include <pyxel/gfx/loaded_model.hpp>
#include <pyxel/handoff.hpp>
#include <pyxel/io/interactions.hpp>
#include <pyxel/orbit.hpp>
#include <pyxel/scene.hpp>
#include <pyxel/sun.hpp>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "controls.hpp"
#include "kept.hpp"
#include "loader.hpp"
#include "options.hpp"
#include "panels/camera.hpp"
#include "panels/controls.hpp"
#include "panels/gpu_perf.hpp"
#include "panels/log.hpp"
#include "panels/sun.hpp"

namespace pyxel::sdl3::gpu {
	class scene_pass;
}  // namespace pyxel::sdl3::gpu

namespace inspector {
	// Where the sun or the camera is, in degrees. The yaw is the side
	// of the model it is on: 0 in front of it (+Z), 90 on its +X side. The
	// pitch is the height above the model: 90 straight above, negative
	// below. For the sun, see pyxel::sun::direction(); for the camera, the
	// pitch is the inverse of the one of pyxel::orbit, so a camera looking
	// down at the model has a positive pitch.
	struct aim {
		float yaw{};
		float pitch{};
	};

	class application : public pyxel::app::application {
	public:
		std::string_view name() const noexcept override;
		std::string title() const override;

		bool init(::args::args_view const& args) override;
		pyxel::app::driver_hints driver() const override { return options_.driver; }
		std::unique_ptr<pyxel::app::stack> create_stack(pyxel::app::window_options const& options,
		                                                pyxel::app::driver_hints const& hints) override;

		void setup() override;
		void on_event(pyxel::app::event const& event) override;
		void update(pyxel::app::seconds) override;
		void draw_ui() override;
		void shutdown() override;
		void report_error(std::string_view message) override;

		// ~/.dollhouse-inspector: the menu options, the rendering options of
		// the GPU Perf panel, and the
		// camera, the light and the slots of each model (see kept_model)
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
		pyxel::gfx::loaded_model const& model() const noexcept { return model_; }
		// one per model().objects: the values of its slots and channels
		std::vector<pyxel::gfx::interactions::storage> const& storage() const noexcept { return animator_.storage(); }
		// sets an input slot or a variable of the object, which the next
		// tick of the animator sends along its wires and, for a light
		// source, turns into a transition of its intensity factor; ignores
		// the output slots, a value of another type and the indices out of
		// range
		void next_slot_value(size_t object, size_t slot, pyxel::gfx::interactions::slot_value const& next);
		// requests the state of the object, for the next tick of the
		// animator, which starts the transition to it, interrupting the one
		// running; ignores the objects with no current state and the
		// indices out of range
		void next_object_state(size_t object, size_t state);
		// the active object under the mouse pointer, into model().objects;
		// empty while the pointer is over a panel or outside of the window
		std::optional<size_t> aimed_object() const noexcept { return aimed_; }
		pyxel::camera const& camera() const noexcept { return camera_; }
		pyxel::sun const& sun() const noexcept { return sun_; }
		inspector::aim const& sun_aim() const noexcept { return sun_angles_; }
		// moves the sun and lights the scene with it
		void aim_sun(inspector::aim const& angles);
		// where the camera looks at its target from
		inspector::aim camera_aim() const noexcept;
		// turns the camera around its target, at the same distance
		void aim_camera(inspector::aim const& angles);
		// in stops: the luminance is multiplied by 2^stops before it is
		// written out
		float exposure_stops() const noexcept { return exposure_stops_; }
		void set_exposure(float stops);
		// in degrees, as the yaw of the sun (see pyxel::lighting::sky_yaw)
		int studio_yaw() const noexcept { return studio_yaw_; }
		void set_studio_yaw(int degrees);
		float background_stops() const noexcept { return background_stops_; }
		void set_background(float stops);
		pyxel::tone_map tone_map() const noexcept { return tone_map_; }
		void set_tone_map(pyxel::tone_map tone);

	private:
		void draw_menu();
		// shows the dialog for opening a model, unless it is open already;
		// the answer comes in update()
		void choose_model();
		// keeps the settings of the model shown, then loads the one at
		// `path`, starting it over, with what the settings kept of it; only
		// loads it again, if it is the one opened already
		void open_model(std::filesystem::path const& path);
		// Claims the model for this run, as pending_claim_, until it loads;
		// false, if another run shows it already, which was asked to come
		// to the front instead (see pyxel::app::document_claim).
		bool claim_model(std::filesystem::path const& path);
		// what the settings keep of the model opened now; nothing, if they
		// keep nothing of it
		void read_kept(pyxel::app::settings const& file);
		// the model loaded and what its import had to say: the warnings and
		// the errors Assimp logged (with the infos, the debug and the
		// verbose messages as notes, for each -v), then the notes on the active objects,
		// worded and ranked as `verify` reports them
		void log_loaded(std::vector<pyxel::io::log_line> const& log,
		                std::vector<pyxel::io::interactions::note> const& notes);
		// points the sun at sun_angles_ and lights the scene with it
		void point_sun();
		// hands the sun and the exposure over to the scene
		void relight();
		// what the settings keep of the model, as it is now
		kept_model keep() const;
		// the slots of the model, as they were left in the last run
		void restore_slots(std::vector<kept_slot> const& slots);
		void apply(load_result result);
		// takes the action of the object, an index into its actions or
		// gfx::interactions::default_interaction, if its current state has
		// that edge; false for no such edge or an object out of range
		bool apply(size_t object, std::ptrdiff_t action);
		// the commands of controls.hpp
		void bind_controls();
		// the orbit looks at the whole model again; after every reset
		void frame_camera();
		// the orbit looks at the whole model again, from where it looks now
		void center_camera();
		// the default interaction on the aimed object: the first action
		// available in its current state
		void activate_object();
		// opens the menu of the actions of the aimed object, or closes the
		// open one
		void show_options();
		// the menu show_options() opened, around the middle of the
		// highlight of options_for_
		void draw_options_menu();
		// hands the camera over to the scene, after it moves or the window
		// gets a new size
		void update_camera();
		void update_title();
		// hands the draws over to the scene, with the groups glowing with
		// the intensity of their light sources; the planes of the camera
		// follow the model as it moves
		void redraw();
		// the box around the model, with its active objects in their
		// current states
		pyxel::AABB posed_bounds() const;
		// finds the active object under the pointer again, if the pointer,
		// the camera or the model moved since the last time
		void update_aim();
		// outlines the meshes the aimed object highlights, from draws_
		void update_highlight();

		options options_{};
		pyxel::gfx::loaded_model model_{};
		// the storage of the active objects, their transitions and the
		// signals along the wires of the model
		pyxel::gfx::interactions::animator animator_{};
		pyxel::orbit orbit_{};
		orbit_speeds speeds_{default_orbit_speeds()};
		// what the orbit looks like now
		pyxel::camera camera_{};
		bool camera_moved_{false};
		// the model moved since the camera was handed over: an open door
		// may stick out of the box the near and far planes were set for
		bool subject_moved_{false};
		// where the mouse pointer is, in screen coordinates (see
		// pyxel::app::mouse_moved); empty outside of the window
		std::optional<glm::vec2> pointer_{};
		// the pointer aimed_ was found for, empty over a panel, and whether
		// the scene changed since
		std::optional<glm::vec2> aimed_from_{};
		bool aim_changed_{true};
		std::optional<size_t> aimed_{};
		// the object whose actions the menu shows, and the middle of its
		// highlight when the menu opened, in the space of the model
		std::optional<size_t> options_for_{};
		glm::vec3 options_at_{};
		// what the scene draws now, for update_highlight() to pick from
		std::vector<pyxel::draw_item> draws_{};
		// fixed in the world, so it lights the model the same way after
		// every framing of the camera
		pyxel::sun sun_{};
		// close to the default of pyxel::sun, normalize(1, 4, 3): about
		// 18.4° and 51.7°
		inspector::aim sun_angles_{.yaw = 18.4f, .pitch = 51.7f};
		// a white surface facing the sun, with the ambient light of 0.2 of
		// the sun, has a luminance of about 1.2 / π, which 2^1.4 brings up
		// to about 1
		float exposure_stops_{1.4f};
		// see pyxel::lighting::sky_yaw, in degrees
		int studio_yaw_{};
		// see pyxel::lighting::background_stops
		float background_stops_{};
		pyxel::tone_map tone_map_{pyxel::tone_map::neutral};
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
		// the last stamp of loaded::resets, which started the model over
		unsigned resets_applied_{0};
		// the path of model_, once one is loaded: the settings keep the
		// model under it, even while another one is on its way
		std::optional<std::filesystem::path> shown_path_{};
		// The claim on the model of shown_path_, and the one on the model of
		// options_, until it loads (it may still load after a failure, once
		// the file changes); the requests of other runs on either come to
		// update(). An unanswered claim on the model shown leaves its entry
		// in the settings to the run, which holds it.
		pyxel::app::document_claim claim_{};
		std::optional<pyxel::app::document_claim> pending_claim_{};
		// the answer of the dialog of choose_model(), which may come on
		// another thread, even after the application is gone
		std::shared_ptr<pyxel::handoff<std::optional<std::filesystem::path>>> chosen_{
		    std::make_shared<pyxel::handoff<std::optional<std::filesystem::path>>>()};
		// the dialog is open
		bool choosing_{false};
		bool show_demo_{false};
		// the first frame looked for a saved layout, and built one without
		// it (see draw_ui())
		bool layout_checked_{false};
		// what the last run left of the model, to be restored, once the
		// model is loaded
		std::optional<kept_model> kept_{};
		panels::log log_{};
		panels::gpu_perf perf_panel_{};
		panels::sun sun_panel_{};
		panels::camera camera_panel_{};
		panels::controls controls_panel_{};
		// last: its thread stops before anything else here is gone
		loader loader_{};
	};
}  // namespace inspector
