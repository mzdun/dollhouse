// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

namespace plans {
	// A place in a project file; the line and the column count from 1, and
	// 0 stands for a whole file or an unknown place in it.
	struct location {
		std::filesystem::path file{};
		std::size_t line{};
		std::size_t column{};

		bool operator==(location const&) const = default;
	};

	// as in the Summary of error handling of plans-schema.md: an error
	// stops the house from being built, a warning does not
	enum class severity { warning, error };

	struct diagnostic {
		severity level{severity::error};
		location where{};
		std::string message{};

		bool operator==(diagnostic const&) const = default;
	};

	using diagnostics = std::vector<diagnostic>;

	// "<file>:<line>:<column>: <severity>: <message>", with the parts of the
	// location that are known
	std::string to_string(diagnostic const& item);
	std::string to_string(location const& where);
}  // namespace plans
