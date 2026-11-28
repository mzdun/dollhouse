// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <chrono>
#include <condition_variable>
#include <filesystem>
#include <functional>
#include <mutex>
#include <optional>
#include <pyxel/io/import.hpp>
#include <stop_token>
#include <thread>
#include <vector>

namespace pyxel {
	// The files a watcher looks at, each with the version the model was
	// built from, and the checks of the polling backend. Knows no threads,
	// so a check can be tested with made-up stats (see Watcher thread in
	// docs/threads.md).
	class watch_list {
	public:
		// replace the list after a clean import, add to it after a failed
		// one
		enum class mode { replace, append };
		using stat_function = std::function<std::optional<io::file_stats>(std::filesystem::path const&)>;

		// takes the stats of each file from the list, as the import
		// recorded them; a file already on the list gets the newer stats
		void update(std::vector<io::source_file> files, mode how);

		// One check: true, once any file differs from the version the model
		// was built from and every changed file has the same stats as at
		// the check before (see Half-written files in docs/threads.md).
		// After a true, the files as they are now count as the version the
		// model was built from, so the same change is not reported again
		// before the next list comes.
		bool check(stat_function const& stat);

		bool empty() const noexcept { return entries_.empty(); }

	private:
		struct entry {
			std::filesystem::path path;
			// the version the model was built from
			std::optional<io::file_stats> built_from;
			// the version seen by the last check
			std::optional<io::file_stats> last_seen;
		};

		std::vector<entry> entries_{};
	};

	// The polling watcher: a thread checking the files on its list every
	// `interval` and calling `on_change` once a change settles. The thread
	// starts with the object. A new list may come from any thread at any
	// time; the lists wait in a queue the thread empties before a check
	// (see Messages between the threads in docs/threads.md).
	class watcher {
	public:
		using callback = std::function<void()>;
		static constexpr std::chrono::milliseconds default_interval{250};

		explicit watcher(callback on_change,
		                 std::chrono::milliseconds interval = default_interval,
		                 watch_list::stat_function stat = io::stats_of);
		watcher(watcher const&) = delete;
		watcher& operator=(watcher const&) = delete;
		// shutdown()
		~watcher();

		// safe to call from any thread; does nothing after shutdown()
		void watch(std::vector<io::source_file> files, watch_list::mode how);
		// stops the thread, waiting for a running check or `on_change` to
		// end; later calls do nothing; not to be called from `on_change`
		void shutdown();

	private:
		struct message {
			std::vector<io::source_file> files;
			watch_list::mode how;
		};

		void loop(std::stop_token token);

		callback on_change_;
		std::chrono::milliseconds interval_;
		watch_list::stat_function stat_;
		std::mutex mutex_{};
		std::condition_variable_any wakeup_{};
		std::vector<message> queue_{};
		// last: starts after the members above, stops before them
		std::jthread thread_;
	};
}  // namespace pyxel
