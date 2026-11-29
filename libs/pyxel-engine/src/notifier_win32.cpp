// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>

#include <algorithm>
#include <array>
#include <memory>
#include <stdexcept>
#include <type_traits>
#include <utility>
#include <vector>

#include "notifier.hpp"

namespace pyxel::detail {
	namespace {
		struct handle_closer {
			void operator()(HANDLE handle) const noexcept { CloseHandle(handle); }
		};
		using handle_ptr = std::unique_ptr<std::remove_pointer_t<HANDLE>, handle_closer>;
		static_assert(sizeof(handle_ptr) == sizeof(HANDLE));

		// a new file, one removed or renamed, and a write to one; the reads
		// of the loader are not changes
		constexpr DWORD changes = FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_LAST_WRITE |
		                          FILE_NOTIFY_CHANGE_SIZE | FILE_NOTIFY_CHANGE_CREATION;

		// One directory, with a ReadDirectoryChangesW running on it. What
		// changed does not matter, a check of the files tells; so the
		// buffer is never read, and when it overflows, there is a change
		// all the same.
		struct directory {
			handle_ptr handle{};
			handle_ptr event{};
			OVERLAPPED overlapped{};
			bool running{false};
			// DWORD-aligned, as the system wants it
			std::array<DWORD, 1024> buffer{};

			directory() = default;
			directory(directory const&) = delete;
			directory& operator=(directory const&) = delete;

			// the system writes to the buffer until the read is done; it is
			// cancelled and waited for, before the buffer is gone
			~directory() {
				if (!running) return;
				CancelIoEx(handle.get(), &overlapped);
				DWORD ignored{};
				GetOverlappedResult(handle.get(), &overlapped, &ignored, TRUE);
			}

			bool open(std::filesystem::path const& path) {
				auto* native = CreateFileW(path.c_str(), FILE_LIST_DIRECTORY,
				                           FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
				                           OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OVERLAPPED, nullptr);
				if (native == INVALID_HANDLE_VALUE) return false;
				handle.reset(native);

				// manual reset, as an OVERLAPPED event has to be
				event.reset(CreateEventW(nullptr, TRUE, FALSE, nullptr));
				return event != nullptr && start();
			}

			bool start() {
				ResetEvent(event.get());
				overlapped = {};
				overlapped.hEvent = event.get();
				running = ReadDirectoryChangesW(handle.get(), buffer.data(), static_cast<DWORD>(sizeof(buffer)), FALSE,
				                                changes, nullptr, &overlapped, nullptr) != FALSE;
				return running;
			}

			// the read is done; false, if the system stopped telling (the
			// directory is gone)
			bool restart() {
				DWORD ignored{};
				running = false;
				if (!GetOverlappedResult(handle.get(), &overlapped, &ignored, FALSE)) return false;
				return start();
			}
		};
	}  // namespace

	struct notifier::impl {
		// auto reset: one wait() per wake()
		handle_ptr woken{CreateEventW(nullptr, FALSE, FALSE, nullptr)};
		std::vector<std::unique_ptr<directory>> directories{};
		bool listening{false};
	};

	notifier::notifier() : impl_{std::make_unique<impl>()} {
		if (!impl_->woken) throw std::runtime_error{"CreateEventW failed"};
	}

	notifier::~notifier() = default;

	bool notifier::listen(std::vector<std::filesystem::path> const& directories) {
		impl_->directories.clear();
		impl_->listening = false;
		// one wait object goes to wake()
		if (directories.empty() || directories.size() >= MAXIMUM_WAIT_OBJECTS) return false;

		std::vector<std::unique_ptr<directory>> opened{};
		opened.reserve(directories.size());
		for (auto const& path : directories) {
			auto next = std::make_unique<directory>();
			if (!next->open(path)) return false;
			opened.push_back(std::move(next));
		}

		impl_->directories = std::move(opened);
		impl_->listening = true;
		return true;
	}

	bool notifier::listening() const noexcept { return impl_->listening; }

	wake_reason notifier::wait(std::chrono::steady_clock::time_point deadline) {
		std::vector<HANDLE> handles{impl_->woken.get()};
		if (impl_->listening) {
			for (auto const& dir : impl_->directories)
				handles.push_back(dir->event.get());
		}

		auto const left = std::chrono::ceil<std::chrono::milliseconds>(deadline - std::chrono::steady_clock::now());
		auto const timeout = static_cast<DWORD>(std::clamp<long long>(left.count(), 0, INFINITE - 1));

		auto const result = WaitForMultipleObjects(static_cast<DWORD>(handles.size()), handles.data(), FALSE, timeout);
		if (result == WAIT_TIMEOUT) return wake_reason::deadline;
		if (result == WAIT_OBJECT_0) return wake_reason::woken;

		auto const index = static_cast<size_t>(result - WAIT_OBJECT_0);
		if (index >= handles.size()) {
			// nothing left to wait on, but the deadline
			impl_->listening = false;
			return wake_reason::deadline;
		}

		if (!impl_->directories[index - 1]->restart()) impl_->listening = false;
		return wake_reason::changed;
	}

	void notifier::wake() { SetEvent(impl_->woken.get()); }
}  // namespace pyxel::detail
