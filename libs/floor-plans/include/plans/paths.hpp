// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <expected>
#include <filesystem>
#include <string>
#include <string_view>

namespace plans {
	// A path as a project file writes it, checked against Paths in
	// plans-schema.md: both `/` and `\` separate its parts, and an absolute
	// path (`/x`, `C:\x`, `C:x`, `\\server\x`) or a URL is refused. The
	// result is relative, made of the parts of `text` in UTF-8, with the
	// empty parts left out; the message of an error says what is wrong,
	// without naming the path.
	std::expected<std::filesystem::path, std::string> project_path(std::string_view text);

	// The text of a path in UTF-8, with `/` between its parts, for the
	// messages and for comparing paths.
	std::string generic_utf8(std::filesystem::path const& path);
}  // namespace plans
