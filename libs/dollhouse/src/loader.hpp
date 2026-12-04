// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <atomic>
#include <filesystem>
#include <mutex>
#include <optional>
#include <pyxel/handoff.hpp>
#include <pyxel/task_thread.hpp>
#include <pyxel/watcher.hpp>
#include <stop_token>
#include <utility>

namespace house {
	// The loader thread of Dollhouse (see Loader thread in docs/threads.md).
	// It reads no project yet: each time it is woken up, by open() and
	// reload(), or by its watcher, it hands the root file over to the
	// watcher, alone, and tells the render thread which file it looked at.
	class loader {
	public:
		loader() = default;
		loader(loader const&) = delete;
		loader& operator=(loader const&) = delete;
		// shutdown()
		~loader() { shutdown(); }

		// the root file of the project to load from now on; does not load it
		void open(std::filesystem::path root);
		// loads the project again
		void reload() { thread_.wake(); }
		// the root file of the newest run not taken yet
		std::optional<std::filesystem::path> take() { return runs_.take(); }
		// a run is going on
		bool loading() const noexcept { return loading_.load(std::memory_order_relaxed); }
		// stops the watcher, as it wakes the loader up, then waits for a
		// running load to end and drops its result
		void shutdown() {
			watcher_.shutdown();
			thread_.shutdown();
		}

	private:
		// the loader thread
		void load(std::stop_token const& token);

		std::mutex path_mutex_{};
		std::optional<std::filesystem::path> path_{};
		pyxel::handoff<std::filesystem::path> runs_{};
		std::atomic<bool> loading_{false};
		// the two threads call each other, so shutdown() stops both
		// before any member is gone; the task first runs on the first
		// wake(), with the watcher below already there
		pyxel::task_thread thread_{[this](std::stop_token token) { load(token); }};
		pyxel::watcher watcher_{[this] { thread_.wake(); }};
	};
}  // namespace house
