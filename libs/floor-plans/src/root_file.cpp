// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <plans/root_file.hpp>

#include <algorithm>
#include <array>
#include <format>
#include <plans/paths.hpp>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace plans {
	using namespace std::literals;
	namespace fs = std::filesystem;

	namespace {
		// in the order they are looked for, after the only `.house` file
		constexpr std::array index_names{"index.house"sv, "index.yaml"sv, "index.yml"sv, "index.json"sv};

		// as fs::path::extension() sees it: `.house` alone is a hidden
		// file with no extension
		bool is_house(std::string_view name) noexcept {
			static constexpr auto extension = ".house"sv;
			return name.size() > extension.size() && name.ends_with(extension);
		}

		fs::path from_utf8(std::string_view text) {
			return fs::path{std::u8string{reinterpret_cast<char8_t const*>(text.data()), text.size()}};
		}

		fs::path normalized(fs::path const& path) {
			std::error_code ec{};
			auto result = fs::weakly_canonical(path, ec);
			if (!ec) return result;
			result = fs::absolute(path, ec);
			if (ec) result = path;
			return result.lexically_normal();
		}

		std::expected<fs::path, std::string> root_file_in(fs::path const& directory) {
			// the names as they are listed, not as the file system would
			// find them, so the case counts
			std::vector<std::string> names{};

			std::error_code ec{};
			for (fs::directory_iterator it{directory, ec}, end{}; !ec && it != end; it.increment(ec)) {
				std::error_code ignored{};
				if (it->is_regular_file(ignored)) names.push_back(generic_utf8(it->path().filename()));
			}
			if (ec) return std::unexpected{std::format("the directory cannot be listed: {}", ec.message())};

			if (auto const root = choose_root(names)) return directory / from_utf8(*root);

			return std::unexpected{
			    std::ranges::any_of(names, is_house)
			        ? "the directory has more than one .house file, and no index.house, index.yaml, "
			          "index.yml or index.json"s
			        : "the directory has no .house file, and no index.yaml, index.yml or index.json"s};
		}
	}  // namespace

	std::optional<std::string> choose_root(std::span<std::string const> names) {
		std::string const* house = nullptr;
		size_t houses = 0;
		for (auto const& name : names) {
			if (!is_house(name)) continue;
			house = &name;
			++houses;
		}
		if (houses == 1) return *house;

		for (auto const index : index_names) {
			if (std::ranges::find(names, index) != names.end()) return std::string{index};
		}
		return std::nullopt;
	}

	std::expected<fs::path, std::string> root_file(fs::path const& path) {
		auto const full = normalized(path);

		std::error_code ec{};
		auto const status = fs::status(full, ec);
		if (!fs::exists(status)) return std::unexpected{"the project does not exist"s};
		if (fs::is_regular_file(status)) return full;
		if (fs::is_directory(status)) return root_file_in(full);
		return std::unexpected{"the project needs to be a file or a directory"s};
	}
}  // namespace plans
