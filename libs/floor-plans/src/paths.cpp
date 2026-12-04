// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <plans/paths.hpp>
#include <string>
#include <string_view>

namespace plans {
	using namespace std::literals;

	namespace {
		constexpr bool is_alpha(char c) noexcept { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }

		constexpr bool is_scheme_char(char c) noexcept {
			return is_alpha(c) || (c >= '0' && c <= '9') || c == '+' || c == '-' || c == '.';
		}

		constexpr bool is_separator(char c) noexcept { return c == '/' || c == '\\'; }

		// "<scheme>:", as in RFC 3986: a letter, then letters, digits,
		// `+`, `-` and `.`
		bool has_scheme(std::string_view text) noexcept {
			if (text.empty() || !is_alpha(text.front())) return false;
			for (auto const c : text.substr(1)) {
				if (c == ':') return true;
				if (!is_scheme_char(c)) return false;
			}
			return false;
		}

		std::filesystem::path from_utf8(std::string_view text) {
			return std::filesystem::path{std::u8string{reinterpret_cast<char8_t const*>(text.data()), text.size()}};
		}
	}  // namespace

	std::expected<std::filesystem::path, std::string> project_path(std::string_view text) {
		if (text.empty()) return std::unexpected{"the path is empty"s};
		if (is_separator(text.front()))
			return std::unexpected{"the path is absolute; paths are relative to the file naming them"s};
		// "C:x" is relative to the current directory of drive C:, which is
		// as absolute as "C:\x" for the project
		if (text.size() > 1 && is_alpha(text[0]) && text[1] == ':')
			return std::unexpected{"the path starts with a drive; paths are relative to the file naming them"s};
		if (has_scheme(text)) return std::unexpected{"the path is a URL; only files are allowed"s};

		// The parts are joined with `/` first: appended one by one, a part
		// such as `b:c` would be taken on Windows for the drive `b:`, and
		// replace the parts before it. Not empty, as a text of separators
		// alone is absolute.
		std::string joined{};
		while (!text.empty()) {
			size_t length = 0;
			while (length < text.size() && !is_separator(text[length]))
				++length;
			if (length > 0) {
				if (!joined.empty()) joined.push_back('/');
				joined.append(text.substr(0, length));
			}
			text = text.substr(length < text.size() ? length + 1 : length);
		}
		return from_utf8(joined);
	}

	std::string generic_utf8(std::filesystem::path const& path) {
		auto const text = path.generic_u8string();
		return {reinterpret_cast<char const*>(text.data()), text.size()};
	}
}  // namespace plans
