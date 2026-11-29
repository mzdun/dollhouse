// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include "application.hpp"

#include <imgui.h>
#include <cmath>
#include <format>
#include <memory>
#include <pyxel/base/str.hpp>
#include <pyxel/dialogs.hpp>
#include <pyxel/scene.hpp>
#include <pyxel/sdl3/gpu/imgui_stack.hpp>
#include <pyxel/sdl3/gpu/scene_pass.hpp>
#include <pyxel/version.hpp>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace inspector {
	using namespace std::literals;

	std::string_view application::name() const noexcept { return "inspector"sv; }

	std::string application::title() const { return "Inspector"s; }

	bool application::init(::args::args_view const& args) {
		options_ = parse_options(args, title());

		// TODO: check other runs for the model path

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
		return stack;
	}

	void application::setup() {
		log_.header = std::format("{} {}", title(), PYXEL_VERSION_STR);
		aim_sun(sun_angles_);
		bind_controls();
		frame_camera();
	}

	void application::update(pyxel::app::seconds) {
		if (auto result = loader_.take()) apply(std::move(*result));
		// the listeners of the axis commands ran before this
		if (camera_moved_ || pixel_size() != frame_size_) update_camera();
	}

	void application::draw_ui() {
		ImGui::DockSpaceOverViewport(0, nullptr, ImGuiDockNodeFlags_PassthruCentralNode);
		draw_menu();
		log_.draw(*this);
		sun_panel_.draw(*this);
		controls_panel_.draw(*this);
		if (show_demo_) ImGui::ShowDemoWindow(&show_demo_);
	}

	void application::shutdown() {
		// stops the watcher first, as it wakes the loader up
		loader_.shutdown();
	}

	namespace {
		namespace gfx_ia = pyxel::gfx::interactions;

		// the value of the slot of the name, if it has the type T
		template <typename T>
		T slot_of(gfx_ia::loaded_object const& object, gfx_ia::storage const& storage, std::string_view name, T def) {
			for (size_t index = 0; index < object.slots.size() && index < storage.slots.size(); ++index) {
				if (object.slots[index].name != name) continue;
				if (auto const* value = std::get_if<T>(&storage.slots[index])) return *value;
				break;
			}
			return def;
		}

		// the update expression of a light source, `enabled ? intensity : 0`
		double light_intensity(gfx_ia::loaded_object const& object, gfx_ia::storage const& storage) {
			if (!slot_of(object, storage, "enabled"sv, true)) return 0.0;
			return slot_of(object, storage, "intensity"sv, gfx_ia::factor_t{1.0}).value;
		}
	}  // namespace

	void application::next_slot_value(size_t object_index, size_t slot_index, gfx_ia::slot_value const& next) {
		if (object_index >= model_.objects.size() || object_index >= storage_.size()) return;
		auto const& loaded = model_.objects[object_index];
		auto& storage = storage_[object_index];
		if (loaded.object.kind != gfx_ia::object_kind::light || slot_index >= storage.slots.size()) return;

		auto& slot = storage.slots[slot_index];
		if (slot == next || slot.index() != next.index()) return;
		slot = next;

		// TODO: a transition from the old intensity, once there is timing
		storage.light = light_intensity(loaded.object, storage);
		if (!loaded.glowing.empty()) redraw();
	}

	void application::redraw() {
		if (!scene_) return;

		// one per object; glow_factors() skips the geometry-based ones
		std::vector<double> light_factors(model_.objects.size(), 1.0);
		for (size_t index = 0; index < light_factors.size() && index < storage_.size(); ++index)
			light_factors[index] = storage_[index].light.value_or(1.0);

		auto const glows = model_.glow_factors(light_factors);
		// TODO: the moves of the active objects, once they have states
		scene_->set_draws(pyxel::draw_list(model_, {}, glows));
	}

	void application::aim_sun(inspector::sun_angles const& angles) {
		sun_angles_ = angles;
		sun_.towards = pyxel::sun::direction(pyxel::math::degrees{static_cast<double>(angles.yaw)},
		                                     pyxel::math::degrees{static_cast<double>(angles.pitch)});
		relight();
	}

	void application::set_exposure(float stops) {
		exposure_stops_ = stops;
		relight();
	}

	void application::set_tone_map(pyxel::tone_map tone) {
		tone_map_ = tone;
		relight();
	}

	void application::relight() {
		if (!scene_) return;
		auto light = pyxel::lighting_of(sun_, std::exp2(exposure_stops_));
		light.tone = tone_map_;
		scene_->set_lighting(light);
	}

	void application::report_error(std::string_view message) { pyxel::dialogs::report_issue(title(), message); }

	void application::draw_menu() {
		if (!ImGui::BeginMainMenuBar()) return;

		if (ImGui::BeginMenu("File")) {
			if (ImGui::MenuItem("Reload", "F5", false, options_.model_path.has_value())) loader_.reload();
			ImGui::Separator();
			if (ImGui::MenuItem("Exit")) quit();
			ImGui::EndMenu();
		}
		if (ImGui::BeginMenu("View")) {
			if (ImGui::MenuItem("Center camera", "C")) center_camera();
			ImGui::Separator();
			ImGui::MenuItem("ImGui demo", nullptr, &show_demo_);
			ImGui::EndMenu();
		}
		ImGui::EndMainMenuBar();
	}

	void application::apply(load_result result) {
		if (auto* next = std::get_if<loaded>(&result)) {
			model_ = std::move(next->model);
			notes_ = std::move(next->notes);

			// every reload starts the objects over, from their defaults
			storage_.clear();
			storage_.reserve(model_.objects.size());
			for (auto const& object : model_.objects)
				storage_.push_back(object.object.storage);

			error_.clear();
			update_title();
			if (scene_) {
				scene_->set_model(model_);
				redraw();
			}
			if (next->resets != resets_applied_) {
				resets_applied_ = next->resets;
				// TODO: reset the states of the active objects, once there are some
				frame_camera();
			} else {
				// the camera stays where the user left it
				orbit_.set_subject(model_.bounds());
				camera_moved_ = true;
			}
			return;
		}

		// a failed load keeps the previous model
		error_ = std::move(std::get<failed>(result).message);
	}

	void application::bind_controls() {
		auto& keys = input();
		add_menu_mappings(keys);
		add_camera_mappings(keys);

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
	}

	void application::center_camera() {
		auto const size = pixel_size();
		auto const aspect = size.height > 0 ? static_cast<float>(size.width) / static_cast<float>(size.height) : 1.0f;
		orbit_.frame(model_.bounds(), aspect);
		camera_moved_ = true;
	}

	void application::frame_camera() {
		auto const size = pixel_size();
		auto const aspect = size.height > 0 ? static_cast<float>(size.width) / static_cast<float>(size.height) : 1.0f;
		orbit_ = pyxel::orbit::framing(model_.bounds(), aspect);
		update_camera();
	}

	void application::update_camera() {
		frame_size_ = pixel_size();
		camera_moved_ = false;
		auto const aspect = frame_size_.height > 0
		                        ? static_cast<float>(frame_size_.width) / static_cast<float>(frame_size_.height)
		                        : 1.0f;
		camera_ = orbit_.camera();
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
}  // namespace inspector
