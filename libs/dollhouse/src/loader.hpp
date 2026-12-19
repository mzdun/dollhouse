// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <atomic>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <plans/diagnostics.hpp>
#include <plans/floor_plan.hpp>
#include <plans/settings.hpp>
#include <pyxel/handoff.hpp>
#include <pyxel/sky_builder.hpp>
#include <pyxel/task_thread.hpp>
#include <pyxel/watcher.hpp>
#include <stop_token>
#include <string>
#include <utility>
#include <vector>

namespace house {
	template <typename T>
	using expected = std::variant<T, typename T::failed>;

	struct loaded {
		struct failed {
			std::filesystem::path path{};
			std::string message{};
			plans::diagnostics diagnostics{};
			unsigned long long cookie{};
		};

		// an external model placed in the house, by a node or an opening
		struct flatten_node {
			// in the model space of the house, with every parent node and
			// the setup of the model applied
			glm::mat4 position{};
			// the id of the external model, as the external models of the
			// same run have it
			size_t model{};
			// of the node or the opening; empty for one without a name
			std::string name{};
			// the wiring of the output slots of the model, connected once the
			// models on both sides are loaded
			std::vector<plans::wire> wires{};
		};

		struct loaded_room {
			// what else?
			std::string name{};
			std::vector<flatten_node> nodes{};
		};

		std::filesystem::path path{};
		plans::diagnostics diagnostics{};
		pyxel::gfx::loaded_model house{};
		std::vector<loaded_room> rooms{};
		// the models of the openings, in a room with no name, which nothing
		// can be placed in (see Openings, doors and windows in
		// plans-schema.md)
		loaded_room openings_room{};
		// the paths of the external models, by their ids in this run; a
		// model of the same path, loaded by an earlier run, may stay on
		// until this run loads it again
		std::vector<std::filesystem::path> models{};
		plans::angle north{};
		unsigned resets{};
		unsigned long long cookie{};
	};

	// The sky box of a run, after its house: the sky and its light, or
	// none, for a project without a sky box, or with one, which cannot be
	// read; the viewer's own sky and sun take its place then.
	struct loaded_sky {
		struct failed {
			// the picture, which cannot be read
			std::filesystem::path path{};
			std::string message{};
			unsigned long long cookie{};
		};

		// the map, for pyxel::read_sky_map(); shared with the loader, which
		// keeps it for the next run, if the pictures do not change
		std::shared_ptr<pyxel::built_sky const> sky{};
		// the settings, for plans::light_of(), with the `north` of the house
		// of the same run
		plans::sky box{};
		unsigned long long cookie{};
	};

	struct external {
		struct failed {
			size_t id;
			std::filesystem::path path;
			std::string message;
			unsigned long long cookie;
		};

		size_t id;
		std::filesystem::path path;
		pyxel::gfx::loaded_model model;
		std::vector<pyxel::io::interactions::note> notes;
		std::vector<pyxel::io::log_line> log;
		// of the import, kept by the loader as long as the files of the model
		// do not change: a model handed over again with the same revision
		// is the one handed over before
		unsigned long long revision;
		unsigned resets;
		unsigned long long cookie;
	};

	// The loader thread of Dollhouse (see Loader thread in docs/threads.md).
	// Each time it is woken up, by open() and reload(), or by its watcher,
	// it reads the project into a blueprint, places the walls and hands
	// the house over to the render thread, the rough one first and the
	// finished one after it, then builds the sky box and
	// hands it over, and loads the external models the house uses, one at
	// a time. Every result carries the cookie of
	// its run. The watcher gets every file the run read, or looked for, so
	// a change to any of them wakes the loader up again.
	//
	// A run woken up by the watcher alone, with only the files of external
	// models changed since the last full run, loads those models again and
	// nothing else. They carry the cookie of the last full run, as they
	// replace models of its house. Any other file, a file of the project,
	// a picture of its tiles or of its sky, or one the last run did not
	// read, loads the whole project again.
	class loader {
	public:
		loader() = default;
		loader(loader const&) = delete;
		loader& operator=(loader const&) = delete;
		// shutdown()
		~loader() { shutdown(); }

		// the root file of the project to load from now on; loads it
		void open(std::filesystem::path root);
		// loads the whole project again
		void reload();
		// the house of the newest run not taken yet
		std::optional<expected<loaded>> take_loaded() { return main_.take(); }
		// the sky box of the newest run not taken yet; every run hands one
		// over, after its house
		std::optional<expected<loaded_sky>> take_sky() { return sky_.take(); }
		// the external models loaded since the last call, oldest first
		std::optional<std::vector<expected<external>>> take_external() { return external_.take(); }
		// a run is going on
		bool loading() const noexcept { return loading_.load(std::memory_order_relaxed); }
		// stops the watcher, as it wakes the loader up, then waits for a
		// running load to end and drops its result
		void shutdown() {
			watcher_.shutdown();
			thread_.shutdown();
		}

	private:
		void store_modified_files(std::span<std::filesystem::path const> const&);
		// the loader thread
		void load(std::stop_token const& token);
		void load_project(std::stop_token const& token,
		                  std::filesystem::path const& path,
		                  unsigned resets,
		                  unsigned long long cookie);
		// the external models of the last run, which use any of the
		// `modified` files, by their paths; none, when a run has to load the
		// whole project again
		std::optional<std::vector<std::filesystem::path>> models_reached(
		    std::filesystem::path const& path,
		    std::vector<std::filesystem::path> const& modified) const;
		void load_models(std::stop_token const& token,
		                 std::vector<std::filesystem::path> const& reached,
		                 unsigned resets);
		void load_sky(std::stop_token const& token,
		              std::vector<pyxel::io::source_file>& collected,
		              plans::sky const& sky,
		              unsigned long long cookie) noexcept;
		void load_external_model(std::stop_token const& token,
		                         std::vector<pyxel::io::source_file>& collected,
		                         size_t id,
		                         std::filesystem::path path,
		                         unsigned resets,
		                         unsigned long long cookie) noexcept;

		// adds the result of one external model to the ones not taken yet
		void post_external(expected<external>);

		// The sky map of the last run, kept by the loader thread: building it
		// takes long, and a project changes its pictures less often than
		// its plan or its sun.
		struct built_sky_map {
			plans::sky::layout kind{};
			std::vector<plans::resource> pictures{};
			// the pictures, with the stats they had when they were read
			std::vector<pyxel::io::source_file> files{};
			std::shared_ptr<pyxel::built_sky const> sky{};

			// the same pictures, unchanged since they were read
			bool fits(plans::sky const& box) const;
		};

		// An external model of the last run, kept by the loader thread, as
		// the sky map is: a project changes its plan more often than the
		// files of its models.
		struct imported_external {
			// the files the import read, or looked for, with the stats they
			// had when they were read
			std::vector<pyxel::io::source_file> files{};
			pyxel::gfx::loaded_model model{};
			std::vector<pyxel::io::interactions::note> notes{};
			std::vector<pyxel::io::log_line> log{};
			unsigned long long revision{};

			// every file as it was read, and every missing one still missing
			bool unchanged() const;
		};

		// What the last full run read, kept by the loader thread, so the next
		// run can tell what the files reported by the watcher reach. None
		// before the first run, or after one which failed, or stopped.
		struct last_run {
			std::filesystem::path path{};
			unsigned long long cookie{};
			// the files of the project, of its tiles and of its sky box
			std::vector<pyxel::io::source_file> project_files{};
			// the external models of the house, by their ids
			std::vector<std::pair<size_t, std::filesystem::path>> models{};
			// the files each import read, or looked for, by the paths of the
			// models
			std::map<std::filesystem::path, std::vector<pyxel::io::source_file>> model_files{};
		};

		std::mutex data_mutex_{};
		std::optional<std::filesystem::path> path_{};
		// the files changed since the last run, as the watcher reported them
		std::vector<std::filesystem::path> modified_{};
		// the next run loads the whole project, as open() and reload() ask;
		// set under the same lock as the path, so a run woken up by the
		// watcher in between cannot take a new path for a partial run
		bool full_load_{false};
		std::optional<last_run> last_{};
		unsigned long long next_cookie_{1ull};
		unsigned long long next_revision_{1ull};
		std::optional<built_sky_map> sky_map_{};
		// by the paths of the models
		std::map<std::filesystem::path, imported_external> imports_{};
		pyxel::handoff<expected<loaded>> main_{};
		pyxel::handoff<expected<loaded_sky>> sky_{};
		pyxel::handoff<std::vector<expected<external>>> external_{};
		std::atomic<bool> loading_{false};
		std::atomic<unsigned> resets_requested_{0};

		// the two threads call each other, so shutdown() stops both
		// before any member is gone; the task first runs on the first
		// wake(), with the watcher below already there
		pyxel::task_thread thread_{[this](std::stop_token token) { load(token); }};
		pyxel::watcher watcher_{[this](auto const& files) {
			store_modified_files(files);
			thread_.wake();
		}};
	};
}  // namespace house
