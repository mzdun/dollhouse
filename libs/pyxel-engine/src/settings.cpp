// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <algorithm>
#include <cstdlib>
#include <format>
#include <fstream>
#include <iterator>
#include <pyxel/app/settings.hpp>
#include <random>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace pyxel::app {
	using namespace std::literals;

	namespace {
		constexpr auto blanks = " \t"sv;

		std::string_view trim(std::string_view text) noexcept {
			auto const first = text.find_first_not_of(blanks);
			if (first == std::string_view::npos) return {};
			auto const last = text.find_last_not_of(blanks);
			return text.substr(first, last - first + 1);
		}

		bool is_indented(std::string_view line) noexcept {
			return !line.empty() && (line.front() == ' ' || line.front() == '\t');
		}

		// neither blank nor a comment
		bool has_content(std::string_view line) noexcept {
			auto const text = trim(line);
			return !text.empty() && text.front() != '#';
		}

		setting key_value(std::string_view line) {
			auto const equals = line.find('=');
			if (equals == std::string_view::npos) return {.key = std::string{line}};
			return {.key = std::string{trim(line.substr(0, equals))},
			        .value = std::string{trim(line.substr(equals + 1))}};
		}

		// the lines of the text, each with the offset of the line after it
		struct line_reader {
			std::string_view text;
			size_t pos{0};

			bool done() const noexcept { return pos >= text.size(); }

			std::string_view next() noexcept {
				auto const end = text.find('\n', pos);
				auto line = text.substr(pos, end == std::string_view::npos ? std::string_view::npos : end - pos);
				pos = end == std::string_view::npos ? text.size() : end + 1;
				if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
				return line;
			}

			// the first line after the current one, which is neither blank
			// nor a comment, is indented
			bool continues() const noexcept {
				line_reader ahead{*this};
				while (!ahead.done()) {
					auto const line = ahead.next();
					if (has_content(line)) return is_indented(line);
				}
				return false;
			}
		};

		void write_setting(std::string& out, setting const& entry, std::string_view indent) {
			if (entry.children.empty()) {
				if (entry.value.empty())
					std::format_to(std::back_inserter(out), "{}{} =\n", indent, entry.key);
				else
					std::format_to(std::back_inserter(out), "{}{} = {}\n", indent, entry.key, entry.value);
				return;
			}
			std::format_to(std::back_inserter(out), "{}{}\n", indent, entry.key);
			for (auto const& child : entry.children)
				write_setting(out, child, "    "sv);
		}

		template <typename Entries>
		auto find_in(Entries& entries, std::string_view key) noexcept {
			auto const it =
			    std::find_if(entries.begin(), entries.end(), [key](auto const& entry) { return entry.key == key; });
			return it == entries.end() ? nullptr : &*it;
		}

		void set_in(std::vector<setting>& entries, std::string_view key, std::string value) {
			if (auto* entry = find_in(entries, key)) {
				entry->value = std::move(value);
				entry->children.clear();
				return;
			}
			entries.push_back({.key = std::string{key}, .value = std::move(value)});
		}
	}  // namespace

	std::optional<std::string_view> setting::get(std::string_view name) const noexcept {
		if (auto const* child = find_in(children, name)) return child->value;
		return std::nullopt;
	}

	void setting::set(std::string_view name, std::string next) { set_in(children, name, std::move(next)); }

	setting const* settings_section::find(std::string_view key) const noexcept { return find_in(entries, key); }

	setting* settings_section::find(std::string_view key) noexcept { return find_in(entries, key); }

	std::optional<std::string_view> settings_section::get(std::string_view key) const noexcept {
		if (auto const* entry = find(key)) return entry->value;
		return std::nullopt;
	}

	void settings_section::set(std::string_view key, std::string next) { set_in(entries, key, std::move(next)); }

	settings settings::parse(std::string_view text, std::initializer_list<std::string_view> raw_sections) {
		settings result{};
		settings_section* current{nullptr};
		line_reader lines{text};

		while (!lines.done()) {
			auto const line = lines.next();
			if (!has_content(line)) continue;
			auto const content = trim(line);

			if (!is_indented(line) && content.front() == '[' && content.back() == ']') {
				auto& section = result.sections.emplace_back();
				section.name = trim(content.substr(1, content.size() - 2));
				current = &section;
				if (std::find(raw_sections.begin(), raw_sections.end(), section.name) != raw_sections.end()) {
					section.raw = std::string{text.substr(lines.pos)};
					break;
				}
				continue;
			}

			// the lines before the first section belong to none
			if (!current) continue;

			auto& entries = current->entries;
			if (is_indented(line) && !entries.empty()) {
				entries.back().children.push_back(key_value(content));
				continue;
			}

			if (lines.continues())
				entries.push_back({.key = std::string{content}});
			else
				entries.push_back(key_value(content));
		}

		return result;
	}

	std::string settings::text() const {
		std::string out{};
		auto const separate = [&out] {
			if (!out.empty()) out.push_back('\n');
		};

		for (auto const& section : sections) {
			if (section.raw) continue;
			separate();
			std::format_to(std::back_inserter(out), "[{}]\n", section.name);
			for (auto const& entry : section.entries)
				write_setting(out, entry, {});
		}

		for (auto const& section : sections) {
			if (!section.raw) continue;
			separate();
			std::format_to(std::back_inserter(out), "[{}]\n", section.name);
			out.append(*section.raw);
		}

		return out;
	}

	settings_section const* settings::find(std::string_view name) const noexcept {
		auto const it = std::find_if(sections.begin(), sections.end(),
		                             [name](auto const& section) { return section.name == name; });
		return it == sections.end() ? nullptr : &*it;
	}

	settings_section& settings::section(std::string_view name) {
		auto const it = std::find_if(sections.begin(), sections.end(),
		                             [name](auto const& section) { return section.name == name; });
		if (it != sections.end()) return *it;

		auto const first_raw =
		    std::find_if(sections.begin(), sections.end(), [](auto const& section) { return section.raw.has_value(); });
		return *sections.insert(first_raw, settings_section{.name = std::string{name}});
	}

	void settings::erase(std::string_view name) {
		std::erase_if(sections, [name](auto const& section) { return section.name == name; });
	}

	std::vector<std::string> split_words(std::string_view value) {
		std::vector<std::string> result{};
		size_t pos = 0;
		while (true) {
			pos = value.find_first_not_of(blanks, pos);
			if (pos == std::string_view::npos) break;

			if (value[pos] != '"') {
				auto const end = value.find_first_of(blanks, pos);
				result.emplace_back(
				    value.substr(pos, end == std::string_view::npos ? std::string_view::npos : end - pos));
				if (end == std::string_view::npos) break;
				pos = end;
				continue;
			}

			// an unclosed quote runs to the end of the value
			auto& word = result.emplace_back();
			++pos;
			while (pos < value.size() && value[pos] != '"') {
				if (value[pos] == '\\' && pos + 1 < value.size()) ++pos;
				word.push_back(value[pos++]);
			}
			++pos;
		}
		return result;
	}

	std::string quote(std::string_view word) {
		auto const plain = !word.empty() && word.find_first_of(" \t\"\\") == std::string_view::npos;
		if (plain) return std::string{word};

		std::string result{"\""};
		for (auto const c : word) {
			if (c == '"' || c == '\\') result.push_back('\\');
			result.push_back(c);
		}
		result.push_back('"');
		return result;
	}

	std::filesystem::path home_directory() {
#ifdef _WIN32
		wchar_t* value{nullptr};
		size_t length{0};
		if (_wdupenv_s(&value, &length, L"USERPROFILE") != 0 || !value) return {};
		std::filesystem::path result{value};
		std::free(value);
		return result;
#else
		auto const* value = std::getenv("HOME");
		return value ? std::filesystem::path{value} : std::filesystem::path{};
#endif
	}

	std::optional<std::string> read_text(std::filesystem::path const& path) {
		std::ifstream in{path, std::ios::binary};
		if (!in) return std::nullopt;
		// not through std::istreambuf_iterator: inlined at -O2 and up, it
		// trips GCC's -Wnull-dereference inside <streambuf>
		std::ostringstream buffer{};
		buffer << in.rdbuf();
		return std::move(buffer).str();
	}

	bool write_text(std::filesystem::path const& path, std::string_view text) {
		auto temp = path;
		temp += std::format(".{:08x}.tmp", std::random_device{}());

		{
			std::ofstream out{temp, std::ios::binary | std::ios::trunc};
			if (!out) return false;
			out.write(text.data(), static_cast<std::streamsize>(text.size()));
			out.close();
			if (!out) {
				// GCOV_EXCL_START
				[[unlikely]];
				std::error_code ignored{};
				std::filesystem::remove(temp, ignored);
				return false;
				// GCOV_EXCL_STOP
			}
		}

		std::error_code ec{};
		std::filesystem::rename(temp, path, ec);
		if (ec) {
			std::error_code ignored{};
			std::filesystem::remove(temp, ignored);
			return false;
		}
		return true;
	}
}  // namespace pyxel::app
