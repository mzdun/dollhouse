// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gtest/gtest.h>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <optional>
#include <pyxel/watcher.hpp>
#include <semaphore>
#include <span>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

namespace pyxel::testing {
	using namespace std::literals;
	using mode = watch_list::mode;
	using paths = std::vector<std::filesystem::path>;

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

		// a directory of real files, gone with the object
		struct temp_dir {
			std::filesystem::path path;

			explicit temp_dir(std::string_view name) : path{std::filesystem::temp_directory_path() / name} {
				std::error_code ignored{};
				std::filesystem::remove_all(path, ignored);
				std::filesystem::create_directories(path);
			}
			~temp_dir() {
				std::error_code ignored{};
				std::filesystem::remove_all(path, ignored);
			}

			std::filesystem::path write(std::string_view name, std::string_view text) const {
				auto const file = path / name;
				std::ofstream{file, std::ios::binary} << text;
				return file;
			}

			// moves a file over another, as most editors save; on Windows, a
			// scanner may still have the new file open, so, like the editors,
			// tries again a few times
			static void move_over(std::filesystem::path const& from, std::filesystem::path const& to) {
				static constexpr int tries = 10;
				for (int attempt = 1;; ++attempt) {
					std::error_code ec{};
					std::filesystem::rename(from, to, ec);
					if (!ec) return;
					if (attempt == tries || ec != std::errc::permission_denied)
						throw std::filesystem::filesystem_error{"rename", from, to, ec};
					std::this_thread::sleep_for(50ms);
				}
			}

			static io::source_file source(std::filesystem::path const& file) {
				auto stats = io::stats_of(file);
				return {.path = file, .exists = stats.has_value(), .stats = stats};
			}
		};
	}  // namespace

	TEST(watch_list, quiet_without_changes) {
		fake_files fs{};
		fs.set("door.gltf", version(1));
		watch_list list{};
		list.update({fs.source("door.gltf")}, mode::replace);

		for (int i = 0; i < 3; ++i)
			EXPECT_TRUE(list.check(fs.stat()).empty());
	}

	TEST(watch_list, reports_a_change_once_it_settles) {
		fake_files fs{};
		fs.set("door.gltf", version(1));
		watch_list list{};
		list.update({fs.source("door.gltf")}, mode::replace);

		fs.set("door.gltf", version(2));
		EXPECT_TRUE(list.check(fs.stat()).empty());            // changed just now
		EXPECT_EQ(paths{"door.gltf"}, list.check(fs.stat()));  // the same one check later
		EXPECT_TRUE(list.check(fs.stat()).empty());            // reported already
	}

	TEST(watch_list, waits_for_every_changed_file) {
		fake_files fs{};
		fs.set("door.gltf", version(1));
		fs.set("door.bin", version(10));
		watch_list list{};
		list.update({fs.source("door.gltf"), fs.source("door.bin")}, mode::replace);

		// the exporter writes the .gltf first, the .bin after it, in parts
		fs.set("door.gltf", version(2));
		EXPECT_TRUE(list.check(fs.stat()).empty());
		fs.set("door.bin", version(5));
		EXPECT_TRUE(list.check(fs.stat()).empty());
		fs.set("door.bin", version(20));
		EXPECT_TRUE(list.check(fs.stat()).empty());
		EXPECT_EQ((paths{"door.gltf", "door.bin"}), list.check(fs.stat()));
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
		EXPECT_TRUE(list.check(fs.stat()).empty());
		EXPECT_EQ(paths{"door.gltf"}, list.check(fs.stat()));
	}

	TEST(watch_list, reports_a_missing_file_showing_up) {
		fake_files fs{};
		fs.set("lamp.obj", version(1));
		watch_list list{};
		list.update({fs.source("lamp.obj"), fs.source("lamp.mtl")}, mode::replace);
		EXPECT_TRUE(list.check(fs.stat()).empty());

		fs.set("lamp.mtl", version(3));
		EXPECT_TRUE(list.check(fs.stat()).empty());
		EXPECT_EQ(paths{"lamp.mtl"}, list.check(fs.stat()));
	}

	TEST(watch_list, reports_a_file_gone) {
		fake_files fs{};
		fs.set("lamp.obj", version(1));
		fs.set("lamp.mtl", version(3));
		watch_list list{};
		list.update({fs.source("lamp.obj"), fs.source("lamp.mtl")}, mode::replace);

		fs.set("lamp.mtl", std::nullopt);
		EXPECT_TRUE(list.check(fs.stat()).empty());
		EXPECT_EQ(paths{"lamp.mtl"}, list.check(fs.stat()));
	}

	TEST(watch_list, a_change_undone_is_no_change) {
		fake_files fs{};
		fs.set("door.gltf", version(1));
		watch_list list{};
		list.update({fs.source("door.gltf")}, mode::replace);

		fs.set("door.gltf", version(2));
		EXPECT_TRUE(list.check(fs.stat()).empty());
		fs.set("door.gltf", version(1));
		EXPECT_TRUE(list.check(fs.stat()).empty());
		EXPECT_TRUE(list.check(fs.stat()).empty());
	}

	TEST(watch_list, replace_drops_the_old_files) {
		fake_files fs{};
		fs.set("door.gltf", version(1));
		fs.set("door.bin", version(10));
		watch_list list{};
		list.update({fs.source("door.gltf"), fs.source("door.bin")}, mode::replace);
		list.update({fs.source("door.gltf")}, mode::replace);

		fs.set("door.bin", version(20));
		EXPECT_TRUE(list.check(fs.stat()).empty());
		EXPECT_TRUE(list.check(fs.stat()).empty());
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
		EXPECT_TRUE(list.check(fs.stat()).empty());  // the failed import saw this one

		fs.set("door.bin", version(20));
		EXPECT_TRUE(list.check(fs.stat()).empty());
		EXPECT_EQ(paths{"door.bin"}, list.check(fs.stat()));  // not the .gltf read already
	}

	TEST(watcher, calls_back_after_a_change) {
		fake_files fs{};
		fs.set("door.gltf", version(1));
		std::counting_semaphore<> changed{0};
		watcher watch{[&] { changed.release(); }, 1ms, fs.stat(), watch_backend::polling};
		watch.watch({fs.source("door.gltf")}, mode::replace);

		EXPECT_FALSE(changed.try_acquire_for(50ms));
		fs.set("door.gltf", version(2));
		EXPECT_TRUE(changed.try_acquire_for(5s));
		EXPECT_FALSE(changed.try_acquire_for(50ms));  // once per change
	}

	TEST(watcher, calls_back_with_the_changed_files) {
		fake_files fs{};
		fs.set("door.gltf", version(1));
		fs.set("door.bin", version(10));
		std::counting_semaphore<> changed{0};
		paths reported{};
		watcher watch{[&](std::span<std::filesystem::path const> const& files) {
			              reported.assign(files.begin(), files.end());
			              changed.release();
		              },
		              1ms, fs.stat(), watch_backend::polling};
		watch.watch({fs.source("door.gltf"), fs.source("door.bin")}, mode::replace);

		fs.set("door.bin", version(20));
		ASSERT_TRUE(changed.try_acquire_for(5s));
		watch.shutdown();
		EXPECT_EQ(paths{"door.bin"}, reported);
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
		watcher watch{[&] { ++calls; }, 1ms, fs.stat(), watch_backend::polling};
		watch.watch({fs.source("door.gltf")}, mode::replace);
		watch.shutdown();

		fs.set("door.gltf", version(2));
		watch.watch({fs.source("door.gltf")}, mode::replace);  // does nothing
		std::this_thread::sleep_for(20ms);
		watch.shutdown();
		EXPECT_EQ(calls, 0);
	}

	TEST(watch_list, pending_until_the_change_settles) {
		fake_files fs{};
		fs.set("door.gltf", version(1));
		watch_list list{};
		list.update({fs.source("door.gltf")}, mode::replace);
		EXPECT_FALSE(list.pending());

		fs.set("door.gltf", version(2));
		EXPECT_TRUE(list.check(fs.stat()).empty());
		EXPECT_TRUE(list.pending());
		EXPECT_EQ(paths{"door.gltf"}, list.check(fs.stat()));
		EXPECT_FALSE(list.pending());
	}

	TEST(watch_list, directories) {
		fake_files fs{};
		watch_list list{};
		EXPECT_TRUE(list.directories().empty());

		auto const models = std::filesystem::path{"models"};
		list.update({fs.source(models / "door.gltf"), fs.source(models / "door.bin"),
		             fs.source(models / "textures" / "wood.png"), fs.source("lamp.glb")},
		            mode::replace);
		EXPECT_EQ((std::vector<std::filesystem::path>{".", models, models / "textures"}), list.directories());
	}

	TEST(watcher, native_backend_hears_a_write) {
		temp_dir dir{"pyxel-watcher-write-test"};
		auto const model = dir.write("door.gltf", "{}");
		std::counting_semaphore<> changed{0};
		watcher watch{[&] { changed.release(); }, 20ms};
		watch.watch({temp_dir::source(model)}, mode::replace);

		// past the first check; from here on, the system tells about the
		// changes (or the watcher polls, where it cannot)
		EXPECT_FALSE(changed.try_acquire_for(200ms));
		dir.write("door.gltf", "{\"asset\":{}}");
		// well before the check, which comes every listening_interval
		EXPECT_TRUE(changed.try_acquire_for(2s));
		EXPECT_FALSE(changed.try_acquire_for(200ms));  // once per change

		// a file of another model in the same directory
		dir.write("lamp.gltf", "{}");
		EXPECT_FALSE(changed.try_acquire_for(200ms));
	}

	TEST(watcher, native_backend_hears_a_file_moved_over) {
		temp_dir dir{"pyxel-watcher-rename-test"};
		auto const model = dir.write("door.gltf", "{}");
		std::counting_semaphore<> changed{0};
		watcher watch{[&] { changed.release(); }, 20ms};
		watch.watch({temp_dir::source(model)}, mode::replace);
		EXPECT_FALSE(changed.try_acquire_for(200ms));

		auto const saved = dir.write("door.gltf.tmp", "{\"asset\":{}}");
		temp_dir::move_over(saved, model);
		EXPECT_TRUE(changed.try_acquire_for(2s));
	}

	TEST(watcher, native_backend_hears_a_missing_file_showing_up) {
		temp_dir dir{"pyxel-watcher-missing-test"};
		auto const texture = dir.path / "wood.png";
		std::counting_semaphore<> changed{0};
		watcher watch{[&] { changed.release(); }, 20ms};
		watch.watch({temp_dir::source(texture)}, mode::replace);
		EXPECT_FALSE(changed.try_acquire_for(200ms));

		dir.write("wood.png", "png");
		EXPECT_TRUE(changed.try_acquire_for(2s));
	}

	TEST(watcher, native_backend_polls_a_missing_directory) {
		temp_dir dir{"pyxel-watcher-no-dir-test"};
		auto const texture = dir.path / "textures" / "wood.png";
		std::counting_semaphore<> changed{0};
		watcher watch{[&] { changed.release(); }, 20ms};
		watch.watch({temp_dir::source(texture)}, mode::replace);
		EXPECT_FALSE(changed.try_acquire_for(200ms));

		std::filesystem::create_directories(texture.parent_path());
		dir.write("textures/wood.png", "png");
		EXPECT_TRUE(changed.try_acquire_for(2s));
	}

	TEST(watcher, native_backend_polls_after_its_directory_is_gone) {
		temp_dir dir{"pyxel-watcher-dir-gone-test"};
		std::filesystem::create_directories(dir.path / "textures");
		auto const texture = dir.write("textures/wood.png", "png");
		std::counting_semaphore<> changed{0};
		watcher watch{[&] { changed.release(); }, 20ms};
		watch.watch({temp_dir::source(texture)}, mode::replace);
		EXPECT_FALSE(changed.try_acquire_for(200ms));

		// the system stops telling about the directory removed
		std::filesystem::remove_all(texture.parent_path());
		EXPECT_TRUE(changed.try_acquire_for(2s));

		// the watcher polls, as nothing listens there anymore
		std::filesystem::create_directories(texture.parent_path());
		dir.write("textures/wood.png", "png");
		EXPECT_TRUE(changed.try_acquire_for(2s));
	}
}  // namespace pyxel::testing
