// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gtest/gtest.h>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <optional>
#include <plans/root_file.hpp>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace plans::testing {
	namespace fs = std::filesystem;

	namespace {
		// a directory of real files, gone with the object
		struct temp_dir {
			fs::path path;

			explicit temp_dir(std::string_view name)
			    : path{fs::weakly_canonical(fs::temp_directory_path()) / "floor-plans-test" / name} {
				std::error_code ignored{};
				fs::remove_all(path, ignored);
				fs::create_directories(path);
			}
			~temp_dir() {
				std::error_code ignored{};
				fs::remove_all(path, ignored);
			}

			temp_dir(temp_dir const&) = delete;
			temp_dir& operator=(temp_dir const&) = delete;

			void touch(std::initializer_list<std::string_view> names) const {
				for (auto const name : names)
					std::ofstream{path / name, std::ios::binary} << "version: 1\n";
			}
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

	TEST(choose_root, hidden_file_is_not_a_house) {
		EXPECT_EQ(std::nullopt, choose_root(std::vector<std::string>{".house"}));
		EXPECT_EQ("flat.house", choose_root(std::vector<std::string>{".house", "flat.house"}));
	}

	TEST(root_file, file_is_its_own_root) {
		temp_dir const dir{"file"};
		dir.touch({"house.yaml", "index.yaml"});

		auto const root = root_file(dir.path / "house.yaml");
		ASSERT_TRUE(root) << root.error();
		EXPECT_EQ(*root, dir.path / "house.yaml");
	}

	TEST(root_file, file_of_any_name) {
		temp_dir const dir{"any-name"};
		dir.touch({"walls.txt"});

		auto const root = root_file(dir.path / "walls.txt");
		ASSERT_TRUE(root) << root.error();
		EXPECT_EQ(*root, dir.path / "walls.txt");
	}

	TEST(root_file, path_is_normalized) {
		temp_dir const dir{"normalized"};
		dir.touch({"index.yaml"});
		fs::create_directories(dir.path / "sub");

		auto const root = root_file(dir.path / "sub" / ".." / "." / "index.yaml");
		ASSERT_TRUE(root) << root.error();
		EXPECT_EQ(*root, dir.path / "index.yaml");
	}

	TEST(root_file, relative_path_is_absolute) {
		temp_dir const dir{"relative"};
		dir.touch({"index.yaml"});

		// the temp directory may be on another drive
		struct current_dir {
			fs::path previous{fs::current_path()};
			explicit current_dir(fs::path const& next) { fs::current_path(next); }
			~current_dir() {
				std::error_code ignored{};
				fs::current_path(previous, ignored);
			}
			current_dir(current_dir const&) = delete;
			current_dir& operator=(current_dir const&) = delete;
		};

		auto const root = [&] {
			current_dir const here{dir.path.parent_path()};
			return root_file(dir.path.filename());
		}();
		ASSERT_TRUE(root) << root.error();
		EXPECT_TRUE(root->is_absolute());
		EXPECT_EQ(*root, dir.path / "index.yaml");
	}

	TEST(root_file, only_house_file_first) {
		temp_dir const dir{"only-house"};
		dir.touch({"flat.house", "index.yaml", "index.json"});

		auto const root = root_file(dir.path);
		ASSERT_TRUE(root) << root.error();
		EXPECT_EQ(*root, dir.path / "flat.house");
	}

	TEST(root_file, index_house_among_house_files) {
		temp_dir const dir{"index-house"};
		dir.touch({"flat.house", "index.house", "index.yaml"});

		auto const root = root_file(dir.path);
		ASSERT_TRUE(root) << root.error();
		EXPECT_EQ(*root, dir.path / "index.house");
	}

	TEST(root_file, index_house_alone) {
		temp_dir const dir{"index-house-alone"};
		dir.touch({"index.house", "index.yaml"});

		auto const root = root_file(dir.path);
		ASSERT_TRUE(root) << root.error();
		EXPECT_EQ(*root, dir.path / "index.house");
	}

	TEST(root_file, index_yaml_among_house_files) {
		temp_dir const dir{"index-yaml"};
		dir.touch({"a.house", "b.house", "index.json", "index.yml", "index.yaml"});

		auto const root = root_file(dir.path);
		ASSERT_TRUE(root) << root.error();
		EXPECT_EQ(*root, dir.path / "index.yaml");
	}

	TEST(root_file, index_yml_before_json) {
		temp_dir const dir{"index-yml"};
		dir.touch({"index.json", "index.yml", "walls.yaml"});

		auto const root = root_file(dir.path);
		ASSERT_TRUE(root) << root.error();
		EXPECT_EQ(*root, dir.path / "index.yml");
	}

	TEST(root_file, index_json_last) {
		temp_dir const dir{"index-json"};
		dir.touch({"index.json", "walls.yaml"});

		auto const root = root_file(dir.path);
		ASSERT_TRUE(root) << root.error();
		EXPECT_EQ(*root, dir.path / "index.json");
	}

	TEST(root_file, names_are_case_sensitive) {
		temp_dir const dir{"case"};
		dir.touch({"Index.yaml", "flat.HOUSE"});

		auto const root = root_file(dir.path);
		ASSERT_FALSE(root) << *root;
		EXPECT_EQ(root.error(), "the directory has no .house file, and no index.yaml, index.yml or index.json");
	}

	TEST(root_file, directories_are_not_files) {
		temp_dir const dir{"directories"};
		fs::create_directories(dir.path / "flat.house");
		fs::create_directories(dir.path / "index.yaml");
		dir.touch({"index.json"});

		auto const root = root_file(dir.path);
		ASSERT_TRUE(root) << root.error();
		EXPECT_EQ(*root, dir.path / "index.json");
	}

	TEST(root_file, empty_directory) {
		temp_dir const dir{"empty"};

		auto const root = root_file(dir.path);
		ASSERT_FALSE(root) << *root;
		EXPECT_EQ(root.error(), "the directory has no .house file, and no index.yaml, index.yml or index.json");
	}

	TEST(root_file, many_house_files) {
		temp_dir const dir{"many"};
		dir.touch({"a.house", "b.house"});

		auto const root = root_file(dir.path);
		ASSERT_FALSE(root) << *root;
		EXPECT_EQ(
		    root.error(),
		    "the directory has more than one .house file, and no index.house, index.yaml, index.yml or index.json");
	}

	TEST(root_file, missing) {
		temp_dir const dir{"missing"};

		auto const root = root_file(dir.path / "nothing" / "here");
		ASSERT_FALSE(root) << *root;
		EXPECT_EQ(root.error(), "the project does not exist");
	}

	TEST(root_file, name_too_long) {
		temp_dir const dir{"too-long"};

		auto const root = root_file(dir.path / std::string(1000, 'a'));
		ASSERT_FALSE(root) << *root;
		EXPECT_EQ(root.error(), "the project does not exist");
	}

#ifdef __linux__
	TEST(root_file, neither_a_file_nor_a_directory) {
		auto const root = root_file("/dev/null");
		ASSERT_FALSE(root) << *root;
		EXPECT_EQ(root.error(), "the project needs to be a file or a directory");
	}
#endif
}  // namespace plans::testing
