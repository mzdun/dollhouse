// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include "loader.hpp"

#include <algorithm>
#include <atomic>
#include <iterator>
#include <optional>
#include <plans/blueprint.hpp>
#include <plans/floor_layout.hpp>
#include <plans/room_faces.hpp>
#include <plans/rough_model.hpp>
#include <pyxel/io/import.hpp>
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
		std::lock_guard lock{path_mutex_};
		path_ = std::move(root);
	}

	void loader::load(std::stop_token const& token) {
		std::optional<std::filesystem::path> path{};
		{
			std::lock_guard lock{path_mutex_};
			path = path_;
		}
		if (!path) return;

		raise_flag on{loading_};

		auto const cookie = next_cookie_;
		++next_cookie_;

		auto const resets = resets_requested_.load(std::memory_order_relaxed);
		try {
			// every file the project reads, or looks for, with the stats it
			// had before it was read (see Missed changes in docs/threads.md)
			auto blueprint = plans::read_blueprint(*path);

			if (token.stop_requested()) return;

			house::loaded main_model{
			    // copied: the handlers below report the path, too
			    .path = *path,
			    .diagnostics = std::move(blueprint.diagnostics),
			    .resets = resets,
			    .cookie = cookie,
			};

			std::vector<std::pair<size_t, std::filesystem::path>> requested_models{};

			// TODO: build walls model (each point is stoppable)
			//  - [x] wall lines
			//  - [x] visible wall outlines
			//  - [x] split floor to rooms
			//  - [x] remove invisible walls
			//  - [ ] add opening holes
			//  - [ ] build placements, fill requested_models
			//  - [ ] enumerate and build materials for walls/plinths/moldings
			//  - [ ] add texture paths to watcher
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
				main_.post(loaded::failed{*path, error.what(), std::move(diagnostics), cookie});
				return;
			}

			if (token.stop_requested()) return;

			// for now, the walls alone, raised from their faces
			main_model.house = plans::rough_model(*layout);
			if (blueprint.settings.title) main_model.house.title = *blueprint.settings.title;

			if (token.stop_requested()) return;

			auto collected = std::move(blueprint.sources);
			watcher_.watch(collected, pyxel::watch_list::mode::append);
			main_.post(std::move(main_model));

			// TODO: build sky-box
			//       - update house model, with north (lock)

			if (token.stop_requested()) return;

			for (auto& [id, model_path] : requested_models) {
				load_external_model(token, collected, id, std::move(model_path), resets, cookie);
				if (token.stop_requested()) return;
				watcher_.watch(collected, pyxel::watch_list::mode::append);
			}

			watcher_.watch(std::move(collected), pyxel::watch_list::mode::replace);
		} catch (plans::verification_error const& error) {
			watcher_.watch(error.sources(), pyxel::watch_list::mode::append);
			main_.post(loaded::failed{*path, error.what(), error.diagnostics(), cookie});
		} catch (std::exception const& error) {
			main_.post(loaded::failed{*path, error.what(), {}, cookie});
		} catch (...) {
			main_.post(loaded::failed{*path, "unknown error while loading the floor plan"s, {}, cookie});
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
			auto imported = pyxel::io::import_model(path);
			if (!token.stop_requested()) {
				collect_files(std::move(imported.sources));
				post_external(external{id, std::move(path), std::move(imported.model), std::move(imported.notes),
				                       std::move(imported.log), resets, cookie});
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
