// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <expected>
#include <filesystem>
#include <optional>
#include <span>
#include <string>

namespace plans {
	// The file a project is read from (see Directories in
	// docs/plans-schema.md): `path` itself, if it is a file; in a directory,
	// the first of these that is there:
	//
	// - the `.house` file, if it is the only one in the directory,
	// - `index.house`,
	// - `index.yaml`,
	// - `index.yml`,
	// - `index.json`.
	//
	// The names are compared case-sensitively, as every path of a project
	// is, even where the file system ignores the case. The file is absolute
	// and normalized. The error says what is wrong with `path`, without
	// naming it.
	std::expected<std::filesystem::path, std::string> root_file(std::filesystem::path const& path);

	// The rule of root_file() for the names of the regular files of a
	// directory, in UTF-8: the name of the root file, or nothing.
	std::optional<std::string> choose_root(std::span<std::string const> names);
}  // namespace plans
