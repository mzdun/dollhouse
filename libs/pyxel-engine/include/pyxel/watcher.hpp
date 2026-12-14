// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <chrono>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <pyxel/io/import.hpp>
#include <span>
#include <stop_token>
#include <thread>
#include <vector>

namespace pyxel {
	namespace detail {
		class notifier;
	}  // namespace detail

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

		// One check: the files differing from the version the model was
		// built from, in the order of the list, once every one of them has
		// the same stats as at the check before (see Half-written files in
		// docs/threads.md); empty before that, or with no change. After
		// a change is reported, the files as they are now count as the
		// version the model was built from, so the same change is not
		// reported again before the next list comes.
		std::vector<std::filesystem::path> check(stat_function const& stat);

		bool empty() const noexcept { return entries_.empty(); }
		// a file changed since the version the model was built from, but
		// the change has not settled yet; the next check is to come soon
		bool pending() const noexcept;
		// the directories of the files, each once, sorted; a file with no
		// directory in its path is in the current one
		std::vector<std::filesystem::path> directories() const;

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

	enum class watch_backend {
		// the system reports the changes in the directories of the files,
		// where it can (Windows and Linux, so far); polling elsewhere
		native,
		// checks every interval
		polling,
	};

	// A thread calling `on_change` once a change of a file on its list
	// settles (see Watcher thread in docs/threads.md). The polling backend
	// checks the files every `interval`. The native one checks them when
	// the system reports a change in their directories, then every
	// `interval` until the change settles; it falls back to polling, where
	// the system cannot tell. The thread starts with the object. A new list
	// may come from any thread at any time; the lists wait in a queue the
	// thread empties before a check (see Messages between the threads in
	// docs/threads.md).
	class watcher {
	public:
		using quick_callback = std::function<void()>;
		using callback = std::function<void(std::span<std::filesystem::path const> const&)>;
		static constexpr std::chrono::milliseconds default_interval{250};
		// with the native backend and no change to settle: a check now and
		// then, for the changes the system does not report
		static constexpr std::chrono::seconds listening_interval{5};

		explicit watcher(callback on_change,
		                 std::chrono::milliseconds interval = default_interval,
		                 watch_list::stat_function stat = io::stats_of,
		                 watch_backend backend = watch_backend::native);
		explicit watcher(quick_callback on_change,
		                 std::chrono::milliseconds interval = default_interval,
		                 watch_list::stat_function stat = io::stats_of,
		                 watch_backend backend = watch_backend::native);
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
			std::vector<io::source_file> files{};
			watch_list::mode how{};
		};

		void loop(std::stop_token token);

		callback on_change_;
		std::chrono::milliseconds interval_;
		watch_list::stat_function stat_;
		watch_backend backend_;
		std::mutex mutex_{};
		std::vector<message> queue_{};
		std::unique_ptr<detail::notifier> notifier_;
		// last: starts after the members above, stops before them
		std::jthread thread_;
	};
}  // namespace pyxel
