// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <poll.h>
#include <sys/eventfd.h>
#include <sys/inotify.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <climits>
#include <cstdint>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <utility>
#include <vector>

#include "notifier.hpp"

namespace pyxel::detail {
	namespace {
		// An owned file descriptor, closed with the object.
		class file_descriptor {
		public:
			file_descriptor() = default;
			explicit file_descriptor(int fd) noexcept : fd_{fd} {}
			file_descriptor(file_descriptor const&) = delete;
			file_descriptor& operator=(file_descriptor const&) = delete;
			file_descriptor(file_descriptor&& other) noexcept : fd_{std::exchange(other.fd_, -1)} {}
			file_descriptor& operator=(file_descriptor&& other) noexcept {
				if (this != &other) reset(std::exchange(other.fd_, -1));
				return *this;
			}
			~file_descriptor() { reset(); }

			void reset(int fd = -1) noexcept {
				if (fd_ >= 0) ::close(fd_);
				fd_ = fd;
			}
			int get() const noexcept { return fd_; }
			explicit operator bool() const noexcept { return fd_ >= 0; }

		private:
			int fd_{-1};
		};

		// A new file, one removed or renamed, a write to one and a change
		// of its modification time; the reads of the loader are not
		// changes. The *_SELF ones tell the directory itself is gone (or is
		// somewhere else now, where the paths of the files do not lead).
		constexpr std::uint32_t changes = IN_CREATE | IN_DELETE | IN_MOVED_FROM | IN_MOVED_TO | IN_MODIFY |
		                                  IN_CLOSE_WRITE | IN_ATTRIB | IN_DELETE_SELF | IN_MOVE_SELF | IN_ONLYDIR;
		// the system stopped telling about one of the directories
		constexpr std::uint32_t gone = IN_DELETE_SELF | IN_MOVE_SELF | IN_IGNORED | IN_UNMOUNT;
	}  // namespace

	struct notifier::impl {
		// a counter: the wake-ups before one wait() are read together, so
		// there is one wait() per any number of them
		file_descriptor woken{::eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC)};
		// a new one with each listen(): closing the old one drops its
		// watches, with any events still waiting in it
		file_descriptor events{};
		bool listening{false};

		bool clear_wakeups() const noexcept {
			std::uint64_t count{};
			return ::read(woken.get(), &count, sizeof(count)) == static_cast<ssize_t>(sizeof(count));
		}

		// Reads every event waiting. What changed does not matter, a check
		// of the files tells; only the ones about the directories
		// themselves do. An overflow of the queue is a change all the same.
		void drain() {
			// aligned, as the system writes inotify_event structures there
			alignas(inotify_event) std::array<char, 4096> buffer{};
			while (true) {
				auto const size = ::read(events.get(), buffer.data(), buffer.size());
				if (size < 0) {
					if (errno == EINTR) continue;
					// EAGAIN: nothing more to read
					if (errno != EAGAIN) listening = false;
					return;
				}
				if (size == 0) return;

				for (ssize_t offset = 0; offset < size;) {
					inotify_event header{};
					std::memcpy(&header, buffer.data() + offset, sizeof(header));
					if ((header.mask & gone) != 0) listening = false;
					offset += static_cast<ssize_t>(sizeof(inotify_event) + header.len);
				}
			}
		}
	};

	notifier::notifier() : impl_{std::make_unique<impl>()} {
		if (!impl_->woken) throw std::runtime_error{"eventfd failed"};
	}

	notifier::~notifier() = default;

	bool notifier::listen(std::vector<std::filesystem::path> const& directories) {
		impl_->events.reset();
		impl_->listening = false;
		if (directories.empty()) return false;

		file_descriptor events{::inotify_init1(IN_NONBLOCK | IN_CLOEXEC)};
		if (!events) return false;

		// fails on a missing directory, on a file system with no
		// notifications and past fs.inotify.max_user_watches
		for (auto const& path : directories) {
			if (::inotify_add_watch(events.get(), path.c_str(), changes) < 0) return false;
		}

		impl_->events = std::move(events);
		impl_->listening = true;
		return true;
	}

	bool notifier::listening() const noexcept { return impl_->listening; }

	wake_reason notifier::wait(std::chrono::steady_clock::time_point deadline) {
		while (true) {
			std::array<pollfd, 2> fds{{
			    {.fd = impl_->woken.get(), .events = POLLIN, .revents = 0},
			    {.fd = impl_->events.get(), .events = POLLIN, .revents = 0},
			}};
			// a negative descriptor is skipped by poll()
			if (!impl_->listening) fds[1].fd = -1;

			auto const left = std::chrono::ceil<std::chrono::milliseconds>(deadline - std::chrono::steady_clock::now());
			auto const timeout = static_cast<int>(std::clamp<long long>(left.count(), 0, INT_MAX));

			auto const result = ::poll(fds.data(), fds.size(), timeout);
			if (result < 0) {
				// GCOV_EXCL_START
				[[unlikely]];
				if (errno == EINTR) continue;
				throw std::runtime_error{"poll failed"};
				// GCOV_EXCL_STOP
			}
			if (result == 0) return wake_reason::deadline;

			if ((fds[0].revents & POLLIN) != 0) {
				impl_->clear_wakeups();
				return wake_reason::woken;
			}

			if (fds[1].revents != 0) {
				if ((fds[1].revents & POLLIN) != 0)
					impl_->drain();
				else
					impl_->listening = false;
				return wake_reason::changed;
			}
		}  // GCOV_EXCL_LINE
	}

	void notifier::wake() {
		std::uint64_t const one{1};
		// fails only when the counter is about to overflow, and then there
		// is a wake-up waiting anyway
		[[maybe_unused]] auto const ignored = ::write(impl_->woken.get(), &one, sizeof(one));
	}
}  // namespace pyxel::detail
