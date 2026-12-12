// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <algorithm>
#include <cstddef>
#include <format>
#include <string>
#include <string_view>

// The scalars of the YAML listing `python -m shapes` prints, one line per
// model; free of Python, so the C++ tests can check them.
namespace shapes::__main__ {
	using std::literals::string_view_literals::operator""sv;

	// a character of a model name, as shown: `_` as a space, a group
	// separator as ": "
	inline std::string_view shown_name(char const& c) noexcept {
		switch (c) {
			case '_':
				return " "sv;
			case '/':
			case '\\':
				return ": "sv;
			default:
				return {&c, 1};
		}
	}

	inline std::string_view as_is(char const& c) noexcept { return {&c, 1}; }

	inline bool is_control(char c) noexcept { return static_cast<unsigned char>(c) < 0x20 || c == 0x7f; }

	// the extra characters `c` needs in a double-quoted scalar
	inline size_t escape_length(char c) noexcept {
		if (c == '"' || c == '\\') return 1;
		if (is_control(c)) return 3;  // \xNN
		return 0;
	}

	// a plain scalar, which YAML would read as something else than a
	// string: a null, a boolean, or a number; a digit, `+` or `.` up
	// front is quoted, even if the rest is not a number
	inline bool reads_as_other_type(std::string_view text) noexcept {
		static constexpr std::string_view words[] = {"~"sv,  "null"sv, "true"sv, "false"sv, "yes"sv,
		                                             "no"sv, "on"sv,   "off"sv,  "y"sv,     "n"sv};
		if (text.empty()) return true;
		auto const front = text.front();
		if ((front >= '0' && front <= '9') || front == '+' || front == '.') return true;

		auto const lower = [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; };
		return std::ranges::any_of(words,
		                           [&](std::string_view word) { return std::ranges::equal(text, word, {}, lower); });
	}

	// `text`, after `map`, as a YAML scalar of a block mapping: plain, if
	// that reads back the same, double-quoted otherwise. One scan finds
	// the length of the result and whether it needs the quotes, so the
	// result is allocated once.
	template <typename Map>
	std::string yaml_scalar(std::string_view text, Map map) {
		// a plain scalar cannot start with any of these, nor with a space
		static constexpr std::string_view indicators = "-?:,[]{}#&*!|>'\"%@` "sv;

		auto quote = reads_as_other_type(text);
		size_t length = 0;
		size_t escapes = 0;
		char previous = '\0';
		for (auto const& c : text) {
			for (auto const out : map(c)) {
				if (length == 0 && indicators.contains(out)) quote = true;
				// a key-value separator or a comment inside the text
				if ((previous == ':' && out == ' ') || (previous == ' ' && out == '#')) quote = true;
				if (auto const extra = escape_length(out); extra) {
					quote = true;
					escapes += extra;
				}
				previous = out;
				++length;
			}
		}
		// a trailing space is lost, a trailing colon reads as a key
		if (previous == ' ' || previous == ':') quote = true;

		std::string result{};
		if (!quote) {
			result.reserve(length);
			for (auto const& c : text)
				result.append(map(c));
			return result;
		}

		result.reserve(length + escapes + 2);
		result.push_back('"');
		for (auto const& c : text) {
			for (auto const out : map(c)) {
				if (out == '"' || out == '\\') {
					result.push_back('\\');
					result.push_back(out);
				} else if (is_control(out)) {
					result.append(std::format("\\x{:02X}", static_cast<unsigned char>(out)));
				} else {
					result.push_back(out);
				}
			}
		}
		result.push_back('"');
		return result;
	}
}  // namespace shapes::__main__
