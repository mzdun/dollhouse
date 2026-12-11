// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gtest/gtest.h>
#include <chrono>
#include <filesystem>
#include <format>
#include <fstream>
#include <plans/blueprint.hpp>
#include <string>
#include <string_view>
#include <system_error>

namespace plans::testing {
	namespace {
		// a directory of its own for each test, removed afterwards
		class blueprint_files : public ::testing::Test {
		protected:
			void SetUp() override {
				auto const* info = ::testing::UnitTest::GetInstance()->current_test_info();
				auto const stamp = std::chrono::steady_clock::now().time_since_epoch().count();
				dir_ = std::filesystem::weakly_canonical(std::filesystem::temp_directory_path()) /
				       std::format("floor-plans-blueprint-{}-{}", info->name(), stamp);
				std::filesystem::create_directories(dir_);
			}

			void TearDown() override {
				std::error_code ec{};
				std::filesystem::remove_all(dir_, ec);
			}

			std::filesystem::path write(std::string_view name, std::string_view text) const {
				auto const path = dir_ / name;
				std::ofstream{path, std::ios::binary} << text;
				return path;
			}

			std::filesystem::path dir_{};
		};
	}  // namespace

	TEST_F(blueprint_files, reads_a_valid_project) {
		auto const root = write("index.yaml", R"(version: 1
defaults:
  wall-width: 8
  wall-height: 260
walls:
  - name: W1
    origin: [0, 0]
    direction: 0
    length: 300
)");

		auto const result = read_blueprint(root);
		EXPECT_TRUE(result.diagnostics.empty());
		EXPECT_EQ(result.settings.defaults.wall_width, as_cm(8));
		ASSERT_EQ(result.floor_plan.walls.size(), 1u);
		EXPECT_EQ(result.floor_plan.walls.front().name, "W1");
		EXPECT_NE(result.floor_plan.materials, nullptr);
		ASSERT_EQ(result.sources.size(), 1u);
		EXPECT_EQ(result.sources.front().path, root);
		EXPECT_TRUE(result.sources.front().exists);
	}

	TEST_F(blueprint_files, errors_come_with_the_files_read) {
		auto const root = write("index.yaml", "version: 1\ninclude: [walls.yaml]\n");

		try {
			read_blueprint(root);
			FAIL() << "a project with errors made a blueprint";
		} catch (verification_error const& error) {
			EXPECT_STREQ(error.what(), "floor plan verification failed");

			// a copy shares everything
			auto const copy = error;
			ASSERT_EQ(copy.sources().size(), 2u);
			EXPECT_EQ(copy.sources()[0].path, root);
			EXPECT_TRUE(copy.sources()[0].exists);
			EXPECT_EQ(copy.sources()[1].path, dir_ / "walls.yaml");
			EXPECT_FALSE(copy.sources()[1].exists);

			ASSERT_FALSE(copy.diagnostics().empty());
			EXPECT_EQ(copy.diagnostics().front().level, severity::error);
			EXPECT_EQ(&copy.diagnostics(), &error.diagnostics());
		}
	}
}  // namespace plans::testing
