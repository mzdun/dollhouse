// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include "memory_io.hpp"
#include <assimp/DefaultIOSystem.h>
#include <gtest/gtest.h>
#include <filesystem>
#include <format>
#include <pyxel/base/str.hpp>
#include <string>
#include <string_view>
#include <vector>

namespace pyxel::io::testing {
	namespace {
		std::filesystem::path temp_dir() {
			auto const* info = ::testing::UnitTest::GetInstance()->current_test_info();
			auto dir =
			    std::filesystem::temp_directory_path() / "pyxel-io-test" / info->test_suite_name() / info->name();
			std::filesystem::remove_all(dir);
			std::filesystem::create_directories(dir);
			return dir;
		}

		std::string u8(std::filesystem::path const& path) { return std::string{as_str(path.u8string())}; }

		void write(Assimp::IOStream& stream, std::string_view text) {
			EXPECT_EQ(stream.Write(text.data(), 1, text.size()), text.size());
		}
	}  // namespace

	TEST(memory_stream, writes_where_it_was_moved_to) {
		std::string data{"left over"};
		gltf2::memory_stream stream{data};
		EXPECT_TRUE(data.empty());

		write(stream, "hello, world");
		EXPECT_EQ(data, "hello, world");
		EXPECT_EQ(stream.Tell(), 12u);
		EXPECT_EQ(stream.FileSize(), 12u);

		EXPECT_EQ(stream.Seek(7, aiOrigin_SET), aiReturn_SUCCESS);
		write(stream, "W");
		EXPECT_EQ(stream.Seek(3, aiOrigin_CUR), aiReturn_SUCCESS);
		write(stream, "D");
		EXPECT_EQ(stream.Seek(0, aiOrigin_END), aiReturn_SUCCESS);
		write(stream, "!");
		stream.Flush();
		EXPECT_EQ(data, "hello, WorlD!");
		EXPECT_EQ(stream.Tell(), 13u);
	}

	TEST(memory_stream, writes_nothing_of_nothing) {
		std::string data{};
		gltf2::memory_stream stream{data};
		EXPECT_EQ(stream.Write("x", 0, 1), 0u);
		EXPECT_EQ(stream.Write("x", 1, 0), 0u);
		EXPECT_TRUE(data.empty());
	}

	TEST(memory_stream, cannot_seek_past_the_end_nor_read) {
		std::string data{};
		gltf2::memory_stream stream{data};
		write(stream, "abc");

		EXPECT_EQ(stream.Seek(4, aiOrigin_SET), aiReturn_FAILURE);
		EXPECT_EQ(stream.Seek(1, aiOrigin_END), aiReturn_FAILURE);
		EXPECT_EQ(stream.Seek(0, static_cast<aiOrigin>(42)), aiReturn_FAILURE);
		EXPECT_EQ(stream.Tell(), 3u);

		char buffer[4]{};
		EXPECT_EQ(stream.Seek(0, aiOrigin_SET), aiReturn_SUCCESS);
		EXPECT_EQ(stream.Read(buffer, 1, sizeof(buffer)), 0u);
	}

	TEST(json_capture, json_goes_to_memory_the_rest_to_disk) {
		auto const dir = temp_dir();
		auto const json_path = u8(dir / "model.gltf");
		auto const bin_path = u8(dir / "model.bin");

		Assimp::DefaultIOSystem disk{};
		std::string json{};
		gltf2::json_capture io{disk, json_path.c_str(), json};

		auto* json_file = io.Open(json_path.c_str(), "wt");
		ASSERT_NE(json_file, nullptr);
		write(*json_file, "{}");
		io.Close(json_file);
		EXPECT_EQ(json, "{}");
		EXPECT_FALSE(io.Exists(json_path.c_str()));

		auto* bin_file = io.Open(bin_path.c_str(), "wb");
		ASSERT_NE(bin_file, nullptr);
		write(*bin_file, "data");
		io.Close(bin_file);
		EXPECT_TRUE(io.Exists(bin_path.c_str()));
		EXPECT_EQ(std::filesystem::file_size(dir / "model.bin"), 4u);
	}

	TEST(json_capture, rest_of_the_file_system_is_passed_on) {
		// tells which calls reached it; every answer differs from the
		// default of IOSystem
		struct recording_io final : Assimp::IOSystem {
			mutable std::vector<std::string> calls{};
			std::string directory{"current"};

			bool Exists(char const* file) const override {
				calls.push_back(std::format("Exists({})", file));
				return true;
			}
			char getOsSeparator() const override { return '|'; }
			Assimp::IOStream* Open(char const* file, char const* mode) override {
				calls.push_back(std::format("Open({}, {})", file, mode));
				return nullptr;
			}
			void Close(Assimp::IOStream*) override { calls.emplace_back("Close"); }
			bool ComparePaths(char const* one, char const* second) const override {
				calls.push_back(std::format("ComparePaths({}, {})", one, second));
				return std::string_view{one} == second;
			}
			bool PushDirectory(std::string const& path) override {
				calls.push_back(std::format("PushDirectory({})", path));
				return true;
			}
			std::string const& CurrentDirectory() const override { return directory; }
			size_t StackSize() const override { return 42; }
			bool PopDirectory() override {
				calls.emplace_back("PopDirectory");
				return true;
			}
			bool CreateDirectory(std::string const& path) override {
				calls.push_back(std::format("CreateDirectory({})", path));
				return true;
			}
			bool ChangeDirectory(std::string const& path) override {
				calls.push_back(std::format("ChangeDirectory({})", path));
				return true;
			}
			bool DeleteFile(std::string const& file) override {
				calls.push_back(std::format("DeleteFile({})", file));
				return true;
			}
		};

		recording_io files{};
		std::string json{};
		gltf2::json_capture io{files, "model.gltf", json};

		EXPECT_EQ(io.getOsSeparator(), '|');
		EXPECT_TRUE(io.Exists("model.bin"));
		EXPECT_EQ(io.Open("model.bin", "wb"), nullptr);
		io.Close(nullptr);
		EXPECT_FALSE(io.ComparePaths("a", "b"));
		EXPECT_TRUE(io.PushDirectory("dir"));
		EXPECT_EQ(io.CurrentDirectory(), "current");
		EXPECT_EQ(io.StackSize(), 42u);
		EXPECT_TRUE(io.PopDirectory());
		EXPECT_TRUE(io.CreateDirectory("new"));
		EXPECT_TRUE(io.ChangeDirectory("there"));
		EXPECT_TRUE(io.DeleteFile("old"));

		EXPECT_EQ(files.calls, (std::vector<std::string>{
		                           "Exists(model.bin)",
		                           "ComparePaths(model.bin, model.gltf)",
		                           "Open(model.bin, wb)",
		                           "Close",
		                           "ComparePaths(a, b)",
		                           "PushDirectory(dir)",
		                           "PopDirectory",
		                           "CreateDirectory(new)",
		                           "ChangeDirectory(there)",
		                           "DeleteFile(old)",
		                       }));
		EXPECT_TRUE(json.empty());
	}
}  // namespace pyxel::io::testing
