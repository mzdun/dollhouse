// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include "sources.hpp"
#include <gtest/gtest.h>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace pyxel::io::sources::testing {
	TEST(percent_decoded, decodes_escapes) {
		EXPECT_EQ(percent_decoded("base%20color.png"), "base color.png");
		EXPECT_EQ(percent_decoded("%7e%7E"), "~~");
		EXPECT_EQ(percent_decoded("%C5%BC%C3%B3%C5%82w.png"), "\xC5\xBC\xC3\xB3\xC5\x82w.png");
	}

	TEST(percent_decoded, keeps_broken_escapes) {
		EXPECT_EQ(percent_decoded("100%"), "100%");
		EXPECT_EQ(percent_decoded("%2"), "%2");
		EXPECT_EQ(percent_decoded("%zz%2g"), "%zz%2g");
		EXPECT_EQ(percent_decoded("%%41"), "%A");
	}

	TEST(file_list, keeps_each_file_once_in_order) {
		auto const dir = std::filesystem::temp_directory_path();
		file_list files{};
		files.add(dir / "b.bin", false);
		files.add(dir / "a.gltf", true);
		files.add(dir / "sub" / ".." / "b.bin", true);
		files.add(dir / "a.gltf", false);
		files.add_u8(nullptr, true);
		files.add_u8("", true);

		auto const result = std::move(files).take();
		ASSERT_EQ(result.size(), 2u);
		EXPECT_EQ(result[0].path.filename(), "b.bin");
		EXPECT_TRUE(result[0].exists);  // found the second time
		EXPECT_EQ(result[1].path.filename(), "a.gltf");
		EXPECT_TRUE(result[1].exists);  // found once stays found
		EXPECT_TRUE(result[0].path.is_absolute());
		EXPECT_EQ(result[0].stats, std::nullopt);  // there is no such file
	}

	TEST(file_list, keeps_a_name_too_long_to_resolve) {
		auto const dir = std::filesystem::temp_directory_path();
		auto const name = std::string(1000, 'a');
		file_list files{};
		files.add(dir / name, false);

		auto const result = std::move(files).take();
		ASSERT_EQ(result.size(), 1u);
		// MSVC resolves the existing prefix anyway, expanding 8.3 names
		// (C:\Users\RUNNER~1), so compare the directory, not its spelling
		EXPECT_TRUE(result[0].path.is_absolute());
		EXPECT_EQ(result[0].path.filename(), name);
		EXPECT_TRUE(std::filesystem::equivalent(result[0].path.parent_path(), dir));
		EXPECT_FALSE(result[0].exists);
	}

	TEST(recording_io_system, compares_paths_as_the_disk_does) {
		file_list files{};
		recording_io_system io{files};
		auto const dir = std::filesystem::temp_directory_path();
		auto const one = (dir / "a.gltf").string();
		auto const other = (dir / "b.gltf").string();
		EXPECT_TRUE(io.ComparePaths(one.c_str(), one.c_str()));
		EXPECT_FALSE(io.ComparePaths(one.c_str(), other.c_str()));
	}

	TEST(stats_of, follows_the_file) {
		auto const path = std::filesystem::temp_directory_path() / "pyxel-io-test-stats_of.txt";
		std::filesystem::remove(path);
		EXPECT_EQ(stats_of(path), std::nullopt);
		EXPECT_EQ(stats_of(path.parent_path()), std::nullopt);  // not a regular file

		std::ofstream{path} << "four";
		auto const first = stats_of(path);
		ASSERT_TRUE(first);
		EXPECT_EQ(first->size, 4u);
		EXPECT_EQ(first->modified, std::filesystem::last_write_time(path));

		std::ofstream{path} << "longer";
		EXPECT_NE(stats_of(path), first);
		std::filesystem::remove(path);
	}

	TEST(file_list, keeps_the_stats_of_the_first_read) {
		auto const path = std::filesystem::temp_directory_path() / "pyxel-io-test-first-read.txt";
		std::filesystem::remove(path);
		file_list files{};
		files.add(path, false);
		std::ofstream{path} << "one";
		files.add(path, true);  // found: the stats are taken now
		auto const read = stats_of(path);
		std::ofstream{path} << "changed";
		files.add(path, true);  // read again: the first stats stay

		auto const result = std::move(files).take();
		ASSERT_EQ(result.size(), 1u);
		EXPECT_TRUE(result[0].exists);
		EXPECT_EQ(result[0].stats, read);
		std::filesystem::remove(path);
	}

	TEST(file_list, keeps_the_stats_given) {
		auto const dir = std::filesystem::temp_directory_path();
		auto const first = file_stats{.modified = std::filesystem::file_time_type{std::chrono::seconds{10}}, .size = 3};
		auto const second =
		    file_stats{.modified = std::filesystem::file_time_type{std::chrono::seconds{20}}, .size = 7};
		file_list files{};
		files.add(dir / "missing.yaml", std::nullopt);
		files.add(dir / "found.yaml", first);
		files.add(dir / "sub" / ".." / "missing.yaml", second);  // found the second time
		files.add(dir / "found.yaml", second);                   // the first read stays
		files.add(dir / "found.yaml", std::nullopt);             // found once stays found

		auto const result = std::move(files).take();
		ASSERT_EQ(result.size(), 2u);
		EXPECT_EQ(result[0].path.filename(), "missing.yaml");
		EXPECT_TRUE(result[0].path.is_absolute());
		EXPECT_TRUE(result[0].exists);
		EXPECT_EQ(result[0].stats, second);
		EXPECT_EQ(result[1].path.filename(), "found.yaml");
		EXPECT_TRUE(result[1].exists);
		EXPECT_EQ(result[1].stats, first);
	}
}  // namespace pyxel::io::sources::testing
