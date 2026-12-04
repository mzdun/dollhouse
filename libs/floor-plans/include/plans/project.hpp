// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <plans/diagnostics.hpp>
#include <plans/file_system.hpp>
#include <ryml.hpp>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace plans {
	// One reading of a project file. A file included twice is read, and
	// kept, twice.
	class source_file {
	public:
		// parses `text`; a file that is not YAML throws parse_error
		source_file(std::filesystem::path path, std::string text);
		~source_file();

		source_file(source_file const&) = delete;
		source_file& operator=(source_file const&) = delete;

		std::filesystem::path const& path() const noexcept { return path_; }
		// the paths written in this file are relative to it
		std::filesystem::path directory() const { return path_.parent_path(); }
		// the mapping at the top of the file; invalid for an empty file
		ryml::ConstNodeRef root() const noexcept { return root_; }
		location where(ryml::ConstNodeRef const& node) const;

	private:
		struct parser;

		std::filesystem::path path_;
		std::string name_;
		std::string text_;
		std::unique_ptr<parser> parser_;
		ryml::Tree tree_;
		ryml::ConstNodeRef root_{};
	};

	struct parse_error {
		std::string message{};
		location where{};
	};

	// A value of the combined project: a node in one of the files read.
	struct entry {
		source_file const* file{};
		ryml::ConstNodeRef node{};

		location where() const { return file ? file->where(node) : location{}; }
	};

	// An entry of a section, which entries of the same name replace; the
	// name is empty for an entry without one.
	struct named_entry {
		std::string name{};
		entry value{};
	};

	// The sections of all files of a project, combined as Combining files in
	// plans-schema.md says. Only the shape of the YAML needed to combine the
	// files is looked at: a section, an entry or a name of another shape is
	// skipped here, and left to the check against the JSON Schema.
	struct project {
		// every reading, in the order the files were read: the included
		// files before the file including them
		std::vector<std::unique_ptr<source_file>> files{};

		// `$schema`, `version`, `title` and `north`, read last
		std::map<std::string, entry, std::less<>> top{};
		// each key of `defaults`, read last
		std::map<std::string, entry, std::less<>> defaults{};
		std::optional<entry> sky_box{};

		std::vector<named_entry> walls{};
		std::vector<named_entry> rooms{};
		std::vector<named_entry> materials{};
		// `models` is a mapping: every entry has its key for a name
		std::vector<named_entry> models{};
		std::vector<named_entry> cameras{};
		// joined, never replaced
		std::vector<entry> nodes{};

		plans::diagnostics diagnostics{};

		bool has_errors() const noexcept;
	};

	// Reads the root file and every file it includes. A file that cannot
	// be read or parsed, a cycle of includes and a path breaking the rules
	// are errors, and the rest is read anyway; a file read more than once
	// and a replaced entry give warnings.
	project read_project(file_system const& files, std::filesystem::path const& root);
}  // namespace plans
