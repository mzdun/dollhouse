// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include "application.hpp"

#include <imgui.h>
#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <format>
#include <memory>
#include <numbers>
#include <optional>
#include <plans/root_file.hpp>
#include <pyxel/app/file_type.hpp>
#include <pyxel/base/str.hpp>
#include <pyxel/dialogs.hpp>
#include <pyxel/sdl3/gpu/imgui_stack.hpp>
#include <pyxel/sdl3/gpu/scene_pass.hpp>
#include <pyxel/version.hpp>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

#include "controls.hpp"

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

		if (options_.project_path) {
			loader_.open(*options_.project_path);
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
		scene_->set_lighting(pyxel::lighting_of(sun_));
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

	void application::update(pyxel::app::seconds) {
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
				project_cookie_ = project_cookie;

				if (auto* next = std::get_if<loaded>(&*model)) {
					house_ = std::move(next->house);
					show_house(framed_project_ != path);
					framed_project_ = path;
					update_title();
					log_.note(std::format("[Load] {}", pyxel::as_str(path.u8string())));
				} else {
					auto& error = std::get<loaded::failed>(*model);
					log_.error(std::format("[Load] {}", error.message));
				}

				for (auto const& diagnostic : diagnostics) {
					auto const level = diagnostic.level;
					auto const severity = level == plans::severity::error     ? panels::log::severity::error
					                      : level == plans::severity::warning ? panels::log::severity::warning
					                                                          : panels::log::severity::note;
					log_.add(severity, std::format("[Import] {}", diagnostic.message));
				}
			}
		}

		if (auto externals = loader_.take_external(); externals) {
			for (auto& external : *externals) {
				auto const project_cookie = std::visit([](auto const& item) { return item.cookie; }, external);
				if (project_cookie != project_cookie_) continue;
				// TODO: sift through the external models, add error logs, add placements
			}
		}

		if (camera_changed_ || pixel_size() != frame_size_) update_camera();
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
		// the panels float over the house, but may still be docked
		ImGui::DockSpaceOverViewport(0, nullptr, ImGuiDockNodeFlags_PassthruCentralNode);
		draw_menu();
		draw_panels();
	}

	void application::draw_panels() {
		auto const line = ImGui::GetFrameHeightWithSpacing();
		auto const camera_height = 3.0f * line;
		auto const perf_height = 12.0f * line;
		auto const gap = ImGui::GetFontSize();

		auto const before = std::array{show_camera_, show_perf_, show_log_};
		if (show_camera_) {
			place_first_time(0.0f, camera_height);
			camera_panel_.draw(*this, show_camera_);
		}
		if (show_perf_) {
			place_first_time(camera_height + gap, perf_height);
			perf_panel_.draw(*this, show_perf_);
		}
		if (show_log_) {
			place_first_time(0.0f, 8.0f * line, true);
			log_.draw(show_log_);
		}
		// closed with its own button
		if (before != std::array{show_camera_, show_perf_, show_log_}) settings_changed();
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
			options_.project_path = std::move(*root);
			loader_.open(*options_.project_path);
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
		keys.add_listener(cmd::lock_mouse, [this] { lock_mouse(true); });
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
		keys.add_listener(cmd::truck_up, [this, truck](auto value) { flight_.truck(0.0f, truck(value)); });
		keys.add_listener(cmd::truck_down, [this, truck](auto value) { flight_.truck(0.0f, -truck(value)); });
		keys.add_listener(cmd::truck_left, [this, truck](auto value) { flight_.truck(-truck(value), 0.0f); });
		keys.add_listener(cmd::truck_right, [this, truck](auto value) { flight_.truck(truck(value), 0.0f); });
	}

	void application::update_camera() {
		frame_size_ = pixel_size();
		camera_changed_ = false;
		auto const aspect = frame_size_.height > 0
		                        ? static_cast<float>(frame_size_.width) / static_cast<float>(frame_size_.height)
		                        : 1.0f;
		flight_.set_fov_y(pyxel::math::radians{static_cast<double>(fov_y_) * std::numbers::pi / 180.0});
		camera_ = flight_.camera();
		if (scene_) scene_->set_camera(camera_.projection(aspect) * camera_.view(), camera_.eye);
	}

	void application::show_house(bool frame) {
		if (!scene_) return;
		scene_->set_model(house_);
		scene_->set_draws(pyxel::draw_list(house_));

		camera_changed_ = true;
		if (!frame) {
			// the camera stays where it is, with the planes around the house
			flight_.set_subject(house_.bounds());
			return;
		}
		auto const size = pixel_size();
		auto const aspect = size.height > 0 ? static_cast<float>(size.width) / static_cast<float>(size.height) : 1.0f;
		flight_ = pyxel::free_flight::framing(house_.bounds(), aspect, flight_.fov_y());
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
	}  // namespace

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

		// shown, unless the file says otherwise
		if (auto const* shown = file.find(panels_section)) {
			show_camera_ = shown->get(camera_key) != "false"sv;
			show_perf_ = shown->get(perf_key) != "false"sv;
			show_log_ = shown->get(log_key) != "false"sv;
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
	}
}  // namespace house
