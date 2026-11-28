// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <algorithm>
#include <pyxel/watcher.hpp>
#include <utility>
#include <vector>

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

	bool watch_list::check(stat_function const& stat) {
		bool changed = false;
		bool settled = true;
		for (auto& file : entries_) {
			auto current = stat(file.path);
			if (current != file.built_from) {
				changed = true;
				if (current != file.last_seen) settled = false;
			}
			file.last_seen = std::move(current);
		}

		if (!changed || !settled) return false;
		for (auto& file : entries_)
			file.built_from = file.last_seen;
		return true;
	}

	watcher::watcher(callback on_change, std::chrono::milliseconds interval, watch_list::stat_function stat)
	    : on_change_{std::move(on_change)}
	    , interval_{interval}
	    , stat_{std::move(stat)}
	    , thread_{[this](std::stop_token token) { loop(std::move(token)); }} {}

	watcher::~watcher() { shutdown(); }

	void watcher::watch(std::vector<io::source_file> files, watch_list::mode how) {
		{
			std::lock_guard lock{mutex_};
			if (thread_.get_stop_token().stop_requested()) return;
			queue_.push_back({.files = std::move(files), .how = how});
		}
		wakeup_.notify_one();
	}

	void watcher::shutdown() {
		thread_.request_stop();
		if (thread_.joinable()) thread_.join();
	}

	void watcher::loop(std::stop_token token) {
		watch_list files{};
		auto next_check = std::chrono::steady_clock::now() + interval_;
		while (true) {
			std::vector<message> messages{};
			{
				std::unique_lock lock{mutex_};
				// returns on a new list, at the time of the next check, or
				// when stopped
				wakeup_.wait_until(lock, token, next_check, [this] { return !queue_.empty(); });
				if (token.stop_requested()) return;
				std::swap(messages, queue_);
			}

			for (auto& next : messages) {
				if (token.stop_requested()) return;
				files.update(std::move(next.files), next.how);
			}

			// a new list does not bring the check closer: the changes
			// settle over a whole interval
			auto const now = std::chrono::steady_clock::now();
			if (now < next_check) continue;
			next_check = now + interval_;

			if (files.empty()) continue;
			if (files.check(stat_) && !token.stop_requested()) on_change_();
		}
	}
}  // namespace pyxel
