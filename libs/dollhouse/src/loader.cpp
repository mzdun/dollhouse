// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include "loader.hpp"

#include <pyxel/io/import.hpp>
#include <utility>
#include <vector>

namespace house {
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

		loading_.store(true, std::memory_order_relaxed);
		// the stats before the file is read, as an import takes them (see
		// Missed changes in docs/threads.md); the includes, the models and
		// the pictures join the root file, once the project is read
		auto stats = pyxel::io::stats_of(*path);
		std::vector<pyxel::io::source_file> files{
		    {.path = *path, .exists = stats.has_value(), .stats = std::move(stats)}};
		// a run ending during shutdown is dropped
		if (!token.stop_requested()) {
			watcher_.watch(std::move(files), pyxel::watch_list::mode::replace);
			runs_.post(std::move(*path));
		}
		loading_.store(false, std::memory_order_relaxed);
	}
}  // namespace house
