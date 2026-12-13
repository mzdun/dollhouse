// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <fcntl.h>
#include <gtest/gtest.h>
#include <sys/eventfd.h>

#include <cerrno>
#include <utility>

#include "file_descriptor.hpp"

namespace pyxel::detail::testing {
	namespace {
		bool is_closed(int fd) noexcept { return ::fcntl(fd, F_GETFD) == -1 && errno == EBADF; }

		int open_one() noexcept { return ::eventfd(0, EFD_CLOEXEC); }
	}  // namespace

	TEST(file_descriptor, default_holds_nothing) {
		file_descriptor const fd{};
		EXPECT_FALSE(fd);
		EXPECT_EQ(fd.get(), -1);
	}

	TEST(file_descriptor, destructor_closes) {
		auto const raw = open_one();
		ASSERT_GE(raw, 0);
		{
			file_descriptor const fd{raw};
			EXPECT_TRUE(fd);
			EXPECT_EQ(fd.get(), raw);
			EXPECT_FALSE(is_closed(raw));
		}
		EXPECT_TRUE(is_closed(raw));
	}

	TEST(file_descriptor, reset_closes_the_old_one) {
		auto const first = open_one();
		ASSERT_GE(first, 0);
		file_descriptor fd{first};
		auto const second = open_one();
		ASSERT_GE(second, 0);
		fd.reset(second);
		EXPECT_TRUE(is_closed(first));
		EXPECT_EQ(fd.get(), second);
		fd.reset();
		EXPECT_TRUE(is_closed(second));
		EXPECT_FALSE(fd);
	}

	TEST(file_descriptor, move_construction_takes_it_over) {
		auto const raw = open_one();
		ASSERT_GE(raw, 0);
		file_descriptor source{raw};
		{
			file_descriptor const target{std::move(source)};
			EXPECT_EQ(source.get(), -1);  // NOLINT(bugprone-use-after-move)
			EXPECT_EQ(target.get(), raw);
		}
		EXPECT_TRUE(is_closed(raw));
	}

	TEST(file_descriptor, move_assignment_takes_it_over_and_closes_the_old_one) {
		auto const raw = open_one();
		auto const old = open_one();
		ASSERT_GE(raw, 0);
		ASSERT_GE(old, 0);
		file_descriptor source{raw};
		{
			file_descriptor target{old};
			target = std::move(source);
			EXPECT_TRUE(is_closed(old));
			EXPECT_EQ(source.get(), -1);  // NOLINT(bugprone-use-after-move)
			EXPECT_EQ(target.get(), raw);
			EXPECT_FALSE(is_closed(raw));
		}
		EXPECT_TRUE(is_closed(raw));
	}

	TEST(file_descriptor, self_move_keeps_it_open) {
		auto const raw = open_one();
		ASSERT_GE(raw, 0);
		file_descriptor fd{raw};
		auto& alias = fd;
		fd = std::move(alias);
		EXPECT_EQ(fd.get(), raw);
		EXPECT_FALSE(is_closed(raw));
	}
}  // namespace pyxel::detail::testing
