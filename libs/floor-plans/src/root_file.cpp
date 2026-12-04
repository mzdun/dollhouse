// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <plans/root_file.hpp>

#include <array>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>

namespace plans {
	using namespace std::literals;
	namespace fs = std::filesystem;

	namespace {
		// in the order they are looked for, after the only `.house` file
		constexpr std::array index_names{u8"index.house"sv, u8"index.yaml"sv, u8"index.yml"sv, u8"index.json"sv};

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
			std::optional<fs::path> house{};
			size_t houses{0};
			std::array<bool, index_names.size()> found{};

			std::error_code ec{};
			for (fs::directory_iterator it{directory, ec}, end{}; !ec && it != end; it.increment(ec)) {
				std::error_code ignored{};
				if (!it->is_regular_file(ignored)) continue;

				auto const name = it->path().filename();
				if (name.extension().u8string() == u8".house"sv) {
					++houses;
					house = it->path();
				}
				for (size_t index = 0; index < index_names.size(); ++index) {
					if (name.u8string() == index_names[index]) found[index] = true;
				}
			}
			if (ec) return std::unexpected{std::format("the directory cannot be listed: {}", ec.message())};

			if (houses == 1) return *house;
			for (size_t index = 0; index < index_names.size(); ++index) {
				if (found[index]) return directory / index_names[index];
			}

			return std::unexpected{
			    houses > 1 ? "the directory has more than one .house file, and no index.house, index.yaml, "
			                 "index.yml or index.json"s
			               : "the directory has no .house file, and no index.yaml, index.yml or index.json"s};
		}
	}  // namespace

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
