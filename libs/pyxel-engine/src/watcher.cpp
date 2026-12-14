// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <algorithm>
#include <memory>
#include <pyxel/watcher.hpp>
#include <span>
#include <utility>
#include <vector>

#include "notifier.hpp"

namespace pyxel {
	void watch_list::update(std::vector<io::source_file> files, mode how) {
		if (how == mode::replace) entries_.clear();
		for (auto& file : files) {
			auto const it = std::ranges::find_if(entries_, [&](entry const& known) { return known.path == file.path; });
			if (it != entries_.end()) {
				it->built_from = file.stats;
				it->last_seen = std::move(file.stats);
				continue;
			}
			auto stats = file.stats;
			entries_.push_back(
			    {.path = std::move(file.path), .built_from = std::move(stats), .last_seen = std::move(file.stats)});
		}
	}

	std::vector<std::filesystem::path> watch_list::check(stat_function const& stat) {
		std::vector<std::filesystem::path> changed{};
		bool settled = true;
		for (auto& file : entries_) {
			auto current = stat(file.path);
			if (current != file.built_from) {
				changed.push_back(file.path);
				if (current != file.last_seen) settled = false;
			}
			file.last_seen = std::move(current);
		}

		if (changed.empty() || !settled) return {};
		for (auto& file : entries_)
			file.built_from = file.last_seen;
		return changed;
	}

	bool watch_list::pending() const noexcept {
		return std::ranges::any_of(entries_, [](entry const& file) { return file.last_seen != file.built_from; });
	}

	std::vector<std::filesystem::path> watch_list::directories() const {
		std::vector<std::filesystem::path> result{};
		result.reserve(entries_.size());
		for (auto const& file : entries_) {
			auto dir = file.path.parent_path();
			result.push_back(dir.empty() ? std::filesystem::path{"."} : std::move(dir));
		}
		std::ranges::sort(result);
		auto const [first, last] = std::ranges::unique(result);
		result.erase(first, last);
		return result;
	}

	watcher::watcher(callback on_change,
	                 std::chrono::milliseconds interval,
	                 watch_list::stat_function stat,
	                 watch_backend backend)
	    : on_change_{std::move(on_change)}
	    , interval_{interval}
	    , stat_{std::move(stat)}
	    , backend_{backend}
	    , notifier_{std::make_unique<detail::notifier>()}
	    , thread_{[this](std::stop_token token) { loop(std::move(token)); }} {}

	watcher::watcher(quick_callback on_change,
	                 std::chrono::milliseconds interval,
	                 watch_list::stat_function stat,
	                 watch_backend backend)
	    : watcher{[cb = std::move(on_change)](std::span<std::filesystem::path const> const&) { cb(); }, interval,
	              std::move(stat), backend} {}

	watcher::~watcher() { shutdown(); }

	void watcher::watch(std::vector<io::source_file> files, watch_list::mode how) {
		{
			std::lock_guard lock{mutex_};
			if (thread_.get_stop_token().stop_requested()) return;
			queue_.push_back({.files = std::move(files), .how = how});
		}
		notifier_->wake();
	}

	void watcher::shutdown() {
		thread_.request_stop();
		notifier_->wake();
		if (thread_.joinable()) thread_.join();
	}

	void watcher::loop(std::stop_token token) {
		using clock = std::chrono::steady_clock;

		watch_list files{};
		std::vector<std::filesystem::path> directories{};
		bool listening = false;
		auto next_check = clock::now() + interval_;
		while (true) {
			// returns on a new list, on a change, at the time of the next
			// check, or when stopped
			auto const reason = notifier_->wait(next_check);
			if (token.stop_requested()) return;

			std::vector<message> messages{};
			{
				std::lock_guard lock{mutex_};
				std::swap(messages, queue_);
			}

			for (auto& next : messages) {
				if (token.stop_requested()) return;
				files.update(std::move(next.files), next.how);
			}

			if (!messages.empty() && backend_ == watch_backend::native) {
				auto next = files.directories();
				if (next != directories || !listening) {
					directories = std::move(next);
					listening = notifier_->listen(directories);
				}
			}

			auto const now = clock::now();
			if (listening && !notifier_->listening()) {
				// the system stopped telling; polling from now on, until
				// the next list
				listening = false;
				next_check = std::min(next_check, now + interval_);
			}

			// a reported change is checked at once, as the start of its
			// settling; a new list does not bring the check closer: the
			// changes settle over a whole interval
			if (reason == detail::wake_reason::changed) next_check = now;
			if (now < next_check) continue;

			auto const changed = files.check(stat_);
			auto const idle = listening && !files.pending();
			next_check = now + (idle ? std::chrono::milliseconds{listening_interval} : interval_);
			if (!changed.empty() && !token.stop_requested()) on_change_(changed);
		}
	}
}  // namespace pyxel
