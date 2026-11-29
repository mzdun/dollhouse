// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <chrono>
#include <filesystem>
#include <memory>
#include <vector>

namespace pyxel::detail {
	enum class wake_reason {
		deadline,
		// wake() was called
		woken,
		// the system reported a change in one of the directories
		changed,
	};

	// What the watcher thread sleeps on: a deadline, a wake-up from another
	// thread and, with a native backend, the changes in the directories of
	// the files (ReadDirectoryChangesW on Windows, inotify on Linux;
	// elsewhere, nothing yet, so the watcher polls). Everything but wake() is called from the
	// watcher thread only.
	class notifier {
	public:
		notifier();
		~notifier();
		notifier(notifier const&) = delete;
		notifier& operator=(notifier const&) = delete;

		// Listens to the changes in the directories, in place of the ones
		// before. False, if the system cannot tell about one of them (it
		// does not exist, there are too many of them, a file system with
		// no notifications): the watcher polls instead.
		bool listen(std::vector<std::filesystem::path> const& directories);
		// false after a failed listen(), or once the system stopped telling
		// about the directories (one of them was removed)
		bool listening() const noexcept;

		// returns at the deadline, after wake(), or on a change
		wake_reason wait(std::chrono::steady_clock::time_point deadline);
		// safe to call from any thread; a wake-up before wait() makes the
		// next wait() return at once
		void wake();

	private:
		struct impl;
		std::unique_ptr<impl> impl_;
	};
}  // namespace pyxel::detail
