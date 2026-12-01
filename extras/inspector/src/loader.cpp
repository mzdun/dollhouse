// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include "loader.hpp"

#include <exception>
#include <utility>

namespace inspector {
	using namespace std::literals;

	void loader::open(std::filesystem::path path) {
		std::lock_guard lock{path_mutex_};
		path_ = std::move(path);
	}

	void loader::reload() {
		resets_requested_.fetch_add(1, std::memory_order_relaxed);
		thread_.wake();
	}

	void loader::load(std::stop_token token) {
		std::optional<std::filesystem::path> path{};
		{
			std::lock_guard lock{path_mutex_};
			path = path_;
		}
		if (!path) return;

		loading_.store(true, std::memory_order_relaxed);
		auto const resets = resets_requested_.load(std::memory_order_relaxed);
		try {
			auto imported = pyxel::io::import_model(*path);
			// a result coming in during shutdown is dropped
			if (!token.stop_requested()) {
				watcher_.watch(std::move(imported.sources), pyxel::watch_list::mode::replace);
				results_.post(loaded{*path, std::move(imported.model), std::move(imported.notes),
				                     std::move(imported.log), resets});
			}
		} catch (pyxel::io::import_error const& error) {
			// the files of the last good import stay on the list
			watcher_.watch(error.sources(), pyxel::watch_list::mode::append);
			results_.post(failed{*path, error.what()});
		} catch (std::exception const& error) {
			results_.post(failed{*path, error.what()});
		} catch (...) {
			results_.post(failed{*path, "unknown error while loading the model"s});
		}
		loading_.store(false, std::memory_order_relaxed);
	}
}  // namespace inspector
