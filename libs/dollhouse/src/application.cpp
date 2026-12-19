// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include "application.hpp"

#include <imgui.h>
#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <format>
#include <iterator>
#include <map>
#include <memory>
#include <numbers>
#include <optional>
#include <plans/root_file.hpp>
#include <plans/sky_box.hpp>
#include <plans/wiring.hpp>
#include <pyxel/app/file_type.hpp>
#include <pyxel/base/str.hpp>
#include <pyxel/dialogs.hpp>
#include <pyxel/io/import.hpp>
#include <pyxel/sdl3/gpu/imgui_stack.hpp>
#include <pyxel/sdl3/gpu/scene_pass.hpp>
#include <pyxel/sky.hpp>
#include <pyxel/version.hpp>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "controls.hpp"
#include "crosshair.hpp"

namespace house {
	using namespace std::literals;

	namespace {
		// the ProgID of the .house files, which an installer may register
		// for all users one day
		constexpr auto house_prog_id = "{0A88FB90-B368-4149-975A-35591F410E16}"sv;
		// the resource ID of house-document.ico in the executable, as
		// add_win32_icon() in libs/dollhouse/CMakeLists.txt numbers it
		constexpr int house_document_icon = 101;

		pyxel::app::file_type house_file_type() {
			return {
			    .prog_id = std::string{house_prog_id},
			    .extension = ".house"s,
			    .description = "Dollhouse project"s,
			    .icon_id = house_document_icon,
			};
		}
	}  // namespace

	std::string_view application::name() const noexcept { return "dollhouse"sv; }

	std::string application::title() const { return "Dollhouse"s; }

	bool application::init(::args::args_view const& args) {
		options_ = parse_options(args, title());

		if (options_.project_path) loader_.open(*options_.project_path);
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
		// as loaded with the settings
		relight();
		return stack;
	}

	void application::setup() {
		log_.note(std::format("{} {}", title(), PYXEL_VERSION_STR));
		bind_controls();
		update_camera();
		if (options_.register_file_type) register_file_type();
		if (options_.unregister_file_type) unregister_file_type();
	}

	void application::register_file_type() {
		using pyxel::app::file_type_status;

		auto const result = pyxel::app::register_file_type(house_file_type());
		switch (result.status) {
			case file_type_status::unsupported:
				log_.warning("[Register] This only works on Windows"s);
				break;
			case file_type_status::machine:
				log_.note("[Register] The .house files are registered already, for all users"s);
				break;
			case file_type_status::user:
				log_.note("[Register] The .house files are registered already, for this user"s);
				break;
			case file_type_status::added:
				log_.note(std::format("[Register] The .house files open with {} now",
				                      pyxel::as_str(result.executable.u8string())));
				break;
			case file_type_status::failed:
				log_.error(std::format("[Register] The .house files could not be registered: {}", result.message));
				break;
		}
	}

	void application::unregister_file_type() {
		using pyxel::app::file_type_removal;

		auto const result = pyxel::app::unregister_file_type(house_file_type());
		switch (result.status) {
			case file_type_removal::unsupported:
				log_.warning("[Unregister] This only works on Windows"s);
				return;
			case file_type_removal::removed:
				log_.note("[Unregister] The .house files are not registered for this user any more"s);
				break;
			case file_type_removal::missing:
				log_.note("[Unregister] The .house files were not registered for this user"s);
				break;
			case file_type_removal::failed:
				log_.error(std::format("[Unregister] The .house files could not be unregistered: {}", result.message));
				break;
		}
		if (result.machine) {
			log_.note("[Unregister] An installer registered them for all users, so they still open with Dollhouse"s);
		}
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

	void application::set_fov_y(float degrees) {
		fov_y_ = std::clamp(degrees, min_fov_y, max_fov_y);
		camera_changed_ = true;
		settings_changed();
	}

	void application::update(pyxel::app::seconds elapsed) {
		if (auto chosen = chosen_->take()) {
			choosing_ = false;
			if (*chosen) open_project(**chosen);
		}

		// a run for the project opened before the one opened now is not
		// worth a line
		if (auto model = loader_.take_loaded(); model) {
			auto const path = std::visit([](auto const& item) { return item.path; }, *model);
			auto const project_cookie = std::visit([](auto const& item) { return item.cookie; }, *model);
			auto diagnostics = std::visit([](auto& item) { return std::move(item.diagnostics); }, *model);

			if (path == options_.project_path) {
				// a run may hand over a better house after its first one,
				// with the same cookie and the same diagnostics: only the
				// first one taken from a run is worth the lines
				auto const first_of_run = project_cookie_ != project_cookie;
				project_cookie_ = project_cookie;

				if (auto* next = std::get_if<loaded>(&*model)) {
					if (first_of_run) wire_lines_.clear();
					// the external models come after the house of their run;
					// until then, the ones of the run before stay
					place_house(*next, framed_project_ == path);
					plan_wires();
					connect_wires();
					// for the sky box, which comes next
					north_ = next->north;
					show_house(framed_project_ != path, first_of_run);
					framed_project_ = path;
					update_title();
					if (first_of_run) log_.note(std::format("[Load] {}", pyxel::as_str(path.u8string())));
				} else {
					auto& error = std::get<loaded::failed>(*model);
					log_.error(std::format("[Load] {}", error.message));
				}

				if (!first_of_run) diagnostics.clear();
				for (auto const& diagnostic : diagnostics) {
					auto const level = diagnostic.level;
					auto const severity = level == plans::severity::error     ? panels::log::severity::error
					                      : level == plans::severity::warning ? panels::log::severity::warning
					                                                          : panels::log::severity::note;
					log_.add(severity, std::format("[Import] {}", diagnostic.message));
				}
			}
		}

		// after the house of its run, so the cookie is known by now
		if (auto sky = loader_.take_sky(); sky) {
			auto const sky_cookie = std::visit([](auto const& item) { return item.cookie; }, *sky);
			if (sky_cookie == project_cookie_) {
				if (auto const* next = std::get_if<loaded_sky>(&*sky)) {
					show_sky(next);
				} else {
					auto const& error = std::get<loaded_sky::failed>(*sky);
					log_.warning(std::format("[Sky] {}", error.message));
					show_sky(nullptr);
				}
			}
		}

		if (auto externals = loader_.take_external(); externals) {
			auto added = false;
			// a model loaded again, after a change to its files alone, may
			// have other objects and slots: the wires to and from its nodes
			// are resolved again
			auto replaced = false;
			for (auto& external : *externals) {
				auto const model_cookie = std::visit([](auto const& item) { return item.cookie; }, external);
				if (model_cookie != project_cookie_) continue;
				if (auto* next = std::get_if<house::external>(&external)) {
					// kept from the run before, and not changed since
					if (auto const it = revisions_.find(next->id);
					    it != revisions_.end() && it->second == next->revision && externals_.contains(next->id))
						continue;
					auto const name = pyxel::as_str(next->path.filename().u8string());
					for (auto const& line : next->log) {
						if (line.level == pyxel::io::log_line::error) {
							log_.error(std::format("[Model] {}: {}", name, line.text));
						} else if (line.level == pyxel::io::log_line::warning) {
							log_.warning(std::format("[Model] {}: {}", name, line.text));
						}
					}
					// uploaded alone, next to the house
					if (scene_) scene_->add_model(scene_id(next->id), next->model);
					if (!externals_.insert_or_assign(next->id, std::move(next->model)).second) replaced = true;
					revisions_.insert_or_assign(next->id, next->revision);
					auto const plan = start_placements(next->id);
					for (auto const& [object, slot] : plan.cycles) {
						auto const& loaded = externals_.at(next->id).objects[object].object;
						log_.warning(
						    std::format("[Wires] {}: the wires run in a cycle through `{}.{}`; its signals go "
						                "on after the startup",
						                name, loaded.name, loaded.slots[slot].name));
					}
					added = true;
				} else {
					// left out, as Placing a model in plans-schema.md has it
					auto const& error = std::get<house::external::failed>(external);
					log_.warning(std::format("[Model] {}: {}", pyxel::as_str(error.path.u8string()), error.message));
				}
			}
			if (added) {
				if (replaced) plan_wires();
				connect_wires();
				show_draws();
			}
		}

		// the transitions, and the signals along the wires, of the models
		// and of the project, on one clock
		std::vector<pyxel::gfx::loaded_model const*> models(placed_.size());
		for (size_t index = 0; index < placed_.size(); ++index) {
			auto const it = externals_.find(placed_[index].model);
			if (it != externals_.end()) models[index] = &it->second;
		}
		if (models.size() == animators_.size() && circuit_.update(models, animators_, wires_, elapsed.count()))
			show_draws();

		if (camera_changed_ || pixel_size() != frame_size_) update_camera();
		update_aim();
	}

	namespace {
		// "[Wires] <file>:<line>:<column>: <message>"
		std::string wire_line(plans::location const& where, std::string_view message) {
			if (where.file.empty()) return std::format("[Wires] {}", message);
			return std::format("[Wires] {}: {}", plans::to_string(where), message);
		}
	}  // namespace

	void application::plan_wires() {
		pending_wires_.clear();
		wires_.clear();

		// the nodes and the openings by their names, unique in the project
		std::map<std::string_view, size_t> named{};
		for (size_t index = 0; index < placed_.size(); ++index) {
			if (!placed_[index].name.empty()) named.try_emplace(placed_[index].name, index);
		}

		for (size_t from = 0; from < placed_.size(); ++from) {
			auto const& wires = placed_[from].wires;
			for (size_t wire = 0; wire < wires.size(); ++wire) {
				auto const& inputs = wires[wire].inputs;
				for (size_t target = 0; target < inputs.size(); ++target) {
					auto const to = named.find(inputs[target].node);
					if (to != named.end()) {
						pending_wires_.push_back({.from = from, .wire = wire, .target = target, .to = to->second});
						continue;
					}
					// a node missing from the project is an error the house
					// was read with; here, it is one with no model placed
					auto const line = wire_line(
					    inputs[target].where,
					    std::format("`{}` places no model, so there is nothing to wire to", inputs[target].node));
					if (wire_lines_.insert(line).second) log_.warning(line);
				}
			}
		}
	}

	void application::connect_wires() {
		auto const loaded = [this](size_t index) -> pyxel::gfx::loaded_model const* {
			auto const it = externals_.find(placed_[index].model);
			return it == externals_.end() ? nullptr : &it->second;
		};

		std::erase_if(pending_wires_, [&](pending_wire const& pending) {
			auto const* source = loaded(pending.from);
			auto const* receiver = loaded(pending.to);
			if (!source || !receiver) return false;

			auto const& node = placed_[pending.from];
			auto const& wire = node.wires[pending.wire];
			auto const& target = wire.inputs[pending.target];
			auto const resolved = plans::resolve_wire(wire, node.name, *source, target, *receiver);
			for (auto const& diagnostic : resolved.diagnostics) {
				auto const line = wire_line(diagnostic.where, diagnostic.message);
				if (wire_lines_.insert(line).second) log_.warning(line);
			}

			for (auto const& link : resolved.links) {
				pyxel::gfx::interactions::placed_wire const connected{
				    .output_placement = pending.from,
				    .output = {.object = link.output_object, .slot = link.output_slot},
				    .input_placement = pending.to,
				    .input = {.object = link.input_object, .slot = link.input_slot},
				};
				wires_.push_back(connected);
				// both sides started already: the output tells the input
				// where it is, as the startup would, on the next tick
				pyxel::gfx::interactions::circuit::send_current(animators_, connected);
			}
			return true;
		});
	}

	void application::update_aim() {
		if (mouse_locked() != aimed_locked_) {
			aimed_locked_ = mouse_locked();
			aim_changed_ = true;
		}
		if (!aim_changed_) return;
		aim_changed_ = false;

		std::optional<pyxel::placed_aim> next{};
		if (aimed_locked_ && frame_size_.width > 0 && frame_size_.height > 0) {
			// the house first, hiding what is behind its walls, then the
			// nodes, as placed_ has them
			std::vector<pyxel::placed_model> models{{.model = &house_}};
			models.reserve(placed_.size() + 1);
			for (size_t index = 0; index < placed_.size(); ++index) {
				auto const& node = placed_[index];
				auto const it = externals_.find(node.model);
				pyxel::placed_model placed{.placement = node.position};
				if (it != externals_.end()) placed.model = &it->second;
				if (index < animators_.size()) placed.storage = animators_[index].storage();
				models.push_back(placed);
			}
			auto const aspect = static_cast<float>(frame_size_.width) / static_cast<float>(frame_size_.height);
			// the crosshair is in the middle of the view
			next = pyxel::aim(models, camera_.ray_through({0.0f, 0.0f}, aspect));
			if (next) {
				if (next->placement == 0) {
					next.reset();
				} else {
					--next->placement;
				}
			}
		}

		auto const same = [](std::optional<pyxel::placed_aim> const& lhs, std::optional<pyxel::placed_aim> const& rhs) {
			if (!lhs || !rhs) return lhs.has_value() == rhs.has_value();
			return lhs->placement == rhs->placement && lhs->object == rhs->object;
		};
		auto const changed = !same(aimed_, next);
		aimed_ = next;
		if (changed) update_highlight();
	}

	void application::update_highlight() {
		if (!scene_) return;

		std::vector<pyxel::draw_item> highlighted{};
		if (aimed_ && aimed_->placement < placed_.size() && aimed_->placement < animators_.size()) {
			auto const& node = placed_[aimed_->placement];
			auto const& storage = animators_[aimed_->placement].storage();
			auto const it = externals_.find(node.model);
			if (it != externals_.end() && aimed_->object < storage.size()) {
				auto const nodes = it->second.highlighted_nodes(aimed_->object, storage[aimed_->object]);
				for (auto const& draw : pyxel::pose(it->second, storage).draws) {
					if (std::ranges::binary_search(nodes, draw.node)) highlighted.push_back(draw);
				}
				pyxel::place_draws(highlighted, node.position, scene_id(node.model));
			}
		}

		// as in the Inspector: the accent of the UI, as the grab of a slider
		// has it, and a line as wide as the UI is scaled
		auto const& style = ImGui::GetStyle();
		auto const accent = style.Colors[ImGuiCol_SliderGrab];
		scene_->set_highlight_style({accent.x, accent.y, accent.z, accent.w}, 2.0f * style.FontScaleDpi);
		scene_->set_highlight(std::move(highlighted));
	}

	void application::activate_object() {
		// the first click, or press, only locks the mouse to the view
		if (!mouse_locked()) {
			lock_mouse(true);
			return;
		}
		// the object outlined in the last frame, as the user saw it
		if (!aimed_ || aimed_->placement >= animators_.size()) return;
		// with no edge for it from the current state, the action changes
		// nothing
		animators_[aimed_->placement].act(aimed_->object, pyxel::gfx::interactions::default_interaction);
	}

	namespace {
		// Where a panel floats over the house the first time it is shown:
		// along the left edge, under the menu, one panel under the other,
		// or along the bottom. Later, it is where it was left.
		void place_first_time(float top, float height, bool bottom = false) {
			auto const* viewport = ImGui::GetMainViewport();
			auto const margin = ImGui::GetFontSize();
			if (bottom) {
				ImGui::SetNextWindowPos(
				    {viewport->WorkPos.x + margin, viewport->WorkPos.y + viewport->WorkSize.y - margin},
				    ImGuiCond_FirstUseEver, {0.0f, 1.0f});
				ImGui::SetNextWindowSize({viewport->WorkSize.x - 2.0f * margin, height}, ImGuiCond_FirstUseEver);
				return;
			}
			ImGui::SetNextWindowPos({viewport->WorkPos.x + margin, viewport->WorkPos.y + margin + top},
			                        ImGuiCond_FirstUseEver);
			ImGui::SetNextWindowSize({28.0f * margin, height}, ImGuiCond_FirstUseEver);
		}
	}  // namespace

	void application::draw_ui() {
		// first, on the background: over the house, under the windows
		if (mouse_locked()) draw_crosshair();
		// the panels float over the house, but may still be docked
		ImGui::DockSpaceOverViewport(0, nullptr, ImGuiDockNodeFlags_PassthruCentralNode);
		draw_menu();
		draw_panels();
	}

	void application::draw_panels() {
		auto const line = ImGui::GetFrameHeightWithSpacing();
		auto const camera_height = 9.0f * line;
		auto const perf_height = 12.0f * line;
		auto const sky_height = 5.0f * line;
		auto const gap = ImGui::GetFontSize();

		auto const before = std::array{show_camera_, show_perf_, show_sky_, show_log_};
		if (show_camera_) {
			place_first_time(0.0f, camera_height);
			camera_panel_.draw(*this, show_camera_);
		}
		if (show_perf_) {
			place_first_time(camera_height + gap, perf_height);
			perf_panel_.draw(*this, show_perf_);
		}
		if (show_sky_) {
			place_first_time(camera_height + perf_height + 2.0f * gap, sky_height);
			sky_panel_.draw(*this, show_sky_);
		}
		if (show_log_) {
			place_first_time(0.0f, 8.0f * line, true);
			log_.draw(show_log_);
		}
		// closed with its own button
		if (before != std::array{show_camera_, show_perf_, show_sky_, show_log_}) settings_changed();
	}

	void application::shutdown() {
		// stops the watcher first, as it wakes the loader up
		loader_.shutdown();
	}

	void application::report_error(std::string_view message) { pyxel::dialogs::report_issue(title(), message); }

	void application::draw_menu() {
		if (!ImGui::BeginMainMenuBar()) return;

		if (ImGui::BeginMenu("File")) {
			if (ImGui::MenuItem("Open...", "Ctrl+O", false, !choosing_)) choose_project();
			if (ImGui::MenuItem("Reload", "F5", false, options_.project_path.has_value())) loader_.reload();
			ImGui::Separator();
			if (ImGui::MenuItem("Exit")) quit();
			ImGui::EndMenu();
		}
		if (ImGui::BeginMenu("View")) {
			// nothing is read from the project yet: no cameras to go through
			// and no house to enter
			constexpr auto has_cameras = false;
			constexpr auto has_house = false;
			ImGui::MenuItem("Next camera", nullptr, false, has_cameras);
			ImGui::MenuItem("Previous camera", nullptr, false, has_cameras);
			ImGui::Separator();
			ImGui::MenuItem("Enter the house", nullptr, false, has_house);
			ImGui::Separator();
			auto changed = ImGui::MenuItem(panels::camera::title, nullptr, &show_camera_);
			changed |= ImGui::MenuItem(panels::gpu_perf::title, nullptr, &show_perf_);
			changed |= ImGui::MenuItem(panels::sky::title, nullptr, &show_sky_);
			changed |= ImGui::MenuItem(panels::log::title, nullptr, &show_log_);
			if (changed) settings_changed();
			ImGui::EndMenu();
		}
		ImGui::EndMainMenuBar();
	}

	void application::choose_project() {
		if (choosing_) return;
		choosing_ = true;
		// the dialog needs the pointer
		lock_mouse(false);

		pyxel::app::open_file_options options{
		    .filters = {{.name = "Dollhouse projects"s, .pattern = "house;yaml;yml;json"s},
		                {.name = "All files"s, .pattern = "*"s}},
		};
		// next to the project opened now
		if (options_.project_path) options.location = *options_.project_path;
		// the slot, not the application, as the answer may come after it
		// is gone
		open_file(options,
		          [chosen = chosen_](std::optional<std::filesystem::path> path) { chosen->post(std::move(path)); });
	}

	void application::open_project(std::filesystem::path const& chosen) {
		auto root = plans::root_file(chosen);
		if (!root) {
			log_.error(std::format("[Load] {}: {}", pyxel::as_str(chosen.u8string()), root.error()));
			return;
		}

		if (options_.project_path != *root) {
			// the project shown keeps its camera, as it is now, before
			// another one takes its place
			write_settings();
			options_.project_path = std::move(*root);
			loader_.open(*options_.project_path);
			return;
		}
		loader_.reload();
	}

	void application::bind_controls() {
		auto& keys = input();
		add_menu_mappings(keys);

		add_camera_mappings(keys);

		keys.add_listener(cmd::open_project, [this] { choose_project(); });
		keys.add_listener(cmd::reload, [this] {
			if (options_.project_path) loader_.reload();
		});
		keys.add_listener(cmd::activate_object, [this] { activate_object(); });
		keys.add_listener(cmd::unlock_mouse, [this] { lock_mouse(false); });

		// the locked mouse turns the view by the field of view, as it moves
		// by the height of the window
		auto const turn = [this](pyxel::input::axis_value value) {
			auto const height = static_cast<float>(window_size().height);
			auto const per_unit = height > 0.0f ? static_cast<float>(flight_.fov_y().count()) / height : 0.0f;
			camera_changed_ = true;
			return value.held * speeds_.turn_per_second + value.moved * per_unit;
		};
		keys.add_listener(cmd::turn_clockwise, [this, turn](auto value) { flight_.turn(turn(value), 0.0f); });
		keys.add_listener(cmd::turn_counter_clockwise, [this, turn](auto value) { flight_.turn(-turn(value), 0.0f); });
		keys.add_listener(cmd::turn_up, [this, turn](auto value) { flight_.turn(0.0f, turn(value)); });
		keys.add_listener(cmd::turn_down, [this, turn](auto value) { flight_.turn(0.0f, -turn(value)); });

		// zooming flies along the view, as the camera has no origin
		auto const zoom = [this](pyxel::input::axis_value value) {
			camera_changed_ = true;
			return value.held * speeds_.zoom_per_second + value.moved * speeds_.zoom_per_notch;
		};
		keys.add_listener(cmd::zoom_in, [this, zoom](auto value) { flight_.truck(0.0f, 0.0f, zoom(value)); });
		keys.add_listener(cmd::zoom_out, [this, zoom](auto value) { flight_.truck(0.0f, 0.0f, -zoom(value)); });

		auto const truck = [this](pyxel::input::axis_value value) {
			camera_changed_ = true;
			return value.held * speeds_.truck_per_second;
		};
		// as in the games: forward and back along the view, strafing left
		// and right
		keys.add_listener(cmd::truck_forward, [this, truck](auto value) { flight_.truck(0.0f, 0.0f, truck(value)); });
		keys.add_listener(cmd::truck_back, [this, truck](auto value) { flight_.truck(0.0f, 0.0f, -truck(value)); });
		keys.add_listener(cmd::truck_left, [this, truck](auto value) { flight_.truck(-truck(value), 0.0f); });
		keys.add_listener(cmd::truck_right, [this, truck](auto value) { flight_.truck(truck(value), 0.0f); });
	}

	void application::update_camera() {
		frame_size_ = pixel_size();
		// kept for the next run of the project
		if (camera_changed_) settings_changed();
		camera_changed_ = false;
		auto const aspect = frame_size_.height > 0
		                        ? static_cast<float>(frame_size_.width) / static_cast<float>(frame_size_.height)
		                        : 1.0f;
		flight_.set_fov_y(pyxel::math::radians{static_cast<double>(fov_y_) * std::numbers::pi / 180.0});
		camera_ = flight_.camera();
		if (scene_) scene_->set_camera(camera_.projection(aspect) * camera_.view(), camera_.eye);
		// the crosshair is on something else now
		aim_changed_ = true;
	}

	void application::frame_house() {
		auto const size = pixel_size();
		auto const aspect = size.height > 0 ? static_cast<float>(size.width) / static_cast<float>(size.height) : 1.0f;
		flight_ = pyxel::free_flight::framing(house_.bounds(), aspect, flight_.fov_y(), default_camera_side);
		camera_changed_ = true;
	}

	void application::show_sky(loaded_sky const* sky) {
		if (!scene_) return;
		std::optional<plans::sky> box{};
		std::shared_ptr<pyxel::built_sky const> map{};
		if (sky && sky->sky) {
			box = sky->box;
			map = sky->sky;
		}

		// the texels are copied, so the map does not have to outlive it;
		// the loader hands the same map over again, while its pictures stay
		// as they are
		if (map != sky_map_) scene_->set_sky(map ? pyxel::read_sky_map(map->bytes) : std::nullopt);
		sky_box_ = std::move(box);
		sky_map_ = std::move(map);
		relight();
	}

	void application::aim_sun(plans::compass_aim const& aim) {
		sun_aim_ = aim;
		relight();
		settings_changed();
	}

	void application::set_sky_yaw(plans::angle yaw) {
		sky_yaw_ = yaw;
		relight();
		settings_changed();
	}

	void application::reset_sky() {
		sun_aim_ = default_sun;
		sky_yaw_ = plans::default_seam;
		relight();
		settings_changed();
	}

	void application::set_exposure(float stops) {
		exposure_stops_ = stops;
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

	plans::compass_aim application::camera_aim() const noexcept { return plans::compass_of(flight_.forward(), north_); }

	void application::aim_camera(plans::compass_aim const& aim) {
		auto const forward = plans::direction_of(aim, north_);
		flight_.look(flight_.position(), std::atan2(-forward.x, -forward.z),
		             std::asin(std::clamp(forward.y, -1.0f, 1.0f)));
		camera_changed_ = true;
	}

	void application::reset_camera() {
		exposure_stops_ = default_exposure_stops;
		background_stops_ = 0.0f;
		tone_map_ = pyxel::tone_map::neutral;
		relight();
		settings_changed();

		if (has_house()) frame_house();
	}

	void application::relight() {
		if (!scene_) return;
		auto light = [this] {
			if (sky_box_ && sky_map_) {
				// the sun of the panel, wherever the project, or the picture,
				// put it
				auto box = *sky_box_;
				box.sun.yaw = sun_aim_.yaw;
				box.sun.pitch = sun_aim_.pitch;
				return plans::light_of(box, north_, *sky_map_, sky_yaw_);
			}
			auto sun = sun_;
			sun.towards = plans::direction_of(sun_aim_, north_);
			return pyxel::lighting_of(sun);
		}();
		light.exposure *= std::exp2(exposure_stops_);
		light.background_stops += background_stops_;
		light.tone = tone_map_;
		scene_->set_lighting(light);
	}

	void application::update_title() {
		auto document_title = house_.title;

		if (options_.project_path) {
			auto const filename = pyxel::as_str(options_.project_path->filename().u8string());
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
		return home / ".dollhouse";
	}

	namespace {
		constexpr auto options_section = "options"sv;
		// the panels shown, each `true` or `false`
		constexpr auto panels_section = "panels"sv;
		constexpr auto camera_key = "camera"sv;
		constexpr auto perf_key = "gpu-perf"sv;
		constexpr auto log_key = "log"sv;
		constexpr auto sky_key = "sky"sv;

		// the Sky panel: `sun` is the yaw and the pitch, `sky` the yaw of
		// the seam, in degrees by the compass
		constexpr auto sky_section = "sky"sv;
		// the Camera panel: the `exposure` and the `background` in stops,
		// and the `tone-map`
		constexpr auto camera_section = "camera"sv;

		// by the values of pyxel::tone_map
		constexpr std::array tone_map_names{"none"sv, "neutral"sv, "aces"sv, "reinhard"sv};

		// Under the path of each project shown, where its camera was:
		//
		//     [projects]
		//     E:\moi107\moi107.house
		//         camera = <position x y z> <yaw> <pitch>
		//
		// in meters and radians, as pyxel::free_flight::look() takes them.
		constexpr auto projects_section = "projects"sv;

		// by the values of pyxel::antialiasing
		constexpr std::array antialiasing_names{"off"sv, "fxaa"sv, "taa"sv};

		// by the values of pyxel::app::output_mode
		constexpr std::array output_names{"sdr"sv, "hdr-linear"sv, "hdr10"sv};

		// "display", or the paper white and the peak, in nits
		constexpr auto display_levels = "display"sv;

		// a finite number; empty for anything else
		std::optional<float> float_of(std::string_view text) noexcept {
			float result{};
			auto const* const last = text.data() + text.size();
			auto const [end, error] = std::from_chars(text.data(), last, result);
			if (error != std::errc{} || end != last || !std::isfinite(result)) return std::nullopt;
			return result;
		}

		std::optional<pyxel::app::hdr_levels> levels_of(std::optional<std::string_view> text) noexcept {
			if (!text || *text == display_levels) return std::nullopt;
			auto const space = text->find(' ');
			if (space == std::string_view::npos) return std::nullopt;
			auto const paper_white = float_of(text->substr(0, space));
			auto const peak = float_of(text->substr(space + 1));
			if (!paper_white || !peak || *paper_white <= 0.0f || *peak <= 0.0f) return std::nullopt;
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

		std::string flag(bool on) { return on ? "true"s : "false"s; }

		// from 0 to 360
		plans::angle compass_angle(float degrees) noexcept {
			auto value = std::fmod(static_cast<double>(degrees), 360.0);
			if (value < 0.0) value += 360.0;
			return plans::as_deg(value);
		}
	}  // namespace

	namespace {
		struct camera_view {
			glm::vec3 position{};
			float yaw{};
			float pitch{};
		};

		// where the camera of the project was in the last run
		std::optional<camera_view> kept_camera(pyxel::app::settings const& file, std::filesystem::path const& project) {
			auto const* projects = file.find(projects_section);
			auto const* entry = projects ? projects->find(pyxel::as_str(project.u8string())) : nullptr;
			auto const line = entry ? entry->get("camera"sv) : std::nullopt;
			if (!line) return std::nullopt;

			auto const words = pyxel::app::split_words(*line);
			if (words.size() != 5) return std::nullopt;
			std::array<float, 5> numbers{};
			for (size_t index = 0; index < numbers.size(); ++index) {
				auto const number = float_of(words[index]);
				if (!number) return std::nullopt;
				numbers[index] = *number;
			}
			return camera_view{
			    .position = {numbers[0], numbers[1], numbers[2]}, .yaw = numbers[3], .pitch = numbers[4]};
		}
	}  // namespace

	void application::show_draws() {
		if (!scene_) return;
		auto [draws, lights, area_lights] = pyxel::pose(house_);
		// the light sources of the external models light the whole house
		for (size_t index = 0; index < placed_.size(); ++index) {
			auto const& node = placed_[index];
			auto const it = externals_.find(node.model);
			if (it == externals_.end()) continue;
			auto const storage = index < animators_.size()
			                         ? std::span<pyxel::gfx::interactions::storage const>{animators_[index].storage()}
			                         : std::span<pyxel::gfx::interactions::storage const>{};
			auto posed = pyxel::pose(it->second, storage);
			pyxel::place_draws(posed.draws, node.position, scene_id(node.model));
			std::ranges::move(posed.draws, std::back_inserter(draws));
			std::ranges::move(pyxel::place_lights(std::move(posed.lights), node.position), std::back_inserter(lights));
			std::ranges::move(pyxel::place_lights(std::move(posed.area_lights), node.position),
			                  std::back_inserter(area_lights));
		}
		scene_->set_draws(std::move(draws));
		scene_->set_lights(lights);
		scene_->set_area_lights(area_lights);
		// the outline moves with the meshes, and what the crosshair is on may
		// have moved away
		update_highlight();
		aim_changed_ = true;
	}

	void application::place_house(loaded& next, bool keep) {
		auto old_externals = std::exchange(externals_, {});
		auto old_revisions = std::exchange(revisions_, {});
		auto const old_paths = std::exchange(model_paths_, std::move(next.models));
		auto const old_placed = std::exchange(placed_, std::move(next.openings_room.nodes));
		auto old_animators = std::exchange(animators_, {});

		house_ = std::move(next.house);
		for (auto& room : next.rooms) {
			std::ranges::move(room.nodes, std::back_inserter(placed_));
		}

		// the nodes of a model by their names, and the unnamed ones by
		// their order among the nodes of the same model
		struct node_key {
			std::string_view name{};
			size_t nth{};
			std::filesystem::path model{};

			bool operator==(node_key const&) const = default;
		};
		auto const keys_of = [](std::vector<loaded::flatten_node> const& nodes,
		                        std::vector<std::filesystem::path> const& paths) {
			std::vector<node_key> keys{};
			keys.reserve(nodes.size());
			std::map<std::filesystem::path, size_t> unnamed{};
			for (auto const& node : nodes) {
				auto model = node.model < paths.size() ? paths[node.model] : std::filesystem::path{};
				auto const nth = node.name.empty() ? ++unnamed[model] : 0;
				keys.push_back({.name = node.name, .nth = nth, .model = std::move(model)});
			}
			return keys;
		};

		if (keep) {
			for (size_t id = 0; id < model_paths_.size(); ++id) {
				auto const old = std::ranges::find(old_paths, model_paths_[id]);
				if (old == old_paths.end()) continue;
				auto const old_id = static_cast<size_t>(std::distance(old_paths.begin(), old));
				auto const it = old_externals.find(old_id);
				if (it == old_externals.end()) continue;
				externals_.insert_or_assign(id, std::move(it->second));
				if (auto const revision = old_revisions.find(old_id); revision != old_revisions.end())
					revisions_.insert_or_assign(id, revision->second);
			}
		}

		// every node starts over, but the ones kept; the ones with a model
		// loaded already at once, the others once their model comes
		animators_.assign(placed_.size(), {});
		std::vector<bool> kept(placed_.size(), false);
		if (keep && old_animators.size() == old_placed.size()) {
			auto const old_keys = keys_of(old_placed, old_paths);
			auto const keys = keys_of(placed_, model_paths_);
			for (size_t index = 0; index < placed_.size(); ++index) {
				if (!externals_.contains(placed_[index].model)) continue;
				auto const old = std::ranges::find(old_keys, keys[index]);
				if (old == old_keys.end()) continue;
				auto const old_index = static_cast<size_t>(std::distance(old_keys.begin(), old));
				// a node with no model loaded yet has no state to keep
				if (!old_externals.contains(old_placed[old_index].model)) continue;
				animators_[index] = std::move(old_animators[old_index]);
				kept[index] = true;
			}
		}
		for (auto const& [id, _] : externals_)
			start_placements(id, kept);
	}

	pyxel::gfx::interactions::burst_plan application::start_placements(size_t model, std::vector<bool> const& kept) {
		auto const it = externals_.find(model);
		if (it == externals_.end()) return {};

		// no wires between the placements yet, and nothing kept from the
		// last run: every node of the model starts the same
		pyxel::gfx::interactions::animator started{};
		started.reset(it->second);
		auto plan = started.start(it->second);
		for (size_t index = 0; index < placed_.size() && index < animators_.size(); ++index) {
			if (index < kept.size() && kept[index]) continue;
			if (placed_[index].model == model) animators_[index] = started;
		}
		return plan;
	}

	void application::show_house(bool frame, bool alone) {
		if (!scene_) return;
		if (alone) {
			scene_->set_model(house_);
			// none, after a new run, which drops them
			for (auto const& [id, model] : externals_)
				scene_->add_model(scene_id(id), model);
		} else {
			scene_->add_model(house_scene_id, house_);
		}
		show_draws();

		camera_changed_ = true;
		if (frame && options_.project_path) {
			if (auto const view = kept_camera(current_settings(), *options_.project_path)) {
				flight_.look(view->position, view->yaw, view->pitch);
				frame = false;
			}
		}
		if (!frame) {
			// the camera stays where it is, with the planes around the house
			flight_.set_subject(house_.bounds());
			return;
		}
		frame_house();
	}

	void application::load_settings(pyxel::app::settings const& file) {
		if (auto const* options = file.find(options_section)) {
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
			auto const fov_y = options->get("fovy");
			fov_y_ = std::clamp(fov_y ? float_of(*fov_y).value_or(default_fov_y) : default_fov_y, min_fov_y, max_fov_y);
		}

		// the defaults of the Resets, unless the file says otherwise
		sun_aim_ = default_sun;
		sky_yaw_ = plans::default_seam;
		if (auto const* sky = file.find(sky_section)) {
			if (auto const sun = sky->get("sun")) {
				auto const space = sun->find(' ');
				auto const yaw = space == std::string_view::npos ? std::nullopt : float_of(sun->substr(0, space));
				auto const pitch = space == std::string_view::npos ? std::nullopt : float_of(sun->substr(space + 1));
				if (yaw && pitch)
					sun_aim_ = {.yaw = compass_angle(*yaw), .pitch = plans::as_deg(std::clamp(*pitch, -90.0f, 90.0f))};
			}
			if (auto const yaw = sky->get("sky")) {
				if (auto const value = float_of(*yaw)) sky_yaw_ = compass_angle(*value);
			}
		}

		exposure_stops_ = default_exposure_stops;
		background_stops_ = 0.0f;
		tone_map_ = pyxel::tone_map::neutral;
		if (auto const* camera = file.find(camera_section)) {
			auto const stops = [&](std::string_view key, float fallback) {
				auto const text = camera->get(key);
				return std::clamp(text ? float_of(*text).value_or(fallback) : fallback, -max_stops, max_stops);
			};
			exposure_stops_ = stops("exposure"sv, default_exposure_stops);
			background_stops_ = stops("background"sv, 0.0f);
			auto const tone = camera->get("tone-map");
			for (size_t index = 0; index < tone_map_names.size(); ++index) {
				if (tone == tone_map_names[index]) tone_map_ = static_cast<pyxel::tone_map>(index);
			}
		}

		// shown, unless the file says otherwise
		if (auto const* shown = file.find(panels_section)) {
			show_camera_ = shown->get(camera_key) != "false"sv;
			show_perf_ = shown->get(perf_key) != "false"sv;
			show_log_ = shown->get(log_key) != "false"sv;
			show_sky_ = shown->get(sky_key) != "false"sv;
		}
	}

	void application::save_settings(pyxel::app::settings& file) const {
		auto& options = file.section(options_section);
		options.set("vsync", flag(vsync_));
		if (auto const index = static_cast<size_t>(antialiasing_); index < antialiasing_names.size())
			options.set("antialiasing", std::string{antialiasing_names[index]});
		options.set("anisotropy", std::to_string(anisotropy_));
		options.set("frames-in-flight", std::to_string(frames_in_flight_));
		if (auto const index = static_cast<size_t>(output_); index < output_names.size())
			options.set("output", std::string{output_names[index]});
		options.set("hdr-levels",
		            levels_ ? std::format("{} {}", levels_->paper_white, levels_->peak) : std::string{display_levels});
		options.set("fovy", std::format("{}", fov_y_));

		auto& shown = file.section(panels_section);
		shown.set(camera_key, flag(show_camera_));
		shown.set(perf_key, flag(show_perf_));
		shown.set(log_key, flag(show_log_));
		shown.set(sky_key, flag(show_sky_));

		auto& sky = file.section(sky_section);
		sky.set("sun", std::format("{} {}", sun_aim_.yaw.count(), sun_aim_.pitch.count()));
		sky.set("sky", std::format("{}", sky_yaw_.count()));

		auto& camera = file.section(camera_section);
		camera.set("exposure", std::format("{}", exposure_stops_));
		camera.set("background", std::format("{}", background_stops_));
		if (auto const index = static_cast<size_t>(tone_map_); index < tone_map_names.size())
			camera.set("tone-map", std::string{tone_map_names[index]});

		// before the first house, the entries stay as the last run left them
		if (framed_project_) {
			auto& projects = file.section(projects_section);
			auto const key = pyxel::as_str(framed_project_->u8string());
			auto* entry = projects.find(key);
			if (!entry) entry = &projects.entries.emplace_back(pyxel::app::setting{.key = key});
			auto const& eye = flight_.position();
			entry->set("camera"sv, std::format("{} {} {} {} {}", eye.x, eye.y, eye.z, flight_.yaw(), flight_.pitch()));
		}
	}
}  // namespace house
