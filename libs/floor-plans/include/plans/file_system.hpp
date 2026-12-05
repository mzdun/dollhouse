// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <filesystem>
#include <functional>
#include <map>
#include <pyxel/io/source_file.hpp>
#include <set>
#include <string>

namespace plans {
	enum class read_status {
		found,
		missing,
		// it exists, but could not be read, e.g. it is a directory
		unreadable,
		// found only on a system ignoring the case of the names, with a
		// part named differently: paths of a project are case-sensitive
		other_case,
	};

	struct read_result {
		read_status status{read_status::missing};
		// the contents, when found
		std::string text{};
		// with other_case, the first part of the path named differently
		// and its name on the disk, in UTF-8
		std::string asked{};
		std::string actual{};
	};

	// Where the files of a project come from: the disk, or the memory in
	// the tests.
	class file_system {
	public:
		virtual ~file_system();

		// the file as it is named, e.g. the root file from the command line
		virtual read_result read(std::filesystem::path const& file) const = 0;
		// `relative`, from project_path(), against `dir`, with every part
		// of `relative` named exactly as on the disk
		virtual read_result read(std::filesystem::path const& dir, std::filesystem::path const& relative) const = 0;
	};

	class disk_file_system final : public file_system {
	public:
		read_result read(std::filesystem::path const& file) const override;
		read_result read(std::filesystem::path const& dir, std::filesystem::path const& relative) const override;
	};

	// Files kept in memory, under their paths with `/` between the parts.
	// With `ignore_case`, it behaves as a disk of Windows or macOS: a name
	// differing only in case finds the file, as other_case.
	class memory_file_system final : public file_system {
	public:
		explicit memory_file_system(bool ignore_case = false) : ignore_case_{ignore_case} {}

		memory_file_system& add(std::filesystem::path const& file, std::string text);
		// the file exists, but reading it fails
		memory_file_system& add_unreadable(std::filesystem::path const& file);

		read_result read(std::filesystem::path const& file) const override;
		read_result read(std::filesystem::path const& dir, std::filesystem::path const& relative) const override;

	private:
		bool ignore_case_{};
		std::map<std::string, std::string, std::less<>> files_{};
		std::set<std::string, std::less<>> unreadable_{};
	};

	// Reads through another file system and adds every file asked for to
	// `files`, for the watcher: the ones not found, unreadable or not
	// parsed as well, as each of them changes the project once it changes.
	// The stats are taken from the disk before the file is read (see
	// Missed changes in docs/threads.md); a file with no stats then is
	// listed as missing, whatever the read finds.
	class recording_file_system final : public file_system {
	public:
		recording_file_system(file_system const& inner, pyxel::io::file_list& files) : inner_{inner}, files_{files} {}

		read_result read(std::filesystem::path const& file) const override;
		read_result read(std::filesystem::path const& dir, std::filesystem::path const& relative) const override;

	private:
		file_system const& inner_;
		pyxel::io::file_list& files_;
	};
}  // namespace plans
