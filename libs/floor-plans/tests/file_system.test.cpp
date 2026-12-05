// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gtest/gtest.h>
#include <chrono>
#include <fstream>
#include <plans/file_system.hpp>
#include <plans/project.hpp>
#include <string>
#include <utility>
#include <vector>

namespace plans::testing {
	namespace {
		// a directory of its own for each test, removed afterwards
		class disk : public ::testing::Test {
		protected:
			void SetUp() override {
				auto const* info = ::testing::UnitTest::GetInstance()->current_test_info();
				auto const stamp = std::chrono::steady_clock::now().time_since_epoch().count();
				dir_ = std::filesystem::temp_directory_path() / std::format("floor-plans-{}-{}", info->name(), stamp);
				std::filesystem::create_directories(dir_);
			}

			void TearDown() override {
				std::error_code ec{};
				std::filesystem::remove_all(dir_, ec);
			}

			void write(std::filesystem::path const& relative, std::string_view text) const {
				auto const path = dir_ / relative;
				std::filesystem::create_directories(path.parent_path());
				std::ofstream{path, std::ios::binary} << text;
			}

			// a system of Windows or macOS, finding a name in any case
			bool ignores_case() const {
				write("probe.txt", "");
				std::error_code ec{};
				return std::filesystem::exists(dir_ / "PROBE.txt", ec);
			}

			// as the file list names it
			std::filesystem::path listed(std::filesystem::path const& relative) const {
				return std::filesystem::weakly_canonical(dir_ / relative);
			}

			std::filesystem::path dir_{};
		};
	}  // namespace

	TEST(memory_file_system, read) {
		memory_file_system files{};
		files.add("p/a.yaml", "a").add_unreadable("p/b.yaml");

		EXPECT_EQ(read_status::found, files.read("p/./a.yaml").status);
		EXPECT_EQ("a", files.read("p", "x/../a.yaml").text);
		EXPECT_EQ(read_status::unreadable, files.read("p/b.yaml").status);
		EXPECT_EQ(read_status::unreadable, files.read("p", "b.yaml").status);
		EXPECT_EQ(read_status::missing, files.read("p/c.yaml").status);
		EXPECT_EQ(read_status::missing, files.read("p", "A.yaml").status);
		EXPECT_EQ(read_status::missing, files.read("P/a.yaml").status);
	}

	TEST(memory_file_system, ignoring_case) {
		memory_file_system files{true};
		files.add("p/models/a.yaml", "a");

		// the root is taken as named
		EXPECT_EQ(read_status::found, files.read("P/models/A.yaml").status);
		EXPECT_EQ(read_status::missing, files.read("p/b.yaml").status);
		EXPECT_EQ(read_status::missing, files.read("p", "b.yaml").status);

		auto const result = files.read("p", "Models/a.yaml");
		EXPECT_EQ(read_status::other_case, result.status);
		EXPECT_EQ("Models", result.asked);
		EXPECT_EQ("models", result.actual);
	}

	TEST_F(disk, read) {
		write("a.yaml", "title: A\n");
		write("sub/b.yaml", "b");
		disk_file_system files{};

		auto const a = files.read(dir_ / "a.yaml");
		EXPECT_EQ(read_status::found, a.status);
		EXPECT_EQ("title: A\n", a.text);
		EXPECT_EQ("b", files.read(dir_, "sub/b.yaml").text);
		EXPECT_EQ("b", files.read(dir_ / "sub", "../sub/./b.yaml").text);
		EXPECT_EQ(read_status::missing, files.read(dir_ / "c.yaml").status);
		EXPECT_EQ(read_status::missing, files.read(dir_, "sub/c.yaml").status);
		EXPECT_EQ(read_status::missing, files.read(dir_, "other/c.yaml").status);
		EXPECT_EQ(read_status::unreadable, files.read(dir_ / "sub").status);
		EXPECT_EQ(read_status::unreadable, files.read(dir_, "sub").status);
	}

	TEST_F(disk, case_of_the_names) {
		write("Sub/b.yaml", "b");
		disk_file_system files{};

		auto const result = files.read(dir_, "sub/b.yaml");
		if (!ignores_case()) {
			EXPECT_EQ(read_status::missing, result.status);
			return;
		}
		EXPECT_EQ(read_status::other_case, result.status);
		EXPECT_EQ("sub", result.asked);
		EXPECT_EQ("Sub", result.actual);
		EXPECT_EQ(read_status::other_case, files.read(dir_, "Sub/B.yaml").status);
		EXPECT_EQ(read_status::found, files.read(dir_, "Sub/b.yaml").status);
	}

	TEST_F(disk, recording) {
		write("a.yaml", "title: A\n");
		write("sub/b.yaml", "b");
		disk_file_system disk{};
		pyxel::io::file_list list{};
		recording_file_system files{disk, list};

		EXPECT_EQ("title: A\n", files.read(dir_ / "a.yaml").text);
		auto const a = pyxel::io::stats_of(dir_ / "a.yaml");
		EXPECT_EQ("b", files.read(dir_, "sub/b.yaml").text);
		EXPECT_EQ(read_status::missing, files.read(dir_, "c.yaml").status);
		EXPECT_EQ(read_status::unreadable, files.read(dir_ / "sub").status);
		EXPECT_EQ("b", files.read(dir_ / "sub", "../sub/./b.yaml").text);

		// changed after the read: the list keeps the version read
		write("a.yaml", "title: changed\n");
		files.read(dir_ / "a.yaml");

		auto const result = std::move(list).take();
		ASSERT_EQ(4u, result.size());
		EXPECT_EQ(listed("a.yaml"), result[0].path);
		EXPECT_TRUE(result[0].exists);
		EXPECT_EQ(a, result[0].stats);
		EXPECT_NE(pyxel::io::stats_of(dir_ / "a.yaml"), result[0].stats);
		EXPECT_EQ(listed("sub/b.yaml"), result[1].path);
		EXPECT_TRUE(result[1].exists);
		EXPECT_EQ(pyxel::io::stats_of(dir_ / "sub/b.yaml"), result[1].stats);
		EXPECT_EQ(listed("c.yaml"), result[2].path);
		EXPECT_FALSE(result[2].exists);
		EXPECT_EQ(std::nullopt, result[2].stats);
		EXPECT_EQ(listed("sub"), result[3].path);
		EXPECT_FALSE(result[3].exists);  // a directory is no file to watch
	}

	TEST_F(disk, recording_a_project) {
		write("index.yaml", "include: [nodes/nodes.yaml, walls.yaml]\n");
		write("walls.yaml", "walls: [{name: W1}]\n");
		disk_file_system disk{};
		pyxel::io::file_list list{};
		recording_file_system files{disk, list};

		auto const project = read_project(files, dir_ / "index.yaml");
		EXPECT_TRUE(project.has_errors());  // nodes/nodes.yaml is missing

		auto const result = std::move(list).take();
		ASSERT_EQ(3u, result.size());
		EXPECT_EQ(listed("index.yaml"), result[0].path);
		EXPECT_TRUE(result[0].exists);
		EXPECT_EQ(listed("nodes/nodes.yaml"), result[1].path);
		EXPECT_FALSE(result[1].exists);
		EXPECT_EQ(listed("walls.yaml"), result[2].path);
		EXPECT_TRUE(result[2].exists);
	}
}  // namespace plans::testing
