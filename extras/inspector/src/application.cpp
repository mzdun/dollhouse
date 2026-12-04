// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include "application.hpp"

#include <imgui.h>
#include <imgui_internal.h>
#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <format>
#include <memory>
#include <numbers>
#include <optional>
#include <pyxel/base/str.hpp>
#include <pyxel/dialogs.hpp>
#include <pyxel/scene.hpp>
#include <pyxel/sdl3/gpu/imgui_stack.hpp>
#include <pyxel/sdl3/gpu/scene_pass.hpp>
#include <pyxel/sky.hpp>
#include <pyxel/version.hpp>
#include <sky_data.hpp>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <variant>
#include <vector>

namespace inspector {
	using namespace std::literals;

	std::string_view application::name() const noexcept { return "inspector"sv; }

	std::string application::title() const { return "Inspector"s; }

	bool application::init(::args::args_view const& args) {
		options_ = parse_options(args, title());

		// another run shows the model and came to the front: nothing more
		// to do here
		if (options_.model_path && !claim_model(*options_.model_path)) return false;

		if (options_.model_path) {
			loader_.open(*options_.model_path);
			loader_.reload();
		}
		return true;
	}

	std::unique_ptr<pyxel::app::stack> application::create_stack(pyxel::app::window_options const& options,
	                                                             pyxel::app::driver_hints const& hints) {
		auto stack = std::make_unique<pyxel::sdl3::gpu::imgui_stack>(options, hints);
		scene_ = &stack->scene();
		renderer_ = &stack->renderer();
		// before the first frame, so the swapchain starts with it
		renderer_->set_vsync(vsync_);
		scene_->set_antialiasing(antialiasing_);
		// as the scene pass and the renderer clamp them, for the settings
		scene_->set_anisotropy(anisotropy_);
		anisotropy_ = scene_->anisotropy();
		renderer_->set_frames_in_flight(frames_in_flight_);
		frames_in_flight_ = renderer_->frames_in_flight();
		// kept as chosen, even when the window cannot show it, as the
		// antialiasing
		renderer_->set_output(output_);
		renderer_->set_levels(levels_);
		// the studio of data/licenses/monochrome_studio_02.txt
		scene_->set_sky(pyxel::read_sky_map(sky_data::monochrome_studio_02));
		return stack;
	}

	void application::setup() {
		log_.note(std::format("{} {}", title(), PYXEL_VERSION_STR));
		point_sun();
		bind_controls();
		frame_camera();
	}

	pyxel::antialiasing application::antialiasing() const noexcept {
		return scene_ ? scene_->antialiasing() : pyxel::antialiasing::off;
	}

	std::span<pyxel::antialiasing const> application::antialiasing_modes() const noexcept {
		if (!scene_) return {};
		return scene_->antialiasing_modes();
	}

	void application::set_antialiasing(pyxel::antialiasing mode) {
		antialiasing_ = mode;
		if (scene_) scene_->set_antialiasing(mode);
		settings_changed();
	}

	void application::set_anisotropy(unsigned max) {
		anisotropy_ = max;
		if (scene_) {
			scene_->set_anisotropy(max);
			anisotropy_ = scene_->anisotropy();
		}
		settings_changed();
	}

	void application::set_frames_in_flight(unsigned count) {
		frames_in_flight_ = count;
		if (renderer_) {
			renderer_->set_frames_in_flight(count);
			frames_in_flight_ = renderer_->frames_in_flight();
		}
		settings_changed();
	}

	void application::set_output(pyxel::app::output_mode mode) {
		output_ = mode;
		if (renderer_) renderer_->set_output(mode);
		settings_changed();
	}

	void application::set_levels(std::optional<pyxel::app::hdr_levels> const& levels) {
		levels_ = levels;
		if (renderer_) renderer_->set_levels(levels);
		settings_changed();
	}

	void application::set_vsync(bool on) {
		vsync_ = on;
		if (renderer_) renderer_->set_vsync(on);
		settings_changed();
	}

	void application::on_event(pyxel::app::event const& event) {
		if (auto const* moved = std::get_if<pyxel::app::mouse_moved>(&event))
			pointer_ = glm::vec2{moved->x, moved->y};
		else if (std::holds_alternative<pyxel::app::mouse_left>(event))
			pointer_.reset();
	}

	void application::update(pyxel::app::seconds elapsed) {
		// another run was started on the model shown here, or on the one on
		// its way
		auto const shown = claim_.take_activation();
		auto const pending = pending_claim_ ? pending_claim_->take_activation() : std::nullopt;
		if (shown || pending) raise_window();

		if (auto chosen = chosen_->take()) {
			choosing_ = false;
			if (*chosen) open_model(**chosen);
		}
		if (auto result = loader_.take()) apply(std::move(*result));

		if (animator_.update(model_, elapsed.count())) redraw();

		// the listeners of the axis commands ran before this
		if (camera_moved_ || subject_moved_ || pixel_size() != frame_size_) update_camera();
		update_aim();
	}

	void application::update_aim() {
		// over a panel, the pointer aims at the panel, not the scene
		auto const pointer = ImGui::GetIO().WantCaptureMouse ? std::nullopt : pointer_;
		if (!aim_changed_ && pointer == aimed_from_) return;
		aim_changed_ = false;
		aimed_from_ = pointer;

		auto const previous = aimed_;
		aimed_.reset();
		auto const window = window_size();
		if (pointer && window.width > 0 && window.height > 0 && frame_size_.height > 0) {
			// the scene fills the window, so its NDC are the ones of the window
			glm::vec2 const ndc{2.0f * pointer->x / static_cast<float>(window.width) - 1.0f,
			                    1.0f - 2.0f * pointer->y / static_cast<float>(window.height)};
			auto const aspect = static_cast<float>(frame_size_.width) / static_cast<float>(frame_size_.height);
			if (auto const aimed = model_.aim(camera_.ray_through(ndc, aspect), storage())) aimed_ = aimed->object;
		}
		if (aimed_ != previous) update_highlight();
	}

	void application::update_highlight() {
		if (!scene_) return;

		// the object of the open menu, while the pointer is on the menu
		auto const target = options_for_ ? options_for_ : aimed_;
		std::vector<pyxel::draw_item> highlighted{};
		if (target && *target < storage().size()) {
			auto const nodes = model_.highlighted_nodes(*target, storage()[*target]);
			for (auto const& draw : draws_) {
				if (std::ranges::binary_search(nodes, draw.node)) highlighted.push_back(draw);
			}
		}

		// the accent of the UI, as the grab of a slider has it, and a line
		// as wide as the UI is scaled
		auto const& style = ImGui::GetStyle();
		auto const accent = style.Colors[ImGuiCol_SliderGrab];
		scene_->set_highlight_style({accent.x, accent.y, accent.z, accent.w}, 2.0f * style.FontScaleDpi);
		scene_->set_highlight(std::move(highlighted));
	}

	namespace {
		// ImGui has saved a layout with the panels in it, which it loaded
		// before the first frame; a window it has never seen has no
		// settings
		bool has_saved_layout() { return ImGui::FindWindowSettingsByID(ImHashStr("Sun")) != nullptr; }

		// The layout of a first run: the Log along the bottom, the Sun, the
		// Camera and GPU Perf in a column on the left, the Lights and the
		// Objects as two tabs on the right, the Lights shown, and the scene
		// in the rest. The shares are of the layout made by hand on a window
		// of 3840 by 2019 pixels; each split takes the panel off the scene,
		// which stays the central node. The tab chosen later is kept with
		// the layout.
		void build_first_layout(ImGuiID dockspace) {
			ImGui::DockBuilderSetNodeSize(dockspace, ImGui::GetMainViewport()->WorkSize);

			ImGuiID scene = dockspace;
			auto const log = ImGui::DockBuilderSplitNode(scene, ImGuiDir_Down, 0.13f, nullptr, &scene);
			auto const left = ImGui::DockBuilderSplitNode(scene, ImGuiDir_Left, 0.125f, nullptr, &scene);
			auto const controls = ImGui::DockBuilderSplitNode(scene, ImGuiDir_Right, 0.16f, nullptr, &scene);

			ImGuiID lower = left;
			auto const sun = ImGui::DockBuilderSplitNode(lower, ImGuiDir_Up, 0.13f, nullptr, &lower);
			auto const camera = ImGui::DockBuilderSplitNode(lower, ImGuiDir_Up, 0.24f, nullptr, &lower);

			ImGui::DockBuilderDockWindow("Log", log);
			ImGui::DockBuilderDockWindow("Lights", controls);
			ImGui::DockBuilderDockWindow("Objects", controls);
			ImGui::DockBuilderDockWindow("Sun", sun);
			ImGui::DockBuilderDockWindow("Camera", camera);
			ImGui::DockBuilderDockWindow("GPU Perf", lower);
			// the last one docked would be shown; the ID of a tab is the one of
			// "#TAB" within its window (see ImGuiWindow::TabId)
			ImGui::DockBuilderGetNode(controls)->SelectedTabId = ImHashStr("#TAB", 0, ImHashStr("Lights"));
			ImGui::DockBuilderFinish(dockspace);
		}
	}  // namespace

	void application::draw_ui() {
		auto const dockspace = ImGui::DockSpaceOverViewport(0, nullptr, ImGuiDockNodeFlags_PassthruCentralNode);
		// before the panels begin, so they go where the layout puts them
		if (!layout_checked_) {
			layout_checked_ = true;
			if (!has_saved_layout()) build_first_layout(dockspace);
		}
		draw_menu();
		perf_panel_.draw(*this);
		log_.draw();
		sun_panel_.draw(*this);
		camera_panel_.draw(*this);
		controls_panel_.draw(*this);
		draw_options_menu();

		// closed with its own button
		auto const demo = show_demo_;
		if (show_demo_) ImGui::ShowDemoWindow(&show_demo_);
		if (show_demo_ != demo) settings_changed();
	}

	void application::shutdown() {
		// stops the watcher first, as it wakes the loader up
		loader_.shutdown();
	}

	namespace {
		namespace gfx_ia = pyxel::gfx::interactions;
	}  // namespace

	void application::next_slot_value(size_t object_index, size_t slot_index, gfx_ia::slot_value const& next) {
		if (animator_.set_slot(model_, object_index, slot_index, next)) settings_changed();
	}

	void application::next_object_state(size_t object_index, size_t state_index) {
		if (object_index >= model_.objects.size() || object_index >= storage().size()) return;
		auto const& object = model_.objects[object_index].object;
		auto const& state = storage()[object_index].state;
		if (!state || state_index >= object.states.size() || *state == state_index) return;
		animator_.go_to(object_index, state_index);
	}

	void application::restore_slots(std::vector<kept_slot> const& slots) {
		for (auto const& kept : slots) {
			for (size_t object_index = 0; object_index < model_.objects.size() && object_index < storage().size();
			     ++object_index) {
				auto const& object = model_.objects[object_index].object;
				if (object.name != kept.object) continue;

				auto& storage = animator_.storage()[object_index];
				for (size_t index = 0; index < object.slots.size() && index < storage.slots.size(); ++index) {
					auto const& slot = object.slots[index];
					if (slot.name != kept.slot || slot.type != kept.type) continue;
					storage.slots[index] = gfx_ia::retagged(kept.value, slot.type);
				}
			}
		}
	}

	void application::redraw() {
		// the objects moved, or the model is new
		aim_changed_ = true;
		if (!scene_) return;

		// one per object; glow_factors() skips the geometry-based ones
		std::vector<double> light_factors(model_.objects.size(), 1.0);
		for (size_t index = 0; index < light_factors.size() && index < storage().size(); ++index)
			light_factors[index] = storage()[index].light.value_or(1.0);

		auto const glows = model_.glow_factors(light_factors);
		auto const precise = model_.moves(storage());
		std::vector<glm::mat4> const moves(precise.begin(), precise.end());
		// the near and far planes around the model as it is posed now
		orbit_.set_subject(model_.bounds(moves));
		subject_moved_ = true;
		draws_ = pyxel::draw_list(model_, moves, glows);
		scene_->set_draws(draws_);
		// the outline moves with the meshes
		update_highlight();
		scene_->set_lights(pyxel::punctual_lights(model_, moves, light_factors));
		scene_->set_area_lights(pyxel::area_lights(model_, moves, light_factors));
	}

	pyxel::AABB application::posed_bounds() const {
		auto const precise = model_.moves(storage());
		std::vector<glm::mat4> const moves(precise.begin(), precise.end());
		return model_.bounds(moves);
	}

	namespace {
		float degrees_of(float radians) noexcept { return radians * 180.0f / std::numbers::pi_v<float>; }

		float radians_of(float degrees) noexcept { return degrees * std::numbers::pi_v<float> / 180.0f; }
	}  // namespace

	inspector::aim application::camera_aim() const noexcept {
		// pyxel::orbit pitches the view up; the aim, the camera up
		return {.yaw = degrees_of(orbit_.yaw()), .pitch = -degrees_of(orbit_.pitch())};
	}

	void application::aim_camera(inspector::aim const& angles) {
		orbit_.look(orbit_.origin(), orbit_.distance(), radians_of(angles.yaw), -radians_of(angles.pitch));
		camera_moved_ = true;
	}

	void application::aim_sun(inspector::aim const& angles) {
		sun_angles_ = angles;
		point_sun();
		settings_changed();
	}

	void application::point_sun() {
		sun_.towards = pyxel::sun::direction(pyxel::math::degrees{static_cast<double>(sun_angles_.yaw)},
		                                     pyxel::math::degrees{static_cast<double>(sun_angles_.pitch)});
		relight();
	}

	void application::set_exposure(float stops) {
		exposure_stops_ = stops;
		relight();
		settings_changed();
	}

	void application::set_studio_yaw(int degrees) {
		studio_yaw_ = degrees;
		relight();
		settings_changed();
	}

	void application::set_background(float stops) {
		background_stops_ = stops;
		relight();
		settings_changed();
	}

	void application::set_tone_map(pyxel::tone_map tone) {
		tone_map_ = tone;
		relight();
		settings_changed();
	}

	void application::relight() {
		if (!scene_) return;
		auto light = pyxel::lighting_of(sun_, std::exp2(exposure_stops_));
		light.tone = tone_map_;
		light.background_stops = background_stops_;
		light.sky_yaw = static_cast<float>(studio_yaw_) * std::numbers::pi_v<float> / 180.0f;
		scene_->set_lighting(light);
	}

	void application::choose_model() {
		if (choosing_) return;
		choosing_ = true;

		pyxel::app::open_file_options options{
		    .filters = {{.name = "glTF models"s, .pattern = "glb;gltf"s}, {.name = "All files"s, .pattern = "*"s}},
		};
		// next to the model opened now
		if (options_.model_path) options.location = *options_.model_path;
		// the slot, not the application, as the answer may come after it
		// is gone
		open_file(options,
		          [chosen = chosen_](std::optional<std::filesystem::path> path) { chosen->post(std::move(path)); });
	}

	void application::open_model(std::filesystem::path const& chosen) {
		std::error_code ec{};
		auto path = std::filesystem::weakly_canonical(chosen, ec);
		if (ec) path = chosen;
		if (options_.model_path == path) {
			loader_.reload();
			return;
		}

		// the model shown keeps its entry, as it is now, before another
		// one takes its place in the settings
		write_settings();

		if (path == shown_path_) {
			// back to the model shown after a failed load: this run holds it
			// already, and lets the one, which failed, go
			pending_claim_.reset();
		} else if (!claim_model(path)) {
			// another run shows it; this one keeps its model
			log_.note(std::format("[Load] {} is open in another {}", pyxel::as_str(path.u8string()), title()));
			return;
		}

		options_.model_path = std::move(path);
		read_kept(current_settings());
		point_sun();
		loader_.open(*options_.model_path);
		loader_.reload();
	}

	bool application::claim_model(std::filesystem::path const& path) {
		using pyxel::app::claim_status;

		auto next = pyxel::app::document_claim::claim(name(), path);
		if (next.status() == claim_status::activated) return false;

		if (next.status() == claim_status::unanswered) {
			log_.warning(
			    std::format("[Load] {} is open in another {}, which does not answer; what is set here is not "
			                "kept for the next run",
			                pyxel::as_str(path.u8string()), title()));
		}
		// the claim on the model shown stays, until this one loads; one
		// pending before lets its model go
		pending_claim_ = std::move(next);
		return true;
	}

	void application::report_error(std::string_view message) { pyxel::dialogs::report_issue(title(), message); }

	void application::draw_menu() {
		if (!ImGui::BeginMainMenuBar()) return;

		if (ImGui::BeginMenu("File")) {
			if (ImGui::MenuItem("Open...", "Ctrl+O", false, !choosing_)) choose_model();
			if (ImGui::MenuItem("Reload", "F5", false, options_.model_path.has_value())) loader_.reload();
			ImGui::Separator();
			if (ImGui::MenuItem("Exit")) quit();
			ImGui::EndMenu();
		}
		if (ImGui::BeginMenu("View")) {
			if (ImGui::MenuItem("Center camera", "C")) center_camera();
			if (ImGui::MenuItem("Show options", "Q")) show_options();
			ImGui::Separator();
			if (ImGui::MenuItem("ImGui demo", nullptr, &show_demo_)) settings_changed();
			ImGui::EndMenu();
		}
		ImGui::EndMainMenuBar();
	}

	void application::draw_options_menu() {
		static constexpr auto popup_id = "##object-options";
		auto const open = options_for_ && *options_for_ < model_.objects.size() && *options_for_ < storage().size();
		if (!open) {
			options_for_.reset();
			// closed by Q, or the model got reloaded under it
			if (ImGui::BeginPopup(popup_id)) {
				ImGui::CloseCurrentPopup();
				ImGui::EndPopup();
			}
			return;
		}
		if (!ImGui::IsPopupOpen(popup_id)) ImGui::OpenPopup(popup_id);

		// centered on the middle of the highlight, as the camera sees it
		// now; the middle of the window, if it is behind the camera
		auto const* viewport = ImGui::GetMainViewport();
		auto at = viewport->GetCenter();
		if (frame_size_.height > 0) {
			auto const aspect = static_cast<float>(frame_size_.width) / static_cast<float>(frame_size_.height);
			auto const clip = camera_.projection(aspect) * camera_.view() * glm::vec4{options_at_, 1.0f};
			if (clip.w > 0.0f) {
				at = {viewport->Pos.x + (clip.x / clip.w + 1.0f) * 0.5f * viewport->Size.x,
				      viewport->Pos.y + (1.0f - clip.y / clip.w) * 0.5f * viewport->Size.y};
			}
		}
		ImGui::SetNextWindowPos(at, ImGuiCond_Always, {0.5f, 0.5f});

		if (!ImGui::BeginPopup(popup_id, ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings)) {
			// closed by a click outside of it, or by Escape
			options_for_.reset();
			update_highlight();
			return;
		}

		auto const object_index = *options_for_;
		auto const& object = model_.objects[object_index].object;
		auto const& state = storage()[object_index].state;
		ImGui::SeparatorText(object.name.c_str());

		// the labelled actions of the current state; the default
		// interaction has no label of its own
		auto any = false;
		if (state && *state < object.states.size()) {
			for (auto const& [action, target] : object.states[*state].machine) {
				if (action < 0 || static_cast<size_t>(action) >= object.actions.size()) continue;
				any = true;
				ImGui::PushID(static_cast<int>(action));
				if (ImGui::MenuItem(object.actions[static_cast<size_t>(action)].c_str()) &&
				    apply(object_index, action)) {
					options_for_.reset();
					update_highlight();
				}
				ImGui::PopID();
			}
		}
		if (!any) ImGui::TextDisabled("No actions");

		ImGui::Separator();
		if (ImGui::MenuItem("Go to object")) {
			controls_panel_.go_to(object_index);
			options_for_.reset();
			update_highlight();
		}
		ImGui::EndPopup();
	}

	void application::apply(load_result result) {
		// an import started before another model was opened
		auto const path = std::visit([](auto const& item) { return item.path; }, result);
		if (path != options_.model_path) return;

		if (auto* next = std::get_if<loaded>(&result)) {
			model_ = std::move(next->model);
			shown_path_ = std::move(next->path);
			// the model shown now is the one claimed last; a reload of the
			// same model has no claim pending
			if (pending_claim_) {
				claim_ = std::move(*pending_claim_);
				pending_claim_.reset();
			}
			aim_changed_ = true;
			log_loaded(next->log, next->notes);

			// every reload starts the objects over, from their defaults;
			// the first one, from where the last run left them
			animator_.reset(model_);
			if (kept_) restore_slots(kept_->slots);
			// the wires settle the objects before the model is shown
			auto const plan = animator_.start(model_);
			log_.note(std::format("[Wires] {} startup tick(s)", plan.ticks));
			for (auto const& [object, slot] : plan.cycles) {
				auto const& loaded = model_.objects[object].object;
				log_.warning(
				    std::format("[Wires] The wires run in a cycle through `{}.{}`; its signals go on after "
				                "the startup",
				                loaded.name, loaded.slots[slot].name));
			}

			update_title();
			if (scene_) {
				scene_->set_model(model_);
				redraw();
			}
			if (next->resets != resets_applied_) {
				resets_applied_ = next->resets;
				// TODO: reset the states of the active objects, once there are some
				frame_camera();
				if (kept_ && kept_->camera) {
					auto const& camera = *kept_->camera;
					orbit_.look(camera.origin, camera.distance, camera.yaw, camera.pitch);
					update_camera();
				}
				kept_.reset();
				// the model gets its place in the settings
				settings_changed();
			} else {
				// the camera stays where the user left it
				orbit_.set_subject(posed_bounds());
				camera_moved_ = true;
			}
			return;
		}

		// a failed load keeps the previous model
		log_.error(std::format("[Load] {}", std::get<failed>(result).message));
	}

	namespace {
		using severity = panels::log::severity;

		// as `verify` reports the notes
		std::pair<severity, std::string_view> describe(pyxel::io::interactions::note::kind what) noexcept {
			switch (what) {
				case pyxel::io::interactions::note::upgraded:
					break;
				case pyxel::io::interactions::note::ignored:
					return {severity::warning, "read in part"sv};
				case pyxel::io::interactions::note::dropped:
					return {severity::error, "left out"sv};
			}
			return {severity::note, "upgraded"sv};
		}
	}  // namespace

	void application::log_loaded(std::vector<pyxel::io::log_line> const& log,
	                             std::vector<pyxel::io::interactions::note> const& notes) {
		if (options_.model_path) log_.note(std::format("[Load] {}", pyxel::as_str(options_.model_path->u8string())));
		// the infos, the debug and the verbose messages of Assimp would
		// bury the rest; each -v shows one more of them
		for (auto const& [level, text] : log) {
			using line = pyxel::io::log_line;
			auto const shown = level == line::verbose ? options_.verbose >= 3
			                   : level == line::debug ? options_.verbose >= 2
			                   : level == line::info  ? options_.verbose >= 1
			                                          : true;
			if (!shown) continue;
			auto const severity = level == line::error     ? panels::log::severity::error
			                      : level == line::warning ? panels::log::severity::warning
			                                               : panels::log::severity::note;
			log_.add(severity, std::format("[Import] {}", text));
		}
		for (auto const& note : notes) {
			auto const [level, action] = describe(note.what);
			log_.add(level, std::format("[Import] Active object `{}`: {}: {}",
			                            note.object.empty() ? "<unnamed>"sv : note.object, action, note.reason));
		}
	}

	void application::bind_controls() {
		auto& keys = input();
		add_menu_mappings(keys);
		add_camera_mappings(keys);

		keys.add_listener(cmd::open_model, [this] { choose_model(); });
		keys.add_listener(cmd::reload, [this] {
			if (options_.model_path) loader_.reload();
		});

		// the mouse turns by `turn_per_window` across the height of the
		// window, the unit of its motion
		auto const turn = [this](pyxel::input::axis_value value) {
			auto const height = static_cast<float>(window_size().height);
			auto const per_unit = height > 0.0f ? speeds_.turn_per_window / height : 0.0f;
			camera_moved_ = true;
			return value.held * speeds_.turn_per_second + value.moved * per_unit;
		};
		keys.add_listener(cmd::turn_clockwise, [this, turn](auto value) { orbit_.turn(turn(value), 0.0f); });
		keys.add_listener(cmd::turn_counter_clockwise, [this, turn](auto value) { orbit_.turn(-turn(value), 0.0f); });
		keys.add_listener(cmd::turn_up, [this, turn](auto value) { orbit_.turn(0.0f, turn(value)); });
		keys.add_listener(cmd::turn_down, [this, turn](auto value) { orbit_.turn(0.0f, -turn(value)); });

		auto const zoom = [this](pyxel::input::axis_value value) {
			camera_moved_ = true;
			return value.held * speeds_.zoom_per_second + value.moved * speeds_.zoom_per_notch;
		};
		keys.add_listener(cmd::zoom_in, [this, zoom](auto value) { orbit_.zoom(zoom(value)); });
		keys.add_listener(cmd::zoom_out, [this, zoom](auto value) { orbit_.zoom(-zoom(value)); });

		// a mouse drag moves the origin as far as the pointer moves on the
		// screen
		auto const truck = [this](pyxel::input::axis_value value) {
			auto const units = orbit_.units_per_meter(static_cast<float>(window_size().height));
			auto const per_unit = units > 0.0f ? 1.0f / units : 0.0f;
			camera_moved_ = true;
			return value.held * speeds_.truck_per_second * orbit_.distance() + value.moved * per_unit;
		};
		keys.add_listener(cmd::truck_up, [this, truck](auto value) { orbit_.truck(0.0f, truck(value)); });
		keys.add_listener(cmd::truck_down, [this, truck](auto value) { orbit_.truck(0.0f, -truck(value)); });
		keys.add_listener(cmd::truck_left, [this, truck](auto value) { orbit_.truck(-truck(value), 0.0f); });
		keys.add_listener(cmd::truck_right, [this, truck](auto value) { orbit_.truck(truck(value), 0.0f); });
		keys.add_listener(cmd::center_camera, [this] { center_camera(); });
		keys.add_listener(cmd::activate_object, [this] { activate_object(); });
		keys.add_listener(cmd::show_options, [this] { show_options(); });
	}

	void application::center_camera() {
		auto const size = pixel_size();
		auto const aspect = size.height > 0 ? static_cast<float>(size.width) / static_cast<float>(size.height) : 1.0f;
		orbit_.frame(posed_bounds(), aspect);
		camera_moved_ = true;
	}

	void application::activate_object() {
		// the pointer may have moved since the last frame
		update_aim();
		if (aimed_) apply(*aimed_, gfx_ia::default_interaction);
	}

	bool application::apply(size_t object_index, std::ptrdiff_t action) {
		if (object_index >= model_.objects.size() || object_index >= storage().size()) return false;

		auto const& object = model_.objects[object_index].object;
		auto const& state = storage()[object_index].state;
		if (!state || *state >= object.states.size()) return false;

		// a state with no actions has no edges; during a transition, the
		// state is already the target, so the edge from it turns back
		auto const& machine = object.states[*state].machine;
		auto const edge = machine.find(action);
		if (edge == machine.end()) return false;
		animator_.act(object_index, action);
		return true;
	}

	void application::show_options() {
		if (options_for_) {
			options_for_.reset();
			return;
		}

		// the pointer may have moved since the last frame
		update_aim();
		if (!aimed_ || *aimed_ >= model_.objects.size() || *aimed_ >= storage().size()) return;
		options_for_ = aimed_;

		// the highlight, as it is placed now
		auto const precise = model_.moves(storage());
		std::vector<glm::mat4> const moves(precise.begin(), precise.end());
		auto const nodes = model_.highlighted_nodes(*options_for_, storage()[*options_for_]);
		auto const box = model_.bounds(moves, nodes);
		options_at_ = box.empty() ? camera_.target : (box.min + box.max) * 0.5f;
	}

	void application::frame_camera() {
		auto const size = pixel_size();
		auto const aspect = size.height > 0 ? static_cast<float>(size.width) / static_cast<float>(size.height) : 1.0f;
		orbit_ = pyxel::orbit::framing(posed_bounds(), aspect);
		update_camera();
	}

	void application::update_camera() {
		frame_size_ = pixel_size();
		if (camera_moved_) settings_changed();
		camera_moved_ = false;
		subject_moved_ = false;
		auto const aspect = frame_size_.height > 0
		                        ? static_cast<float>(frame_size_.width) / static_cast<float>(frame_size_.height)
		                        : 1.0f;
		camera_ = orbit_.camera();
		aim_changed_ = true;
		if (scene_) scene_->set_camera(camera_.projection(aspect) * camera_.view(), camera_.eye);
	}

	void application::update_title() {
		auto document_title = model_.title;

		if (options_.model_path) {
			auto const filename = pyxel::as_str(options_.model_path->filename().u8string());
			if (document_title.empty())
				document_title = std::move(filename);
			else
				document_title = std::format("{} [{}]", document_title, filename);
		}

		set_title(document_title.empty() ? title() : std::format("{} - {}", document_title, title()));
	}

	std::filesystem::path application::settings_path() const {
		auto const home = pyxel::app::home_directory();
		if (home.empty()) return {};
		return home / ".dollhouse-inspector";
	}

	namespace {
		std::string key_of(std::filesystem::path const& path) { return pyxel::as_str(path.u8string()); }

		// by the values of pyxel::antialiasing
		constexpr std::array antialiasing_names{"off"sv, "fxaa"sv, "taa"sv};

		// by the values of pyxel::app::output_mode
		constexpr std::array output_names{"sdr"sv, "hdr-linear"sv, "hdr10"sv};

		// "display", or the paper white and the peak, in nits
		constexpr auto display_levels = "display"sv;

		std::optional<pyxel::app::hdr_levels> levels_of(std::optional<std::string_view> text) noexcept {
			if (!text || *text == display_levels) return std::nullopt;
			auto const space = text->find(' ');
			if (space == std::string_view::npos) return std::nullopt;
			auto const number = [](std::string_view word) -> std::optional<float> {
				float result{};
				auto const* const last = word.data() + word.size();
				auto const [end, error] = std::from_chars(word.data(), last, result);
				if (error != std::errc{} || end != last || !std::isfinite(result) || result <= 0.0f)
					return std::nullopt;
				return result;
			};
			auto const paper_white = number(text->substr(0, space));
			auto const peak = number(text->substr(space + 1));
			if (!paper_white || !peak) return std::nullopt;
			return pyxel::app::hdr_levels{.paper_white = *paper_white, .peak = std::max(*peak, *paper_white)};
		}

		// `fallback`, unless `text` is a whole number
		unsigned number_or(std::optional<std::string_view> text, unsigned fallback) noexcept {
			if (!text) return fallback;
			unsigned result{};
			auto const* const last = text->data() + text->size();
			auto const [end, error] = std::from_chars(text->data(), last, result);
			if (error != std::errc{} || end != last) return fallback;
			return result;
		}
	}  // namespace

	void application::load_settings(pyxel::app::settings const& file) {
		if (auto const* options = file.find(options_section)) {
			show_demo_ = options->get("demo") == "true"sv;
			// on, unless the file says otherwise
			vsync_ = options->get("vsync") != "false"sv;
			// off, unless the file names another mode
			antialiasing_ = pyxel::antialiasing::off;
			auto const mode = options->get("antialiasing");
			for (size_t index = 0; index < antialiasing_names.size(); ++index) {
				if (mode == antialiasing_names[index]) antialiasing_ = static_cast<pyxel::antialiasing>(index);
			}
			// clamped by the scene pass and the renderer
			anisotropy_ = number_or(options->get("anisotropy"), 1);
			frames_in_flight_ = number_or(options->get("frames-in-flight"), 2);
			// SDR, unless the file names another mode
			output_ = pyxel::app::output_mode::sdr;
			auto const output = options->get("output");
			for (size_t index = 0; index < output_names.size(); ++index) {
				if (output == output_names[index]) output_ = static_cast<pyxel::app::output_mode>(index);
			}
			levels_ = levels_of(options->get("hdr-levels"));
		}

		read_kept(file);
	}

	void application::read_kept(pyxel::app::settings const& file) {
		kept_.reset();
		auto const* models = file.find(models_section);
		auto const* entry = models && options_.model_path ? models->find(key_of(*options_.model_path)) : nullptr;
		if (!entry) return;

		kept_ = kept_model::read(*entry);
		if (kept_->sun_yaw && kept_->sun_pitch) sun_angles_ = {.yaw = *kept_->sun_yaw, .pitch = *kept_->sun_pitch};
		if (kept_->studio_yaw) studio_yaw_ = *kept_->studio_yaw;
		if (kept_->exposure) exposure_stops_ = *kept_->exposure;
		if (kept_->background) background_stops_ = *kept_->background;
		if (kept_->tone) tone_map_ = *kept_->tone;
	}

	kept_model application::keep() const {
		kept_model result{
		    .written = kept_model::today(),
		    .camera = kept_camera{.origin = orbit_.origin(),
		                          .distance = orbit_.distance(),
		                          .yaw = orbit_.yaw(),
		                          .pitch = orbit_.pitch()},
		    .sun_yaw = sun_angles_.yaw,
		    .sun_pitch = sun_angles_.pitch,
		    .studio_yaw = studio_yaw_,
		    .exposure = exposure_stops_,
		    .background = background_stops_,
		    .tone = tone_map_,
		};

		for (size_t object_index = 0; object_index < model_.objects.size() && object_index < storage().size();
		     ++object_index) {
			auto const& object = model_.objects[object_index].object;
			auto const& storage = animator_.storage()[object_index];
			for (size_t index = 0; index < object.slots.size() && index < storage.slots.size(); ++index) {
				auto const& slot = object.slots[index];
				result.slots.push_back(
				    {.object = object.name, .slot = slot.name, .type = slot.type, .value = storage.slots[index]});
			}
		}
		return result;
	}

	void application::save_settings(pyxel::app::settings& file) const {
		auto& options = file.section(options_section);
		options.set("demo", show_demo_ ? "true"s : "false"s);
		options.set("vsync", vsync_ ? "true"s : "false"s);
		if (auto const index = static_cast<size_t>(antialiasing_); index < antialiasing_names.size())
			options.set("antialiasing", std::string{antialiasing_names[index]});
		options.set("anisotropy", std::to_string(anisotropy_));
		options.set("frames-in-flight", std::to_string(frames_in_flight_));
		if (auto const index = static_cast<size_t>(output_); index < output_names.size())
			options.set("output", std::string{output_names[index]});
		options.set("hdr-levels",
		            levels_ ? std::format("{} {}", levels_->paper_white, levels_->peak) : std::string{display_levels});

		auto& models = file.section(models_section);

		// before the first load, the entry stays as the last run left it
		// (and kept_, read from it, is written back after the load)
		// a model, which another run holds, keeps the entry that run writes
		if (shown_path_ && claim_.status() != pyxel::app::claim_status::unanswered) {
			auto const key = key_of(*shown_path_);
			auto* entry = models.find(key);
			if (!entry) entry = &models.entries.emplace_back(pyxel::app::setting{.key = key});
			entry->value.clear();
			entry->children = keep().lines();
		}

		auto const today = kept_model::today();
		std::erase_if(models.entries, [today](auto const& entry) { return kept_model::expired(entry, today); });
		if (models.entries.empty()) file.erase(models_section);
	}
}  // namespace inspector
