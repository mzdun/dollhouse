// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <plans/settings.hpp>

#include <algorithm>
#include <array>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "read.hpp"

namespace plans {
	using namespace std::literals;

	namespace {
		using read::child;

		// --- defaults ---

		house_defaults defaults_of(project const& project) {
			house_defaults result{};
			auto const& section = project.defaults;
			if (auto const value = read::find(section, "wall-width"sv))
				result.wall_width = read::positive(value->node).transform(as_cm);
			if (auto const value = read::find(section, "wall-height"sv))
				result.wall_height = read::positive(value->node).transform(as_cm);
			if (auto const value = read::find(section, "materials"sv))
				result.materials = read::face_materials_of(value->node);
			if (auto const value = read::find(section, "plinth"sv)) result.plinth = read::strip_of(value->node);
			if (auto const value = read::find(section, "molding"sv)) result.molding = read::strip_of(value->node);
			return result;
		}

		// --- sky box ---

		struct compass_point {
			std::string_view name;
			angle yaw;
		};

		constexpr std::array compass_rose{
		    compass_point{"N"sv, 0.0_deg},     compass_point{"NNE"sv, 22.5_deg},  compass_point{"NE"sv, 45.0_deg},
		    compass_point{"ENE"sv, 67.5_deg},  compass_point{"E"sv, 90.0_deg},    compass_point{"ESE"sv, 112.5_deg},
		    compass_point{"SE"sv, 135.0_deg},  compass_point{"SSE"sv, 157.5_deg}, compass_point{"S"sv, 180.0_deg},
		    compass_point{"SSW"sv, 202.5_deg}, compass_point{"SW"sv, 225.0_deg},  compass_point{"WSW"sv, 247.5_deg},
		    compass_point{"W"sv, 270.0_deg},   compass_point{"WNW"sv, 292.5_deg}, compass_point{"NW"sv, 315.0_deg},
		    compass_point{"NNW"sv, 337.5_deg},
		};

		std::optional<angle> yaw_of(ryml::ConstNodeRef const& node) {
			if (read::is_number(node)) return read::number(node).transform(as_deg);
			auto const point = read::text(node);
			if (!point) return std::nullopt;
			auto const it = std::ranges::find(compass_rose, *point, &compass_point::name);
			if (it == compass_rose.end()) return std::nullopt;
			return it->yaw;
		}

		std::optional<sunlight> sun_of(ryml::ConstNodeRef const& node) {
			if (node.invalid()) return sunlight{};
			if (!node.is_map()) return std::nullopt;
			return sunlight{
			    .yaw = yaw_of(child(node, "yaw"sv)),
			    .pitch = read::number_in(child(node, "pitch"sv), -90.0, 90.0).transform(as_deg),
			    .intensity = read::not_negative(child(node, "intensity"sv)),
			    .ambience = read::not_negative(child(node, "ambience"sv)),
			};
		}

		constexpr std::array cube_sides{"left"sv, "right"sv, "back"sv, "front"sv, "down"sv, "up"sv};

		std::optional<std::vector<resource>> cube_of(source_file const& file, ryml::ConstNodeRef const& node) {
			if (!node.is_map()) return std::nullopt;
			std::vector<resource> result{};
			result.reserve(cube_sides.size());
			for (auto const side : cube_sides) {
				auto image = read::path(file, child(node, side));
				if (!image) return std::nullopt;
				result.push_back(std::move(*image));
			}
			return result;
		}

		struct layout_key {
			std::string_view key;
			sky::layout kind;
		};

		constexpr std::array layouts{
		    layout_key{"cube"sv, sky::layout::cube},
		    layout_key{"cross"sv, sky::layout::cross},
		    layout_key{"panorama"sv, sky::layout::panorama},
		    layout_key{"hdri"sv, sky::layout::hdri},
		};

		std::optional<sky> sky_of(entry const& value) {
			if (!value.file || value.node.invalid() || !value.node.is_map()) return std::nullopt;
			auto const& file = *value.file;

			// exactly one of the layouts
			std::optional<layout_key> found{};
			for (auto const& layout : layouts) {
				if (child(value.node, layout.key).invalid()) continue;
				if (found) return std::nullopt;
				found = layout;
			}
			if (!found) return std::nullopt;

			auto const pictures_node = child(value.node, found->key);
			std::optional<std::vector<resource>> pictures{};
			if (found->kind == sky::layout::cube) {
				pictures = cube_of(file, pictures_node);
			} else if (auto image = read::path(file, pictures_node)) {
				pictures = std::vector{std::move(*image)};
			}
			if (!pictures) return std::nullopt;

			auto sun = sun_of(child(value.node, "sun"sv));
			if (!sun) return std::nullopt;

			return sky{.kind = found->kind, .pictures = std::move(*pictures), .sun = std::move(*sun)};
		}

		// --- cameras ---

		std::optional<camera> camera_of(named_entry const& item) {
			auto const& node = item.value.node;
			if (node.invalid() || !node.is_map()) return std::nullopt;

			auto name = read::name(child(node, "name"sv));
			auto const offset = read::point_in_cm(child(node, "offset"sv));
			if (!name || !offset) return std::nullopt;

			camera result{.name = std::move(*name), .where = item.value.where(), .offset = *offset};
			result.room = read::name(child(node, "room"sv));
			result.elevation =
			    read::number(child(node, "elevation"sv)).transform(as_cm).value_or(camera::default_elevation);
			result.yaw = read::number(child(node, "yaw"sv)).transform(as_deg).value_or(0.0_deg);
			result.pitch = read::number_in(child(node, "pitch"sv), -90.0, 90.0).transform(as_deg).value_or(0.0_deg);
			result.roll = read::number(child(node, "roll"sv)).transform(as_deg).value_or(0.0_deg);
			auto const fovy = read::number(child(node, "fovy"sv));
			if (fovy && *fovy > 0.0 && *fovy < 180.0) result.fovy = as_deg(*fovy);
			return result;
		}
	}  // namespace

	settings read_settings(project const& project, std::shared_ptr<material_library const> materials) {
		settings result{};
		if (auto const value = read::find(project.top, "title"sv)) result.title = read::text(value->node);
		if (auto const value = read::find(project.top, "north"sv)) {
			if (auto const north = read::number(value->node)) result.north = as_deg(*north);
		}
		result.defaults = defaults_of(project);
		if (project.sky_box) result.sky_box = sky_of(*project.sky_box);
		for (auto const& item : project.cameras) {
			if (auto camera = camera_of(item)) result.cameras.push_back(std::move(*camera));
		}
		result.materials = materials ? std::move(materials) : std::make_shared<material_library const>();
		return result;
	}
}  // namespace plans
