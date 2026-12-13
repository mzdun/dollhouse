// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <unistd.h>

#include <utility>

namespace pyxel::detail {
	// An owned file descriptor, closed with the object.
	class file_descriptor {
	public:
		file_descriptor() = default;
		explicit file_descriptor(int fd) noexcept : fd_{fd} {}
		file_descriptor(file_descriptor const&) = delete;
		file_descriptor& operator=(file_descriptor const&) = delete;
		file_descriptor(file_descriptor&& other) noexcept : fd_{std::exchange(other.fd_, -1)} {}
		file_descriptor& operator=(file_descriptor&& other) noexcept {
			if (this != &other) reset(std::exchange(other.fd_, -1));
			return *this;
		}
		~file_descriptor() { reset(); }

		void reset(int fd = -1) noexcept {
			if (fd_ >= 0) ::close(fd_);
			fd_ = fd;
		}
		int get() const noexcept { return fd_; }
		explicit operator bool() const noexcept { return fd_ >= 0; }

	private:
		int fd_{-1};
	};
}  // namespace pyxel::detail
