// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <condition_variable>
#include <memory>
#include <mutex>
#include <vector>

#include "notifier.hpp"

namespace pyxel::detail {
	// no native backend: only the deadline and the wake-ups
	struct notifier::impl {
		std::mutex mutex{};
		std::condition_variable wakeup{};
		bool woken{false};
	};

	notifier::notifier() : impl_{std::make_unique<impl>()} {}

	notifier::~notifier() = default;

	bool notifier::listen(std::vector<std::filesystem::path> const&) { return false; }

	bool notifier::listening() const noexcept { return false; }

	wake_reason notifier::wait(std::chrono::steady_clock::time_point deadline) {
		std::unique_lock lock{impl_->mutex};
		auto const woken = impl_->wakeup.wait_until(lock, deadline, [this] { return impl_->woken; });
		impl_->woken = false;
		return woken ? wake_reason::woken : wake_reason::deadline;
	}

	void notifier::wake() {
		{
			std::lock_guard lock{impl_->mutex};
			impl_->woken = true;
		}
		impl_->wakeup.notify_one();
	}
}  // namespace pyxel::detail
