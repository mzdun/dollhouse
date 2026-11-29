// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <filesystem>
#include <initializer_list>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace pyxel::app {
	// One line of a section: `key = value`, or a header, a line followed by
	// lines indented under it, its children. A header is taken whole as
	// the key, even with a `=` in it, so it can be a path.
	struct setting {
		std::string key{};
		std::string value{};
		std::vector<setting> children{};

		bool operator==(setting const&) const = default;

		// the value of the first child of the key; empty, if there is none
		std::optional<std::string_view> get(std::string_view key) const noexcept;
		// replaces the value of the first child of the key, or adds a child
		void set(std::string_view key, std::string value);
	};

	struct settings_section {
		std::string name{};
		// with a header line in the file, as `[name]`, and the lines after
		// it; empty for a raw section
		std::vector<setting> entries{};
		// a raw section takes every line after its header, to the end of the
		// file, as they are; it has no entries
		std::optional<std::string> raw{};

		bool operator==(settings_section const&) const = default;

		setting const* find(std::string_view key) const noexcept;
		setting* find(std::string_view key) noexcept;
		std::optional<std::string_view> get(std::string_view key) const noexcept;
		// replaces the value of the first entry of the key, or adds one
		void set(std::string_view key, std::string value);
	};

	// A text file of sections, kept by an application between runs:
	//
	//     # comment
	//     [section]
	//     key = value
	//     header
	//         key = value
	//
	//     [raw]
	//     everything up to the end of the file
	//
	// The blank lines and the comments are not kept. The raw sections are
	// named by the reader and written last.
	struct settings {
		std::vector<settings_section> sections{};

		bool operator==(settings const&) const = default;

		static settings parse(std::string_view text, std::initializer_list<std::string_view> raw_sections = {});
		std::string text() const;

		settings_section const* find(std::string_view name) const noexcept;
		// finds the section or adds an empty one; an added section with no
		// raw text goes before the raw sections
		settings_section& section(std::string_view name);
		void erase(std::string_view name);
	};

	// Splits a value into words at the white space, with the words in
	// double quotes kept whole; in quotes, a backslash takes the next
	// character as it is. The quote() of a word is read back as the word.
	std::vector<std::string> split_words(std::string_view value);
	// in double quotes, if it has white space, a quote or a backslash in it,
	// or if it is empty
	std::string quote(std::string_view word);

	// the home directory of the user; empty, if the OS does not tell
	std::filesystem::path home_directory();
	// the whole file; empty, if it cannot be read
	std::optional<std::string> read_text(std::filesystem::path const& path);
	// Writes a file next to the path and moves it over the path, so a
	// reader sees the old file or the new one, never a part of it. With
	// several writers, the last move wins.
	bool write_text(std::filesystem::path const& path, std::string_view text);
}  // namespace pyxel::app
