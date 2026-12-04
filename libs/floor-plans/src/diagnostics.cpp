// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <format>
#include <plans/diagnostics.hpp>
#include <plans/paths.hpp>
#include <string>
#include <string_view>

namespace plans {
	using namespace std::literals;

	std::string to_string(location const& where) {
		auto result = generic_utf8(where.file);
		if (where.line == 0) return result;
		result += std::format(":{}", where.line);
		if (where.column != 0) result += std::format(":{}", where.column);
		return result;
	}

	std::string to_string(diagnostic const& item) {
		auto const level = item.level == severity::error ? "error"sv : "warning"sv;
		if (item.where.file.empty()) return std::format("{}: {}", level, item.message);
		return std::format("{}: {}: {}", to_string(item.where), level, item.message);
	}
}  // namespace plans
