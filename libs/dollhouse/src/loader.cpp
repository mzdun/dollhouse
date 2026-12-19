// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include "loader.hpp"

#include <algorithm>
#include <atomic>
#include <functional>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <plans/blueprint.hpp>
#include <plans/floor_layout.hpp>
#include <plans/placements.hpp>
#include <plans/room_faces.hpp>
#include <plans/rough_model.hpp>
#include <plans/sky_box.hpp>
#include <pyxel/io/import.hpp>
#include <pyxel/io/source_file.hpp>
#include <string>
#include <utility>
#include <vector>

using namespace std::literals;

namespace house {
	namespace {
		struct raise_flag {
			std::atomic_bool& key;

			explicit raise_flag(std::atomic_bool& key) : key{key} { key.store(true, std::memory_order_relaxed); }
			~raise_flag() { key.store(false, std::memory_order_relaxed); }
		};
	}  // namespace

	void loader::open(std::filesystem::path root) {
		{
			std::lock_guard lock{data_mutex_};
			path_ = std::move(root);
			modified_.clear();
			full_load_ = true;
		}
		thread_.wake();
	}

	void loader::reload() {
		{
			std::lock_guard lock{data_mutex_};
			full_load_ = true;
		}
		thread_.wake();
	}

	void loader::store_modified_files(std::span<std::filesystem::path const> const& modified) {
		std::lock_guard lock{data_mutex_};
		modified_.insert(modified_.end(), modified.begin(), modified.end());
	}

	void loader::load(std::stop_token const& token) {
		std::optional<std::filesystem::path> path{};
		std::vector<std::filesystem::path> modified{};
		bool full = false;
		{
			std::lock_guard lock{data_mutex_};
			path = path_;
			if (!path) return;

			std::swap(modified_, modified);
			full = std::exchange(full_load_, false);
		}

		raise_flag on{loading_};

		auto const resets = resets_requested_.load(std::memory_order_relaxed);

		if (!full) {
			if (auto const reached = models_reached(*path, modified)) {
				load_models(token, *reached, resets);
				return;
			}
		}

		auto const cookie = next_cookie_;
		++next_cookie_;
		load_project(token, *path, resets, cookie);
	}

	std::optional<std::vector<std::filesystem::path>> loader::models_reached(
	    std::filesystem::path const& path,
	    std::vector<std::filesystem::path> const& modified) const {
		// a wake-up with no files named asks for the whole project
		if (!last_ || last_->path != path || modified.empty()) return std::nullopt;

		auto const read = [](std::vector<pyxel::io::source_file> const& files, std::filesystem::path const& file) {
			return std::ranges::find(files, file, &pyxel::io::source_file::path) != files.end();
		};

		std::vector<std::filesystem::path> reached{};
		for (auto const& file : modified) {
			if (read(last_->project_files, file)) return std::nullopt;

			auto found = false;
			for (auto const& [model, files] : last_->model_files) {
				if (!read(files, file)) continue;
				found = true;
				if (std::ranges::find(reached, model) == reached.end()) reached.push_back(model);
			}
			// a file the last run did not read: it cannot tell what it reaches
			if (!found) return std::nullopt;
		}
		return reached;
	}

	void loader::load_models(std::stop_token const& token,
	                         std::vector<std::filesystem::path> const& reached,
	                         unsigned resets) {
		auto& last = *last_;
		for (auto const& [id, model_path] : last.models) {
			if (std::ranges::find(reached, model_path) == reached.end()) continue;

			std::vector<pyxel::io::source_file> files{};
			load_external_model(token, files, id, model_path, resets, last.cookie);
			if (token.stop_requested()) {
				last_.reset();
				return;
			}
			last.model_files.insert_or_assign(model_path, std::move(files));
		}

		auto collected = last.project_files;
		for (auto const& [_, files] : last.model_files)
			collected.insert(collected.end(), files.begin(), files.end());
		watcher_.watch(std::move(collected), pyxel::watch_list::mode::replace);
	}

	void loader::load_project(std::stop_token const& token,
	                          std::filesystem::path const& path,
	                          unsigned resets,
	                          unsigned long long cookie) {
		// set again only by a run, which goes to the end
		last_.reset();

		try {
			// every file the project reads, or looks for, with the stats it
			// had before it was read (see Missed changes in docs/threads.md)
			auto blueprint = plans::read_blueprint(path);

			if (token.stop_requested()) return;

			house::loaded main_model{
			    .path = path,
			    .diagnostics = std::move(blueprint.diagnostics),
			    .north = blueprint.settings.north,
			    .resets = resets,
			    .cookie = cookie,
			};

			std::vector<std::pair<size_t, std::filesystem::path>> requested_models{};

			// TODO: build walls model (each point is stoppable)
			//  - [x] wall lines
			//  - [x] visible wall outlines
			//  - [x] split floor to rooms
			//  - [x] remove invisible walls
			//  - [x] add opening holes
			//  - [x] build placements, fill requested_models (openings only)
			//  - [x] enumerate and build materials for walls
			//  - [x] enumerate and build materials for plinths/moldings
			//  - [x] add texture paths to watcher
			//  - [ ] update house model (lock)

			std::optional<plans::floor_layout> layout{};
			try {
				layout = plans::lay_out(blueprint);
			} catch (plans::ambiguous_area const& error) {
				// an error in the rooms of the project, as an error of
				// verify_project() would be: the warnings found so far stay,
				// and fixing the files loads the project again
				auto diagnostics = std::move(main_model.diagnostics);
				std::ranges::move(error.diagnostics(), std::back_inserter(diagnostics));
				watcher_.watch(blueprint.sources, pyxel::watch_list::mode::append);
				main_.post(loaded::failed{path, error.what(), std::move(diagnostics), cookie});
				return;
			}

			if (token.stop_requested()) return;

			// the models of the openings and of the nodes, each file loaded
			// once, however many places it fills
			std::map<std::string, size_t, std::less<>> ids{};
			auto const flatten = [&](plans::placement& placed) -> house::loaded::flatten_node {
				auto const [it, added] = ids.try_emplace(placed.model, requested_models.size());
				if (added) {
					requested_models.emplace_back(it->second,
					                              blueprint.floor_plan.models.find(placed.model)->second.file.path);
				}
				return {.position = placed.matrix,
				        .model = it->second,
				        .name = std::move(placed.name),
				        .wires = std::move(placed.wires)};
			};
			for (auto& placed : plans::opening_placements(blueprint, *layout)) {
				main_model.openings_room.nodes.push_back(flatten(placed));
			}
			// one room for every room holding a node, in the order the nodes
			// name them
			for (auto& placed : plans::node_placements(blueprint, *layout)) {
				auto room = std::ranges::find(main_model.rooms, placed.room, &house::loaded::loaded_room::name);
				if (room == main_model.rooms.end()) {
					main_model.rooms.push_back({.name = placed.room});
					room = std::prev(main_model.rooms.end());
				}
				room->nodes.push_back(flatten(placed));
			}

			if (token.stop_requested()) return;

			main_model.models.reserve(requested_models.size());
			for (auto const& [_, model_path] : requested_models)
				main_model.models.push_back(model_path);

			// for now, the walls alone, raised from their faces
			main_model.house = plans::rough_model(*layout);
			if (blueprint.settings.title) main_model.house.title = *blueprint.settings.title;

			if (token.stop_requested()) return;

			// the finished house, which follows, replaces this one; the
			// diagnostics go with both, as a house not taken yet is dropped
			// for the next one
			house::loaded finished{
			    .path = main_model.path,
			    .diagnostics = main_model.diagnostics,
			    .rooms = main_model.rooms,
			    .openings_room = main_model.openings_room,
			    .models = main_model.models,
			    .north = main_model.north,
			    .resets = resets,
			    .cookie = cookie,
			};

			auto collected = std::move(blueprint.sources);
			watcher_.watch(collected, pyxel::watch_list::mode::append);
			main_.post(std::move(main_model));

			if (token.stop_requested()) return;

			// the pictures of the tiles, which show up or change, load the
			// project again
			pyxel::io::file_list pictures{};
			finished.house = plans::finished_model(blueprint, *layout, pictures);
			std::ranges::move(std::move(pictures).take(), std::back_inserter(collected));
			watcher_.watch(collected, pyxel::watch_list::mode::append);
			if (blueprint.settings.title) finished.house.title = *blueprint.settings.title;
			if (token.stop_requested()) return;
			main_.post(std::move(finished));

			if (token.stop_requested()) return;

			if (blueprint.settings.sky_box) {
				load_sky(token, collected, *blueprint.settings.sky_box, cookie);
				if (token.stop_requested()) return;
				watcher_.watch(collected, pyxel::watch_list::mode::append);
			} else {
				sky_.post(loaded_sky{.cookie = cookie});
			}

			// the models this run does not use are forgotten
			std::erase_if(imports_, [&requested_models](auto const& item) {
				return std::ranges::find(requested_models, item.first,
				                         &std::pair<size_t, std::filesystem::path>::second) == requested_models.end();
			});
			// the files of the project end here; the ones after them belong
			// to the models
			auto project_files = collected;
			std::map<std::filesystem::path, std::vector<pyxel::io::source_file>> model_files{};
			for (auto const& [id, model_path] : requested_models) {
				std::vector<pyxel::io::source_file> files{};
				load_external_model(token, files, id, model_path, resets, cookie);
				if (token.stop_requested()) return;
				collected.insert(collected.end(), files.begin(), files.end());
				model_files.insert_or_assign(model_path, std::move(files));
				watcher_.watch(collected, pyxel::watch_list::mode::append);
			}

			watcher_.watch(std::move(collected), pyxel::watch_list::mode::replace);
			last_ = last_run{
			    .path = path,
			    .cookie = cookie,
			    .project_files = std::move(project_files),
			    .models = std::move(requested_models),
			    .model_files = std::move(model_files),
			};
		} catch (plans::verification_error const& error) {
			watcher_.watch(error.sources(), pyxel::watch_list::mode::append);
			main_.post(loaded::failed{path, error.what(), error.diagnostics(), cookie});
		} catch (std::exception const& error) {
			main_.post(loaded::failed{path, error.what(), {}, cookie});
		} catch (...) {
			main_.post(loaded::failed{path, "unknown error while loading the floor plan"s, {}, cookie});
		}
	}

	bool loader::imported_external::unchanged() const {
		return std::ranges::all_of(
		    files, [](pyxel::io::source_file const& file) { return pyxel::io::stats_of(file.path) == file.stats; });
	}

	bool loader::built_sky_map::fits(plans::sky const& box) const {
		if (box.kind != kind || box.pictures.size() != pictures.size()) return false;
		for (size_t index = 0; index < pictures.size(); ++index) {
			if (box.pictures[index].path != pictures[index].path) return false;
		}
		return std::ranges::all_of(
		    files, [](pyxel::io::source_file const& file) { return pyxel::io::stats_of(file.path) == file.stats; });
	}

	void loader::load_sky(std::stop_token const& token,
	                      std::vector<pyxel::io::source_file>& collected,
	                      plans::sky const& sky,
	                      unsigned long long cookie) noexcept {
		try {
			if (!sky_map_ || !sky_map_->fits(sky)) {
				sky_map_.reset();
				pyxel::io::file_list files{};
				std::optional<pyxel::built_sky> built{};
				try {
					built = plans::build_sky_map(sky, files, token);
				} catch (plans::sky_box_error const& error) {
					// a picture, which shows up or changes, loads it again
					std::ranges::move(std::move(files).take(), std::back_inserter(collected));
					sky_.post(loaded_sky::failed{error.picture().path, error.what(), cookie});
					return;
				}
				if (!built) return;
				sky_map_ = built_sky_map{
				    .kind = sky.kind,
				    .pictures = sky.pictures,
				    .files = std::move(files).take(),
				    .sky = std::make_shared<pyxel::built_sky const>(std::move(*built)),
				};
			}

			collected.insert(collected.end(), sky_map_->files.begin(), sky_map_->files.end());
			sky_.post(loaded_sky{
			    .sky = sky_map_->sky,
			    .box = sky,
			    .cookie = cookie,
			});
		} catch (std::exception const& error) {
			sky_.post(loaded_sky::failed{{}, error.what(), cookie});
		} catch (...) {
			sky_.post(loaded_sky::failed{{}, "unknown error while building the sky box"s, cookie});
		}
	}

	void loader::load_external_model(std::stop_token const& token,
	                                 std::vector<pyxel::io::source_file>& collected,
	                                 size_t id,
	                                 std::filesystem::path path,
	                                 unsigned resets,
	                                 unsigned long long cookie) noexcept {
		auto collect_files = [&collected](auto sources) {
			collected.insert(collected.end(), std::make_move_iterator(sources.begin()),
			                 std::make_move_iterator(sources.end()));
		};
		try {
			// the files of the model unchanged since the last run: its import
			// is used again
			if (auto const it = imports_.find(path); it != imports_.end() && it->second.unchanged()) {
				auto const& kept = it->second;
				collect_files(kept.files);
				post_external(
				    external{id, std::move(path), kept.model, kept.notes, kept.log, kept.revision, resets, cookie});
				return;
			}
			imports_.erase(path);

			auto imported = pyxel::io::import_model(path);
			if (!token.stop_requested()) {
				auto const revision = next_revision_++;
				imports_.insert_or_assign(path, imported_external{
				                                    .files = imported.sources,
				                                    .model = imported.model,
				                                    .notes = imported.notes,
				                                    .log = imported.log,
				                                    .revision = revision,
				                                });
				collect_files(std::move(imported.sources));
				post_external(external{id, std::move(path), std::move(imported.model), std::move(imported.notes),
				                       std::move(imported.log), revision, resets, cookie});
			}
		} catch (pyxel::io::import_error const& error) {
			// the files of the last good import stay on the list
			collect_files(error.sources());
			post_external(external::failed{id, std::move(path), error.what(), cookie});
		} catch (std::exception const& error) {
			post_external(external::failed{id, std::move(path), error.what(), cookie});
		} catch (...) {
			post_external(external::failed{id, std::move(path), "unknown error while loading external model"s, cookie});
		}
	}

	void loader::post_external(expected<external> result) {
		auto previous = external_.take();
		if (!previous) previous.emplace();
		previous->emplace_back(std::move(result));
		external_.post(std::move(*previous));
	}
}  // namespace house
