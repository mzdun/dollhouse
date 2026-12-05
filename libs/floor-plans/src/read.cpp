// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include "read.hpp"

#include <charconv>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <plans/paths.hpp>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace plans::read {
	using namespace std::literals;

	bool is_number(ryml::ConstNodeRef const& node) {
		if (node.invalid()) return false;
		auto const kind = yaml::kind_of(node);
		return kind == yaml::kind::integer || kind == yaml::kind::number;
	}

	std::optional<double> number(ryml::ConstNodeRef const& node) {
		if (!is_number(node)) return std::nullopt;
		return yaml::number(node);
	}

	std::optional<double> number_in(ryml::ConstNodeRef const& node, double min, double max) {
		auto const value = number(node);
		if (!value || *value < min || *value > max) return std::nullopt;
		return value;
	}

	std::optional<double> positive(ryml::ConstNodeRef const& node) {
		auto const value = number(node);
		if (!value || *value <= 0.0) return std::nullopt;
		return value;
	}

	std::optional<double> not_negative(ryml::ConstNodeRef const& node) {
		auto const value = number(node);
		if (!value || *value < 0.0) return std::nullopt;
		return value;
	}

	std::optional<bool> boolean(ryml::ConstNodeRef const& node) {
		if (node.invalid() || yaml::kind_of(node) != yaml::kind::boolean) return std::nullopt;
		return yaml::boolean(node);
	}

	std::optional<std::string> text(ryml::ConstNodeRef const& node) {
		if (node.invalid() || yaml::kind_of(node) != yaml::kind::string) return std::nullopt;
		return yaml::scalar(node);
	}

	std::optional<std::string> name(ryml::ConstNodeRef const& node) {
		auto result = text(node);
		if (!result || result->empty()) return std::nullopt;
		return result;
	}

	std::optional<std::string> node_name(ryml::ConstNodeRef const& node) {
		auto result = name(node);
		if (!result || result->contains('/')) return std::nullopt;
		return result;
	}

	std::optional<std::vector<std::string>> names(ryml::ConstNodeRef const& node) {
		if (node.invalid() || !node.is_seq()) return std::nullopt;
		std::vector<std::string> result{};
		for (auto const& item : items(node)) {
			auto value = name(item);
			if (!value) return std::nullopt;
			result.push_back(std::move(*value));
		}
		return result;
	}

	std::optional<glm::dvec2> point(ryml::ConstNodeRef const& node) {
		auto const pair = items(node);
		if (pair.size() != 2) return std::nullopt;
		auto const x = number(pair[0]);
		auto const y = number(pair[1]);
		if (!x || !y) return std::nullopt;
		return glm::dvec2{*x, *y};
	}

	std::optional<point_2d> point_in_cm(ryml::ConstNodeRef const& node) {
		return point(node).transform([](glm::dvec2 const& pt) { return point_2d{.x = as_cm(pt.x), .y = as_cm(pt.y)}; });
	}

	std::optional<size_2d> size_in_cm(ryml::ConstNodeRef const& node) {
		auto const pair = items(node);
		if (pair.size() != 2) return std::nullopt;
		auto const width = positive(pair[0]).transform(as_cm);
		auto const height = positive(pair[1]).transform(as_cm);
		if (!width || !height) return std::nullopt;
		return size_2d{.width = *width, .height = *height};
	}

	namespace {
		std::optional<std::uint8_t> hex_byte(std::string_view digits) {
			unsigned value{};
			auto const [end, ec] = std::from_chars(digits.data(), digits.data() + digits.size(), value, 16);
			if (ec != std::errc{} || end != digits.data() + digits.size()) return std::nullopt;
			return static_cast<std::uint8_t>(value);
		}

		std::optional<std::uint8_t> byte(ryml::ConstNodeRef const& node) {
			if (node.invalid() || yaml::kind_of(node) != yaml::kind::integer) return std::nullopt;
			auto const value = yaml::number(node);
			if (!value || *value < 0.0 || *value > 255.0) return std::nullopt;
			return static_cast<std::uint8_t>(*value);
		}
	}  // namespace

	std::optional<plans::color> color(ryml::ConstNodeRef const& node) {
		if (auto const hex = text(node)) {
			if (hex->size() != 7 || hex->front() != '#') return std::nullopt;
			auto const digits = std::string_view{*hex}.substr(1);
			// from_chars would take a sign
			for (auto const c : digits) {
				if (c == '+' || c == '-') return std::nullopt;
			}
			auto const r = hex_byte(digits.substr(0, 2));
			auto const g = hex_byte(digits.substr(2, 2));
			auto const b = hex_byte(digits.substr(4, 2));
			if (!r || !g || !b) return std::nullopt;
			return plans::color{*r, *g, *b};
		}

		auto const rgb = items(node);
		if (rgb.size() != 3) return std::nullopt;
		auto const r = byte(rgb[0]);
		auto const g = byte(rgb[1]);
		auto const b = byte(rgb[2]);
		if (!r || !g || !b) return std::nullopt;
		return plans::color{*r, *g, *b};
	}

	std::optional<resource> path(source_file const& file, ryml::ConstNodeRef const& node) {
		auto const value = text(node);
		if (!value) return std::nullopt;
		auto const relative = project_path(*value);
		if (!relative || relative->empty()) return std::nullopt;
		return resource{.path = (file.directory() / *relative).lexically_normal(), .where = file.where(node)};
	}

	namespace {
		std::optional<std::vector<profile_point>> profile_of(ryml::ConstNodeRef const& node) {
			auto const list = items(node);
			if (list.empty()) return std::nullopt;

			// [<depth>, <height>]
			if (list.size() == 2 && is_number(list[0]) && is_number(list[1])) {
				auto const depth = positive(list[0]).transform(as_cm);
				auto const height = positive(list[1]).transform(as_cm);
				if (!depth || !height) return std::nullopt;
				return std::vector{profile_point{.depth = *depth, .height = 0_cm},
				                   profile_point{.depth = *depth, .height = *height},
				                   profile_point{.depth = 0_cm, .height = *height}};
			}

			std::vector<profile_point> result{};
			result.reserve(list.size());
			for (auto const& item : list) {
				auto const pair = items(item);
				if (pair.size() != 2) return std::nullopt;
				auto const depth = not_negative(pair[0]).transform(as_cm);
				auto const height = not_negative(pair[1]).transform(as_cm);
				if (!depth || !height) return std::nullopt;
				if (result.empty() && *height > 0.0_cm) {
					result.push_back({.depth = *depth, .height = 0.0_cm});
				}
				result.push_back({.depth = *depth, .height = *height});
			}

			if (!result.empty() && result.back().depth > 0.0_cm) {
				result.push_back({.depth = 0.0_cm, .height = result.back().height});
			}
			return result;
		}
	}  // namespace

	std::optional<strip> strip_of(ryml::ConstNodeRef const& node) {
		if (node.invalid() || !node.is_map()) return std::nullopt;
		auto profile = profile_of(child(node, "profile"sv));
		if (!profile) return std::nullopt;

		strip result{.profile = std::move(*profile)};
		if (auto const material = child(node, "material"sv); !material.invalid()) {
			result.material = name(material);
			if (!result.material) return std::nullopt;
		}
		return result;
	}

	strip_override strip_override_of(ryml::ConstNodeRef const& node) {
		if (text(node) == "none"sv) return {.use = strip_override::mode::none};
		if (auto own = strip_of(node)) return {.use = strip_override::mode::own, .own = std::move(*own)};
		return {};
	}

	face_materials face_materials_of(ryml::ConstNodeRef const& node) {
		face_materials result{};
		if (node.invalid() || !node.is_map()) return result;
		result.floor = name(child(node, "floor"sv));
		result.walls = name(child(node, "walls"sv));
		result.ceiling = name(child(node, "ceiling"sv));
		return result;
	}

	std::optional<entry> find(std::map<std::string, entry, std::less<>> const& section, std::string_view key) {
		auto const it = section.find(key);
		if (it == section.end()) return std::nullopt;
		return it->second;
	}
}  // namespace plans::read
