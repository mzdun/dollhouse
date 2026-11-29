// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gtest/gtest.h>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <system_error>
#include <thread>

#include "notifier.hpp"

namespace pyxel::detail::testing {
	using namespace std::literals;
	using clock = std::chrono::steady_clock;

	namespace {
		struct notifier_test : ::testing::Test {
			std::filesystem::path dir{std::filesystem::temp_directory_path() / "pyxel-notifier-test"};
			notifier events{};

			void SetUp() override {
				std::error_code ignored{};
				std::filesystem::remove_all(dir, ignored);
				std::filesystem::create_directories(dir);
			}
			void TearDown() override {
				std::error_code ignored{};
				std::filesystem::remove_all(dir, ignored);
			}
		};
	}  // namespace

	TEST_F(notifier_test, deadline) {
		auto const start = clock::now();
		EXPECT_EQ(wake_reason::deadline, events.wait(start + 20ms));
		EXPECT_GE(clock::now() - start, 15ms);
	}

	TEST_F(notifier_test, wake_before_wait) {
		events.wake();
		EXPECT_EQ(wake_reason::woken, events.wait(clock::now() + 5s));
		// one wait per wake
		EXPECT_EQ(wake_reason::deadline, events.wait(clock::now() + 10ms));
	}

	TEST_F(notifier_test, wake_from_another_thread) {
		std::jthread other{[this] {
			std::this_thread::sleep_for(20ms);
			events.wake();
		}};
		EXPECT_EQ(wake_reason::woken, events.wait(clock::now() + 5s));
	}

	TEST_F(notifier_test, nothing_to_listen_to) {
		EXPECT_FALSE(events.listen({}));
		EXPECT_FALSE(events.listen({dir / "missing"}));
		EXPECT_FALSE(events.listening());
	}

#if defined(_WIN32) || defined(__linux__)
	TEST_F(notifier_test, change_in_a_directory) {
		ASSERT_TRUE(events.listen({dir}));
		EXPECT_TRUE(events.listening());
		EXPECT_EQ(wake_reason::deadline, events.wait(clock::now() + 20ms));

		std::ofstream{dir / "door.gltf"} << "{}";
		EXPECT_EQ(wake_reason::changed, events.wait(clock::now() + 5s));
		EXPECT_TRUE(events.listening());
	}

	TEST_F(notifier_test, write_to_a_file) {
		std::ofstream{dir / "door.bin"} << "1";
		ASSERT_TRUE(events.listen({dir}));

		std::ofstream{dir / "door.bin", std::ios::app} << "2";
		EXPECT_EQ(wake_reason::changed, events.wait(clock::now() + 5s));
		EXPECT_TRUE(events.listening());
	}

	TEST_F(notifier_test, file_renamed_over) {
		std::ofstream{dir / "door.gltf"} << "{}";
		ASSERT_TRUE(events.listen({dir}));

		// how most editors save
		std::ofstream{dir / "door.gltf~"} << "{\"asset\":{}}";
		std::filesystem::rename(dir / "door.gltf~", dir / "door.gltf");
		EXPECT_EQ(wake_reason::changed, events.wait(clock::now() + 5s));
		EXPECT_TRUE(events.listening());
	}

	TEST_F(notifier_test, wake_beats_a_change) {
		ASSERT_TRUE(events.listen({dir}));
		std::ofstream{dir / "door.gltf"} << "{}";
		events.wake();
		EXPECT_EQ(wake_reason::woken, events.wait(clock::now() + 5s));
		// the change still waits
		EXPECT_EQ(wake_reason::changed, events.wait(clock::now() + 5s));
	}

	TEST_F(notifier_test, directory_removed) {
		auto const sub = dir / "models";
		std::filesystem::create_directories(sub);
		ASSERT_TRUE(events.listen({dir, sub}));

		std::filesystem::remove_all(sub);
		// the change in `dir`, then the end of the one in `sub`, in any
		// order
		for (int index = 0; index < 4 && events.listening(); ++index)
			events.wait(clock::now() + 1s);
		EXPECT_FALSE(events.listening());
	}
#else
	TEST_F(notifier_test, no_native_backend_yet) {
		EXPECT_FALSE(events.listen({dir}));
		EXPECT_FALSE(events.listening());
	}
#endif
}  // namespace pyxel::detail::testing
