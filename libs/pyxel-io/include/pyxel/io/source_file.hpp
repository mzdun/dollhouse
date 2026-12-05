// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <cstdint>
#include <filesystem>
#include <generator>
#include <optional>
#include <utility>
#include <vector>

namespace pyxel::io {
	// which version of a file this is, as far as a watcher can tell
	struct file_stats {
		std::filesystem::file_time_type modified{};
		std::uintmax_t size{};

		bool operator==(file_stats const&) const = default;
	};

	// the stats of a regular file; empty, if there is no such file or it
	// cannot be read
	std::optional<file_stats> stats_of(std::filesystem::path const& path);

	// a file the model was read from, or would be read from, if it was there
	struct source_file {
		// absolute and normalized
		std::filesystem::path path;
		// false: looked for and not found; once it shows up, the model
		// read again would change
		bool exists{true};
		// taken when the file was opened, before it was read, so a watcher
		// compares the file against the version the model was built from
		// (see Missed changes in docs/threads.md); empty for a missing file
		std::optional<file_stats> stats{};

		bool operator==(source_file const&) const = default;
	};

	// the files of one load, each one once, in the order they were added
	class file_list {
	public:
		// a file found once stays found; the stats of a found file are
		// taken now, so call it before the file is read
		void add(std::filesystem::path const& path, bool exists);
		// the same, with the stats the caller took before reading the file;
		// a file with no stats was not found
		void add(std::filesystem::path const& path, std::optional<file_stats> stats);
		// with the path in UTF-8, as Assimp has it
		void add_u8(char const* path, bool exists);

		std::vector<source_file> take() && noexcept { return std::move(files_); }
		std::generator<source_file const> peek() const noexcept {
			for (auto const& file : files_) {
				co_yield file;
			}
		}

	private:
		source_file* find(std::filesystem::path const& file) noexcept;

		std::vector<source_file> files_{};
	};
}  // namespace pyxel::io
