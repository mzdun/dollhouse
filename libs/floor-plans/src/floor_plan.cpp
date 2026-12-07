// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <plans/floor_plan.hpp>

#include <array>
#include <concepts>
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
		using read::items;
		using yaml::view;

		std::optional<wall_side> side_of(ryml::ConstNodeRef const& node) {
			auto const value = read::text(node);
			if (value == "left"sv) return wall_side::left;
			if (value == "right"sv) return wall_side::right;
			return std::nullopt;
		}

		// the value of an optional property: `fallback` when not given,
		// nothing when given in a wrong shape
		template <typename Value, typename Reader>
		std::optional<Value> optional_of(ryml::ConstNodeRef const& node, Value fallback, Reader&& reader) {
			if (node.invalid()) return fallback;
			return reader(node);
		}

		// --- transforms ---

		// the unit of an axis of the step, chosen by the type of its member,
		// so that a step cannot get a number in another unit
		template <typename Step>
		using axis_t = typename decltype(Step::x)::value_type;

		template <typename Step>
		std::optional<axis_t<Step>> axis_of(ryml::ConstNodeRef const& node) {
			auto const value = read::number(node);
			if constexpr (std::same_as<axis_t<Step>, length>) {
				return value.transform(as_cm);
			} else if constexpr (std::same_as<axis_t<Step>, angle>) {
				return value.transform(as_deg);
			} else {
				static_assert(std::same_as<axis_t<Step>, double>);
				return value;
			}
		}

		// a single number, for `translate.x` and the like
		template <typename Step, auto Axis>
		std::optional<transform_step> single_axis_of(ryml::ConstNodeRef const& node) {
			auto const value = axis_of<Step>(node);
			if (!value) return std::nullopt;
			Step result{};
			result.*Axis = *value;
			return result;
		}

		struct axis_key {
			std::string_view key;
			std::optional<transform_step> (*read)(ryml::ConstNodeRef const&);
		};

		constexpr std::array axis_keys{
		    axis_key{"translate.x"sv, single_axis_of<translation, &translation::x>},
		    axis_key{"translate.y"sv, single_axis_of<translation, &translation::y>},
		    axis_key{"translate.vert"sv, single_axis_of<translation, &translation::vert>},
		    axis_key{"rotate.x"sv, single_axis_of<rotation, &rotation::x>},
		    axis_key{"rotate.y"sv, single_axis_of<rotation, &rotation::y>},
		    axis_key{"rotate.vert"sv, single_axis_of<rotation, &rotation::vert>},
		    axis_key{"scale.x"sv, single_axis_of<scaling, &scaling::x>},
		    axis_key{"scale.y"sv, single_axis_of<scaling, &scaling::y>},
		    axis_key{"scale.vert"sv, single_axis_of<scaling, &scaling::vert>},
		};

		// `{x, y, vert}`, at least one of them
		template <typename Step>
		std::optional<transform_step> axes_of(ryml::ConstNodeRef const& node) {
			if (!node.is_map() || node.num_children() == 0) return std::nullopt;
			Step result{};
			for (auto const item : node.children()) {
				auto const key = view(item.key());
				auto const value = axis_of<Step>(item);
				if (!value) return std::nullopt;
				if (key == "x"sv) {
					result.x = value;
				} else if (key == "y"sv) {
					result.y = value;
				} else if (key == "vert"sv) {
					result.vert = value;
				} else {
					return std::nullopt;
				}
			}
			return result;
		}

		std::optional<transform_step> translate_of(ryml::ConstNodeRef const& node) {
			if (auto const pos = read::point_in_cm(node)) return translation{.x = pos->x, .y = pos->y};
			if (!node.is_map() || node.num_children() == 0) return std::nullopt;

			translation result{};
			for (auto const item : node.children()) {
				auto const key = view(item.key());
				if (key == "pos"sv) {
					auto const pos = read::point_in_cm(item);
					if (!pos) return std::nullopt;
					result.x = pos->x;
					result.y = pos->y;
				} else if (key == "vert"sv) {
					result.vert = axis_of<translation>(item);
					if (!result.vert) return std::nullopt;
				} else {
					return std::nullopt;
				}
			}
			return result;
		}

		std::optional<transform_step> scale_of(ryml::ConstNodeRef const& node) {
			if (auto const factor = read::number(node)) return scaling{.x = factor, .y = factor, .vert = factor};
			if (auto const pair = read::point(node)) return scaling{.x = pair->x, .y = pair->y};
			return axes_of<scaling>(node);
		}

		std::optional<transform_step> step_of(ryml::ConstNodeRef const& node) {
			if (!node.is_map() || node.num_children() != 1) return std::nullopt;
			auto const item = node.first_child();
			auto const key = view(item.key());

			if (key == "translate"sv) return translate_of(item);
			if (key == "rotate"sv) return axes_of<rotation>(item);
			if (key == "scale"sv) return scale_of(item);
			for (auto const& [name, read] : axis_keys) {
				if (key == name) return read(item);
			}
			return std::nullopt;
		}

		std::optional<transform_list> transform_of(ryml::ConstNodeRef const& node) {
			if (node.invalid()) return transform_list{};
			if (!node.is_seq()) return std::nullopt;
			transform_list result{};
			for (auto const& item : items(node)) {
				auto step = step_of(item);
				if (!step) return std::nullopt;
				result.push_back(*step);
			}
			return result;
		}

		// --- wires ---

		// `<object>.<slot>`, `<object>`, `.<slot>` or empty; neither part
		// with a `/` or another `.`
		std::optional<slot_name> slot_name_of(std::string_view text) {
			if (text.contains('/')) return std::nullopt;
			auto const dot = text.find('.');
			if (dot == std::string_view::npos) return slot_name{.object = std::string{text}};

			auto const slot = text.substr(dot + 1);
			if (slot.empty() || slot.contains('.')) return std::nullopt;
			return slot_name{.object = std::string{text.substr(0, dot)}, .slot = std::string{slot}};
		}

		// `<node>` or `<node>/<input>`, where the input names an object, or
		// a slot, or both
		std::optional<wire_target> target_of(source_file const& file, ryml::ConstNodeRef const& node) {
			auto const text = read::text(node);
			if (!text) return std::nullopt;

			auto const reference = std::string_view{*text};
			auto const slash = reference.find('/');
			auto const name = reference.substr(0, slash);
			if (name.empty()) return std::nullopt;

			wire_target result{.node = std::string{name}, .where = file.where(node)};
			if (slash == std::string_view::npos) return result;

			auto const input = slot_name_of(reference.substr(slash + 1));
			if (!input || (input->object.empty() && !input->slot)) return std::nullopt;
			result.input = *input;
			return result;
		}

		std::optional<wire> wire_of(source_file const& file, ryml::ConstNodeRef const& node) {
			auto output = slot_name_of(view(node.key()));
			if (!output) return std::nullopt;

			wire result{.output = std::move(*output), .where = file.where(node)};
			auto targets = items(node);
			if (targets.empty()) {
				if (node.is_seq()) return std::nullopt;
				targets.push_back(node);
			}
			for (auto const& item : targets) {
				auto target = target_of(file, item);
				if (!target) return std::nullopt;
				result.inputs.push_back(std::move(*target));
			}
			return result;
		}

		// a wire of a wrong shape is left out, and the others are kept
		std::vector<wire> wires_of(source_file const& file, ryml::ConstNodeRef const& node) {
			std::vector<wire> result{};
			if (node.invalid() || !node.is_map()) return result;
			for (auto const item : node.children()) {
				if (auto wire = wire_of(file, item)) result.push_back(std::move(*wire));
			}
			return result;
		}

		// --- walls ---

		std::optional<measurement_line> measurement_of(ryml::ConstNodeRef const& node) {
			auto const value = read::text(node);
			if (value == "inner"sv) return measurement_line::inner;
			if (value == "left"sv) return measurement_line::left;
			if (value == "right"sv) return measurement_line::right;
			return std::nullopt;
		}

		std::optional<std::variant<point_2d, wall_reference>> origin_of(ryml::ConstNodeRef const& node) {
			if (auto const point = read::point_in_cm(node)) return *point;
			if (node.invalid() || !node.is_map()) return std::nullopt;

			auto from = read::name(child(node, "from"sv));
			auto const offset = optional_of(child(node, "offset"sv), 0.0, read::number).transform(as_cm);
			if (!from || !offset) return std::nullopt;

			wall_reference result{.from = std::move(*from), .offset = *offset};
			if (auto const side = child(node, "side"sv); !side.invalid()) {
				result.side = side_of(side);
				if (!result.side) return std::nullopt;
			}
			if (auto const anchor = child(node, "anchor"sv); !anchor.invalid()) {
				auto const line = measurement_of(anchor);
				if (!line) return std::nullopt;
				result.anchor = *line;
			}
			return result;
		}

		std::optional<std::variant<angle, wall_side>> direction_of(ryml::ConstNodeRef const& node) {
			if (auto const angle = read::number(node)) return as_deg(*angle);
			if (auto const side = side_of(node)) return *side;
			return std::nullopt;
		}

		std::optional<opening::direction> opens_of(ryml::ConstNodeRef const& node) {
			auto const value = read::text(node);
			if (value == "to-left"sv) return opening::direction::to_left;
			if (value == "to-right"sv) return opening::direction::to_right;
			return std::nullopt;
		}

		std::optional<opening> opening_of(source_file const& file, ryml::ConstNodeRef const& node) {
			if (!node.is_map()) return std::nullopt;

			auto const offset = read::number(child(node, "offset"sv)).transform(as_cm);
			auto const size = read::size_in_cm(child(node, "size"sv));
			if (!offset || !size) return std::nullopt;

			opening result{
			    .name = read::node_name(child(node, "name"sv)).value_or(std::string{}),
			    .where = file.where(node),
			    .offset = *offset,
			    .measured_side = side_of(child(node, "measured-side"sv)),
			    .width = size->width,
			    .height = size->height,
			    .elevation = read::not_negative(child(node, "elevation"sv)).transform(as_cm).value_or(0.0_cm),
			    .model = read::name(child(node, "model"sv)),
			    .side = side_of(child(node, "side"sv)).value_or(wall_side::right),
			    .opens = opens_of(child(node, "opens"sv)).value_or(opening::direction::to_left),
			    .state = read::name(child(node, "state"sv)),
			    .wires = wires_of(file, child(node, "wires"sv)),
			};
			return result;
		}

		std::optional<wall> wall_of(named_entry const& item) {
			auto const& node = item.value.node;
			if (!item.value.file || node.invalid() || !node.is_map()) return std::nullopt;
			auto const& file = *item.value.file;

			auto origin = origin_of(child(node, "origin"sv));
			auto const direction = direction_of(child(node, "direction"sv));
			auto const length = read::positive(child(node, "length"sv)).transform(as_cm);
			if (!origin || !direction || !length) return std::nullopt;

			wall result{
			    .name = item.name,
			    .where = item.value.where(),
			    .origin = std::move(*origin),
			    .direction = *direction,
			    .length = *length,
			    .measurement = measurement_of(child(node, "measurement"sv)).value_or(measurement_line::inner),
			    .width = read::positive(child(node, "width"sv)).transform(as_cm),
			    .height = read::positive(child(node, "height"sv)).transform(as_cm),
			    .elevation = read::not_negative(child(node, "elevation"sv)).transform(as_cm).value_or(0.0_cm),
			    .invisible = read::boolean(child(node, "invisible"sv)).value_or(false),
			};
			for (auto const& opening : items(child(node, "openings"sv))) {
				if (auto value = opening_of(file, opening)) result.openings.push_back(std::move(*value));
			}
			return result;
		}

		// --- rooms ---

		std::optional<room> room_of(named_entry const& item) {
			auto const& node = item.value.node;
			if (node.invalid() || !node.is_map()) return std::nullopt;

			auto touches = read::names(child(node, "touches"sv));
			if (!touches || touches->empty()) return std::nullopt;

			room result{
			    .name = item.name,
			    .where = item.value.where(),
			    .touches = std::move(*touches),
			    .avoids = read::names(child(node, "avoids"sv)).value_or(std::vector<std::string>{}),
			    .materials = read::face_materials_of(child(node, "materials"sv)),
			    .plinth = read::strip_override_of(child(node, "plinth"sv)),
			    .molding = read::strip_override_of(child(node, "molding"sv)),
			};

			if (auto const faces = child(node, "faces"sv); !faces.invalid() && faces.is_map()) {
				for (auto const face : faces.children()) {
					if (!face.is_map()) continue;
					auto const wall = std::string{view(face.key())};
					if (wall.empty()) continue;
					result.faces.insert_or_assign(wall,
					                              face_override{
					                                  .material = read::name(child(face, "material"sv)),
					                                  .plinth = read::strip_override_of(child(face, "plinth"sv)),
					                                  .molding = read::strip_override_of(child(face, "molding"sv)),
					                              });
				}
			}
			return result;
		}

		// --- models and nodes ---

		std::optional<model> model_of(named_entry const& item) {
			auto const& node = item.value.node;
			if (!item.value.file || item.name.empty() || node.invalid()) return std::nullopt;
			auto const& file = *item.value.file;

			model result{.name = item.name, .where = item.value.where()};
			if (auto path = read::path(file, node)) {
				result.file = std::move(*path);
				return result;
			}

			if (!node.is_map()) return std::nullopt;
			auto path = read::path(file, child(node, "file"sv));
			auto const transform = child(node, "transform"sv);
			if (!path || transform.invalid()) return std::nullopt;
			auto setup = transform_of(transform);
			if (!setup) return std::nullopt;

			result.file = std::move(*path);
			result.setup = std::move(*setup);
			return result;
		}

		std::optional<node> node_of(source_file const& file, ryml::ConstNodeRef const& item) {
			if (item.invalid() || !item.is_map()) return std::nullopt;

			auto transform = transform_of(child(item, "transform"sv));
			if (!transform) return std::nullopt;

			node result{
			    .name = read::node_name(child(item, "name"sv)).value_or(std::string{}),
			    .where = file.where(item),
			    .room = read::name(child(item, "room"sv)),
			    .transform = std::move(*transform),
			    .model = read::name(child(item, "model"sv)),
			    .state = read::name(child(item, "state"sv)),
			    .wires = wires_of(file, child(item, "wires"sv)),
			};
			for (auto const& child_node : items(child(item, "children"sv))) {
				if (auto value = node_of(file, child_node)) result.children.push_back(std::move(*value));
			}
			return result;
		}
	}  // namespace

	loaded_floor_plan read_floor_plan(project const& project, std::shared_ptr<material_library const> materials) {
		loaded_floor_plan result{};

		result.walls.reserve(project.walls.size());
		for (auto const& item : project.walls) {
			if (auto value = wall_of(item)) result.walls.push_back(std::move(*value));
		}

		result.rooms.reserve(project.rooms.size());
		for (auto const& item : project.rooms) {
			if (auto value = room_of(item)) result.rooms.push_back(std::move(*value));
		}

		for (auto const& item : project.models) {
			if (auto value = model_of(item)) result.models.insert_or_assign(value->name, std::move(*value));
		}

		result.nodes.reserve(project.nodes.size());
		for (auto const& item : project.nodes) {
			if (!item.file) continue;
			if (auto value = node_of(*item.file, item.node)) result.nodes.push_back(std::move(*value));
		}

		result.materials = materials ? std::move(materials) : std::make_shared<material_library const>();
		return result;
	}
}  // namespace plans
