// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <algorithm>
#include <array>
#include <fstream>
#include <iterator>
#include <plans/file_system.hpp>
#include <plans/paths.hpp>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace plans {
	namespace {
		constexpr char lower(char c) noexcept { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; }

		// as a system ignoring the case would see the names; only the
		// ASCII letters are folded, which is enough to find the mistake
		bool same_ignoring_case(std::string_view lhs, std::string_view rhs) noexcept {
			return std::ranges::equal(lhs, rhs, [](char a, char b) { return lower(a) == lower(b); });
		}

		std::vector<std::string_view> split(std::string_view path) {
			std::vector<std::string_view> result{};
			while (!path.empty()) {
				auto const slash = path.find('/');
				result.push_back(path.substr(0, slash));
				if (slash == std::string_view::npos) break;
				path = path.substr(slash + 1);
			}
			return result;
		}

		std::string key_of(std::filesystem::path const& path) { return generic_utf8(path.lexically_normal()); }

		std::filesystem::path from_utf8(std::string_view text) {
			return std::filesystem::path{std::u8string{reinterpret_cast<char8_t const*>(text.data()), text.size()}};
		}

		read_result read_disk_file(std::filesystem::path const& file) {
			std::error_code ec{};
			if (!std::filesystem::exists(file, ec)) return {.status = read_status::missing};
			if (std::filesystem::is_directory(file, ec)) return {.status = read_status::unreadable};

			std::ifstream input{file, std::ios::binary};
			if (!input) return {.status = read_status::unreadable};
			read_result result{.status = read_status::found};
			result.text.assign(std::istreambuf_iterator<char>{input}, std::istreambuf_iterator<char>{});
			if (input.bad()) return {.status = read_status::unreadable};
			return result;
		}
	}  // namespace

	file_system::~file_system() = default;

	read_result disk_file_system::read(std::filesystem::path const& file) const { return read_disk_file(file); }

	read_result disk_file_system::read(std::filesystem::path const& dir, std::filesystem::path const& relative) const {
		// A system ignoring the case finds the file under any case, so
		// every part is looked up in its directory, to be named exactly.
		auto current = dir;
		for (auto const& part : relative) {
			if (part == "." || part.empty()) continue;
			if (part == "..") {
				current /= part;
				continue;
			}

			auto const next = current / part;
			std::error_code ec{};
			if (!std::filesystem::exists(next, ec)) return {.status = read_status::missing};

			auto const asked = generic_utf8(part);
			bool exact = false;
			std::string actual{};
			for (auto const& item : std::filesystem::directory_iterator{current.empty() ? "." : current, ec}) {
				auto const name = generic_utf8(item.path().filename());
				if (name == asked) {
					exact = true;
					break;
				}
				if (actual.empty() && same_ignoring_case(name, asked)) actual = name;
			}
			if (!exact) return {.status = read_status::other_case, .asked = asked, .actual = std::move(actual)};
			current = next;
		}
		return read_disk_file(current);
	}

	memory_file_system& memory_file_system::add(std::filesystem::path const& file, std::string text) {
		files_[key_of(file)] = std::move(text);
		return *this;
	}

	memory_file_system& memory_file_system::add_unreadable(std::filesystem::path const& file) {
		unreadable_.insert(key_of(file));
		return *this;
	}

	read_result memory_file_system::read(std::filesystem::path const& file) const {
		auto const key = key_of(file);
		if (unreadable_.contains(key)) return {.status = read_status::unreadable};
		if (auto const it = files_.find(key); it != files_.end())
			return {.status = read_status::found, .text = it->second};
		if (!ignore_case_) return {.status = read_status::missing};
		for (auto const& [name, text] : files_) {
			if (same_ignoring_case(name, key)) return {.status = read_status::found, .text = text};
		}
		return {.status = read_status::missing};
	}

	read_result memory_file_system::read(std::filesystem::path const& dir,
	                                     std::filesystem::path const& relative) const {
		auto const key = key_of(dir / relative);
		if (unreadable_.contains(key)) return {.status = read_status::unreadable};
		if (auto const it = files_.find(key); it != files_.end())
			return {.status = read_status::found, .text = it->second};
		if (!ignore_case_) return {.status = read_status::missing};

		for (auto const& [name, text] : files_) {
			if (!same_ignoring_case(name, key)) continue;
			auto const asked = split(key);
			auto const actual = split(name);
			auto const [lhs, rhs] = std::ranges::mismatch(asked, actual);
			return {
			    .status = read_status::other_case,
			    .asked = std::string{lhs == asked.end() ? std::string_view{} : *lhs},
			    .actual = std::string{rhs == actual.end() ? std::string_view{} : *rhs},
			};
		}
		return {.status = read_status::missing};
	}

	std::optional<std::string> choose_root(std::span<std::string const> names) {
		std::string const* house = nullptr;
		size_t houses = 0;
		for (auto const& name : names) {
			if (!name.ends_with(".house")) continue;
			house = &name;
			++houses;
		}
		if (houses == 1) return *house;

		static constexpr std::array<std::string_view, 4> indices{"index.house", "index.yaml", "index.yml",
		                                                         "index.json"};
		for (auto const index : indices) {
			if (std::ranges::find(names, index) != names.end()) return std::string{index};
		}
		return std::nullopt;
	}

	std::optional<std::filesystem::path> find_root(std::filesystem::path const& dir) {
		std::error_code ec{};
		if (!std::filesystem::is_directory(dir, ec)) return std::nullopt;

		std::vector<std::string> names{};
		for (auto const& item : std::filesystem::directory_iterator{dir, ec}) {
			if (item.is_regular_file(ec)) names.push_back(generic_utf8(item.path().filename()));
		}
		auto const root = choose_root(names);
		if (!root) return std::nullopt;
		return dir / from_utf8(*root);
	}
}  // namespace plans
