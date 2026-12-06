// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <plans/materials.hpp>

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "read.hpp"

namespace plans {
	using namespace std::literals;

	namespace {
		using read::child;

		// grout narrower than this is treated as if it was not used
		constexpr length min_grout_width = 0.1_cm;

		// roughness, metallic and alpha
		std::optional<double> unit(ryml::ConstNodeRef const& node, double fallback, bool& valid) {
			if (node.invalid()) return fallback;
			auto const value = read::number_in(node, 0.0, 1.0);
			if (!value) valid = false;
			return value;
		}

		std::optional<paint> paint_of(ryml::ConstNodeRef const& node) {
			auto const color = read::color(child(node, "color"sv));
			if (!color) return std::nullopt;

			bool valid = true;
			auto const alpha = unit(child(node, "alpha"sv), 1.0, valid);
			auto const roughness = unit(child(node, "roughness"sv), 1.0, valid);
			auto const metallic = unit(child(node, "metallic"sv), 0.0, valid);
			if (!valid) return std::nullopt;

			return paint{.color = *color, .alpha = *alpha, .roughness = *roughness, .metallic = *metallic};
		}

		// nothing in `result` for a grout too narrow to be used
		bool grout_of(ryml::ConstNodeRef const& node, std::optional<grout>& result) {
			if (node.invalid()) return true;
			if (!node.is_map()) return false;

			auto const width = read::not_negative(child(node, "width"sv)).transform(as_cm);
			auto const color = read::color(child(node, "color"sv));
			if (!width || !color) return false;

			auto depth = grout::default_depth;
			if (auto const value = child(node, "depth"sv); !value.invalid()) {
				auto const given = read::not_negative(value).transform(as_cm);
				if (!given) return false;
				depth = *given;
			}

			if (*width >= min_grout_width) result = grout{.width = *width, .color = *color, .depth = depth};
			return true;
		}

		std::optional<tiles> tiles_of(source_file const& file, ryml::ConstNodeRef const& node) {
			auto const size = read::size_in_cm(child(node, "size"sv));
			auto texture = read::path(file, child(node, "texture"sv));
			if (!size || !texture) return std::nullopt;

			tiles result{.size = *size, .texture = std::move(*texture)};

			if (auto const bumps = child(node, "bumps"sv); !bumps.invalid()) {
				result.bumps = read::path(file, bumps);
				if (!result.bumps) return std::nullopt;
			}

			bool valid = true;
			auto const roughness = unit(child(node, "roughness"sv), 1.0, valid);
			auto const metallic = unit(child(node, "metallic"sv), 0.0, valid);
			if (!valid) return std::nullopt;
			result.roughness = *roughness;
			result.metallic = *metallic;

			for (auto const& [key, offset] :
			     {std::pair{"offset.x"sv, &tiles::offset_x}, std::pair{"offset.y"sv, &tiles::offset_y}}) {
				auto const value = child(node, key);
				if (value.invalid()) continue;
				result.*offset = read::number(value).transform(as_cm);
				if (!(result.*offset)) return std::nullopt;
			}
			if (result.offset_x && result.offset_y) return std::nullopt;

			if (!grout_of(child(node, "grout"sv), result.grout)) return std::nullopt;
			return result;
		}

		std::optional<material> material_of(named_entry const& item) {
			auto const& node = item.value.node;
			if (!item.value.file || node.invalid() || !node.is_map()) return std::nullopt;

			auto name = read::name(child(node, "name"sv));
			auto const type = read::text(child(node, "type"sv));
			if (!name || !type) return std::nullopt;

			material result{.name = std::move(*name), .where = item.value.where()};
			if (auto const description = child(node, "description"sv); !description.invalid()) {
				auto text = read::text(description);
				if (!text) return std::nullopt;
				result.description = std::move(*text);
			}
			if (*type == "paint"sv) {
				auto look = paint_of(node);
				if (!look) return std::nullopt;
				result.look = *look;
			} else if (*type == "tiles"sv) {
				auto look = tiles_of(*item.value.file, node);
				if (!look) return std::nullopt;
				result.look = std::move(*look);
			} else {
				return std::nullopt;
			}
			return result;
		}
	}  // namespace

	std::shared_ptr<material_library const> read_materials(project const& project) {
		auto result = std::make_shared<material_library>();
		for (auto const& item : project.materials) {
			auto material = material_of(item);
			if (!material) continue;
			// read_project() kept the last of the entries of one name
			auto key = material->name;
			result->insert_or_assign(std::move(key), std::move(*material));
		}
		return result;
	}
}  // namespace plans
