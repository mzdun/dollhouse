// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gtest/gtest.h>
#include <chrono>
#include <fstream>
#include <plans/file_system.hpp>
#include <string>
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

			std::filesystem::path dir_{};
		};
	}  // namespace

	TEST(choose_root, single_house_file) {
		std::vector<std::string> const names{"walls.yaml", "moi107.house", "index.yaml"};
		EXPECT_EQ("moi107.house", choose_root(names));
	}

	TEST(choose_root, index_files_in_order) {
		EXPECT_EQ("index.house", choose_root(std::vector<std::string>{"a.house", "index.house", "index.yaml"}));
		EXPECT_EQ("index.yaml", choose_root(std::vector<std::string>{"a.house", "b.house", "index.yaml"}));
		EXPECT_EQ("index.yml", choose_root(std::vector<std::string>{"index.json", "index.yml"}));
		EXPECT_EQ("index.json", choose_root(std::vector<std::string>{"index.json", "walls.yaml"}));
	}

	TEST(choose_root, none) {
		EXPECT_EQ(std::nullopt, choose_root(std::vector<std::string>{}));
		EXPECT_EQ(std::nullopt, choose_root(std::vector<std::string>{"a.house", "b.house", "walls.yaml"}));
		// names are case-sensitive
		EXPECT_EQ(std::nullopt, choose_root(std::vector<std::string>{"Index.yaml"}));
	}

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

	TEST_F(disk, find_root) {
		EXPECT_EQ(std::nullopt, find_root(dir_));
		EXPECT_EQ(std::nullopt, find_root(dir_ / "missing"));

		write("index.yaml", "");
		EXPECT_EQ(dir_ / "index.yaml", find_root(dir_));
		write("flat.house", "");
		// a directory is not a file
		std::filesystem::create_directories(dir_ / "other.house");
		EXPECT_EQ(dir_ / "flat.house", find_root(dir_));
		EXPECT_EQ(std::nullopt, find_root(dir_ / "index.yaml"));
	}
}  // namespace plans::testing
