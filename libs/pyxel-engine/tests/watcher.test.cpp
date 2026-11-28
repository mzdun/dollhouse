// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gtest/gtest.h>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <map>
#include <mutex>
#include <optional>
#include <pyxel/watcher.hpp>
#include <semaphore>
#include <thread>
#include <utility>
#include <vector>

namespace pyxel::testing {
	using namespace std::literals;
	using mode = watch_list::mode;

	namespace {
		io::file_stats version(std::uintmax_t size) { return {.modified = {}, .size = size}; }

		// a made-up file system, safe to change while a watcher looks at it
		class fake_files {
		public:
			void set(std::filesystem::path const& path, std::optional<io::file_stats> stats) {
				std::lock_guard lock{mutex_};
				if (stats)
					files_[path] = *stats;
				else
					files_.erase(path);
			}

			std::optional<io::file_stats> operator()(std::filesystem::path const& path) {
				std::lock_guard lock{mutex_};
				auto const it = files_.find(path);
				if (it == files_.end()) return std::nullopt;
				return it->second;
			}

			io::source_file source(std::filesystem::path const& path) {
				auto stats = (*this)(path);
				return {.path = path, .exists = stats.has_value(), .stats = stats};
			}

			watch_list::stat_function stat() {
				return [this](std::filesystem::path const& path) { return (*this)(path); };
			}

		private:
			std::mutex mutex_{};
			std::map<std::filesystem::path, io::file_stats> files_{};
		};
	}  // namespace

	TEST(watch_list, quiet_without_changes) {
		fake_files fs{};
		fs.set("door.gltf", version(1));
		watch_list list{};
		list.update({fs.source("door.gltf")}, mode::replace);

		for (int i = 0; i < 3; ++i)
			EXPECT_FALSE(list.check(fs.stat()));
	}

	TEST(watch_list, reports_a_change_once_it_settles) {
		fake_files fs{};
		fs.set("door.gltf", version(1));
		watch_list list{};
		list.update({fs.source("door.gltf")}, mode::replace);

		fs.set("door.gltf", version(2));
		EXPECT_FALSE(list.check(fs.stat()));  // changed just now
		EXPECT_TRUE(list.check(fs.stat()));   // the same one check later
		EXPECT_FALSE(list.check(fs.stat()));  // reported already
	}

	TEST(watch_list, waits_for_every_changed_file) {
		fake_files fs{};
		fs.set("door.gltf", version(1));
		fs.set("door.bin", version(10));
		watch_list list{};
		list.update({fs.source("door.gltf"), fs.source("door.bin")}, mode::replace);

		// the exporter writes the .gltf first, the .bin after it, in parts
		fs.set("door.gltf", version(2));
		EXPECT_FALSE(list.check(fs.stat()));
		fs.set("door.bin", version(5));
		EXPECT_FALSE(list.check(fs.stat()));
		fs.set("door.bin", version(20));
		EXPECT_FALSE(list.check(fs.stat()));
		EXPECT_TRUE(list.check(fs.stat()));
	}

	TEST(watch_list, compares_against_the_version_read) {
		// the model was read before the save; the list comes after it (see
		// Missed changes in docs/threads.md)
		fake_files fs{};
		fs.set("door.gltf", version(1));
		auto const read = fs.source("door.gltf");
		fs.set("door.gltf", version(2));

		watch_list list{};
		list.update({read}, mode::replace);
		EXPECT_FALSE(list.check(fs.stat()));
		EXPECT_TRUE(list.check(fs.stat()));
	}

	TEST(watch_list, reports_a_missing_file_showing_up) {
		fake_files fs{};
		fs.set("lamp.obj", version(1));
		watch_list list{};
		list.update({fs.source("lamp.obj"), fs.source("lamp.mtl")}, mode::replace);
		EXPECT_FALSE(list.check(fs.stat()));

		fs.set("lamp.mtl", version(3));
		EXPECT_FALSE(list.check(fs.stat()));
		EXPECT_TRUE(list.check(fs.stat()));
	}

	TEST(watch_list, reports_a_file_gone) {
		fake_files fs{};
		fs.set("lamp.obj", version(1));
		fs.set("lamp.mtl", version(3));
		watch_list list{};
		list.update({fs.source("lamp.obj"), fs.source("lamp.mtl")}, mode::replace);

		fs.set("lamp.mtl", std::nullopt);
		EXPECT_FALSE(list.check(fs.stat()));
		EXPECT_TRUE(list.check(fs.stat()));
	}

	TEST(watch_list, a_change_undone_is_no_change) {
		fake_files fs{};
		fs.set("door.gltf", version(1));
		watch_list list{};
		list.update({fs.source("door.gltf")}, mode::replace);

		fs.set("door.gltf", version(2));
		EXPECT_FALSE(list.check(fs.stat()));
		fs.set("door.gltf", version(1));
		EXPECT_FALSE(list.check(fs.stat()));
		EXPECT_FALSE(list.check(fs.stat()));
	}

	TEST(watch_list, replace_drops_the_old_files) {
		fake_files fs{};
		fs.set("door.gltf", version(1));
		fs.set("door.bin", version(10));
		watch_list list{};
		list.update({fs.source("door.gltf"), fs.source("door.bin")}, mode::replace);
		list.update({fs.source("door.gltf")}, mode::replace);

		fs.set("door.bin", version(20));
		EXPECT_FALSE(list.check(fs.stat()));
		EXPECT_FALSE(list.check(fs.stat()));
	}

	TEST(watch_list, append_keeps_the_old_files) {
		fake_files fs{};
		fs.set("door.gltf", version(1));
		fs.set("door.bin", version(10));
		watch_list list{};
		list.update({fs.source("door.gltf"), fs.source("door.bin")}, mode::replace);

		// a failed import read a newer, broken .gltf and stopped
		fs.set("door.gltf", version(2));
		list.update({fs.source("door.gltf")}, mode::append);
		EXPECT_FALSE(list.check(fs.stat()));  // the failed import saw this one

		fs.set("door.bin", version(20));
		EXPECT_FALSE(list.check(fs.stat()));
		EXPECT_TRUE(list.check(fs.stat()));
	}

	TEST(watcher, calls_back_after_a_change) {
		fake_files fs{};
		fs.set("door.gltf", version(1));
		std::counting_semaphore<> changed{0};
		watcher watch{[&] { changed.release(); }, 1ms, fs.stat()};
		watch.watch({fs.source("door.gltf")}, mode::replace);

		EXPECT_FALSE(changed.try_acquire_for(50ms));
		fs.set("door.gltf", version(2));
		EXPECT_TRUE(changed.try_acquire_for(5s));
		EXPECT_FALSE(changed.try_acquire_for(50ms));  // once per change
	}

	TEST(watcher, quiet_without_a_list) {
		std::atomic<int> calls{0};
		std::atomic<int> stats{0};
		{
			watcher watch{[&] { ++calls; }, 1ms,
			              [&](std::filesystem::path const&) -> std::optional<io::file_stats> {
				              ++stats;
				              return std::nullopt;
			              }};
			std::this_thread::sleep_for(20ms);
		}
		EXPECT_EQ(calls, 0);
		EXPECT_EQ(stats, 0);
	}

	TEST(watcher, shutdown_stops_the_callbacks) {
		fake_files fs{};
		fs.set("door.gltf", version(1));
		std::atomic<int> calls{0};
		watcher watch{[&] { ++calls; }, 1ms, fs.stat()};
		watch.watch({fs.source("door.gltf")}, mode::replace);
		watch.shutdown();

		fs.set("door.gltf", version(2));
		watch.watch({fs.source("door.gltf")}, mode::replace);  // does nothing
		std::this_thread::sleep_for(20ms);
		watch.shutdown();
		EXPECT_EQ(calls, 0);
	}
}  // namespace pyxel::testing
