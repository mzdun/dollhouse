// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include "yaml.hpp"

#include <array>
#include <charconv>
#include <cmath>
#include <limits>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace plans::yaml {
	using namespace std::literals;

	namespace {
		[[noreturn]] void on_parse_error(ryml::csubstr message, ryml::ErrorDataParse const& data, void*) {
			throw failure{.message = std::string{view(message)}, .where = data.ymlloc};
		}

		// the others are not about the YAML, but about using rapidyaml
		// wrong; still, nothing may return from an error callback
		// GCOV_EXCL_START
		[[noreturn]] void on_basic_error(ryml::csubstr message, ryml::ErrorDataBasic const&, void*) {
			throw failure{.message = std::string{view(message)}};
		}

		[[noreturn]] void on_visit_error(ryml::csubstr message, ryml::ErrorDataVisit const&, void*) {
			throw failure{.message = std::string{view(message)}};
		}
		// GCOV_EXCL_STOP

		constexpr bool is_digit(char c) noexcept { return c >= '0' && c <= '9'; }
		constexpr bool is_hex(char c) noexcept {
			return is_digit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
		}

		constexpr std::array true_names{"true"sv, "True"sv, "TRUE"sv};
		constexpr std::array false_names{"false"sv, "False"sv, "FALSE"sv};
		constexpr std::array inf_names{".inf"sv, ".Inf"sv, ".INF"sv};
		constexpr std::array nan_names{".nan"sv, ".NaN"sv, ".NAN"sv};

		bool one_of(std::string_view text, auto const& names) {
			for (auto const name : names) {
				if (text == name) return true;
			}
			return false;
		}

		// [-+]?(\.[0-9]+|[0-9]+(\.[0-9]*)?)([eE][-+]?[0-9]+)?
		bool is_float(std::string_view text) noexcept {
			size_t pos = 0;
			auto const digits = [&] {
				auto const start = pos;
				while (pos < text.size() && is_digit(text[pos]))
					++pos;
				return pos - start;
			};

			if (pos < text.size() && (text[pos] == '-' || text[pos] == '+')) ++pos;
			auto const whole = digits();
			if (pos < text.size() && text[pos] == '.') {
				++pos;
				if (digits() == 0 && whole == 0) return false;
			} else if (whole == 0) {
				return false;
			}
			if (pos < text.size() && (text[pos] == 'e' || text[pos] == 'E')) {
				++pos;
				if (pos < text.size() && (text[pos] == '-' || text[pos] == '+')) ++pos;
				if (digits() == 0) return false;
			}
			return pos == text.size();
		}

		std::optional<double> based(std::string_view digits, int base, auto&& is_valid) {
			if (digits.empty()) return std::nullopt;
			double result{};
			for (auto const c : digits) {
				if (!is_valid(c)) return std::nullopt;
				auto const value = is_digit(c) ? c - '0' : (c | 0x20) - 'a' + 10;
				result = result * base + value;
			}
			return result;
		}

		std::optional<double> parse_number(std::string_view text) {
			auto const is_octal = [](char c) { return c >= '0' && c <= '7'; };
			if (text.starts_with("0x"sv)) return based(text.substr(2), 16, is_hex);
			if (text.starts_with("0o"sv)) return based(text.substr(2), 8, is_octal);

			auto const negative = text.starts_with('-');
			auto const unsigned_text = text.starts_with('-') || text.starts_with('+') ? text.substr(1) : text;
			if (one_of(unsigned_text, inf_names)) {
				auto const inf = std::numeric_limits<double>::infinity();
				return negative ? -inf : inf;
			}
			if (one_of(text, nan_names)) return std::numeric_limits<double>::quiet_NaN();
			if (!is_float(text)) return std::nullopt;

			double result{};
			auto const [end, ec] =
			    std::from_chars(unsigned_text.data(), unsigned_text.data() + unsigned_text.size(), result);
			// GCOV_EXCL_START: is_float() lets through only what from_chars reads
			if (ec != std::errc{} && ec != std::errc::result_out_of_range) return std::nullopt;
			// GCOV_EXCL_STOP
			return negative ? -result : result;
		}

		// a plain scalar, open to the core schema
		bool is_plain(ryml::ConstNodeRef const& node) {
			return !node.is_val_quoted() && !node.is_val_literal() && !node.is_val_folded();
		}
	}  // namespace

	ryml::Callbacks callbacks() {
		ryml::Callbacks result{};
		result.set_error_basic(on_basic_error).set_error_parse(on_parse_error).set_error_visit(on_visit_error);
		return result;
	}

	kind kind_of(ryml::ConstNodeRef const& node) {
		if (node.is_map()) return kind::object;
		if (node.is_seq()) return kind::array;
		if (!node.has_val() || node.val_is_null()) return kind::null;
		if (!is_plain(node)) return kind::string;

		auto const text = view(node.val());
		if (one_of(text, true_names) || one_of(text, false_names)) return kind::boolean;
		auto const value = parse_number(text);
		if (!value) return kind::string;
		if (std::isfinite(*value) && std::trunc(*value) == *value) return kind::integer;
		return kind::number;
	}

	std::optional<double> number(ryml::ConstNodeRef const& node) {
		auto const type = kind_of(node);
		if (type != kind::integer && type != kind::number) return std::nullopt;
		return parse_number(view(node.val()));
	}

	std::optional<bool> boolean(ryml::ConstNodeRef const& node) {
		if (kind_of(node) != kind::boolean) return std::nullopt;
		return one_of(view(node.val()), true_names);
	}

	std::optional<std::string> scalar(ryml::ConstNodeRef const& node) {
		if (node.invalid() || !node.has_val() || node.val_is_null()) return std::nullopt;
		return std::string{view(node.val())};
	}

	ryml::ConstNodeRef child(ryml::ConstNodeRef const& node, std::string_view key) {
		if (node.invalid() || !node.is_map()) return {};
		return node.find_child(ryml::csubstr{key.data(), key.size()});
	}

	std::vector<ryml::ConstNodeRef> items(ryml::ConstNodeRef const& node) {
		std::vector<ryml::ConstNodeRef> result{};
		if (node.invalid() || !node.is_seq()) return result;
		for (auto const item : node.children())
			result.push_back(item);
		return result;
	}
}  // namespace plans::yaml
