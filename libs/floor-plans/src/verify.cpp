// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <plans/verify.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <format>
#include <functional>
#include <map>
#include <optional>
#include <plans/json_schema.hpp>
#include <plans/paths.hpp>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "yaml.hpp"

namespace plans {
	using namespace std::literals;

	namespace {
		using yaml::scalar;
		using yaml::view;

		ryml::ConstNodeRef child(ryml::ConstNodeRef const& node, std::string_view key) {
			if (node.invalid() || !node.is_map()) return {};
			return node.find_child(ryml::csubstr{key.data(), key.size()});
		}

		bool has(ryml::ConstNodeRef const& node, std::string_view key) { return !child(node, key).invalid(); }

		// the items of a list, or nothing for another shape
		std::vector<ryml::ConstNodeRef> items(ryml::ConstNodeRef const& node) {
			std::vector<ryml::ConstNodeRef> result{};
			if (node.invalid() || !node.is_seq()) return result;
			for (auto const item : node.children())
				result.push_back(item);
			return result;
		}

		// the entries of a mapping, or nothing for another shape
		std::vector<ryml::ConstNodeRef> entries(ryml::ConstNodeRef const& node) {
			std::vector<ryml::ConstNodeRef> result{};
			if (node.invalid() || !node.is_map()) return result;
			for (auto const item : node.children())
				result.push_back(item);
			return result;
		}

		// a name, from a scalar
		std::optional<std::string> name_of(ryml::ConstNodeRef const& node) {
			if (node.invalid() || node.is_map() || node.is_seq()) return std::nullopt;
			return scalar(node);
		}

		using name_set = std::set<std::string, std::less<>>;

		name_set names_of(std::vector<named_entry> const& section) {
			name_set result{};
			for (auto const& item : section) {
				if (!item.name.empty()) result.insert(item.name);
			}
			return result;
		}

		// (-180, 180]
		double normalized(double angle) {
			angle = std::fmod(angle, 360.0);
			if (angle <= -180.0) angle += 360.0;
			if (angle > 180.0) angle -= 360.0;
			return angle;
		}

		constexpr double angle_epsilon = 1e-9;

		// a node, or an opening, by its name
		struct named_place {
			std::string_view what{};
			location where{};
			// an opening without a model fills no node to wire to
			bool has_node{true};
		};

		class verifier {
		public:
			explicit verifier(project& project) : project_{project} {}

			void run() {
				check_files();
				if (project_.files.empty()) return;
				check_required();
				collect_names();
				check_references();
				check_walls();
				check_rooms();
			}

		private:
			void error(location where, std::string message) {
				project_.diagnostics.push_back(
				    {.level = severity::error, .where = std::move(where), .message = std::move(message)});
			}

			void warning(location where, std::string message) {
				project_.diagnostics.push_back(
				    {.level = severity::warning, .where = std::move(where), .message = std::move(message)});
			}

			static location where(source_file const* file, ryml::ConstNodeRef const& node) { return file->where(node); }

			void check_files() {
				name_set checked{};
				for (auto const& file : project_.files) {
					if (!checked.insert(generic_utf8(file->path())).second) continue;
					auto const root = file->root();
					// an empty file, or one with comments alone
					if (root.invalid() || yaml::kind_of(root) == yaml::kind::null) continue;
					for (auto& item : house_schema().validate(root))
						error(file->where(item.node), std::move(item.message));
				}
			}

			// the root file is read last
			void check_required() {
				location const root{.file = project_.files.back()->path()};
				if (!project_.top.contains("version"sv)) error(root, "no file of the project gives `version`"s);
				for (auto const key : {"wall-width"sv, "wall-height"sv}) {
					if (!project_.defaults.contains(key))
						error(root, std::format("no file of the project gives `{}` in `defaults`", key));
				}
			}

			// --- names of nodes and openings ---

			void collect_names() {
				for (auto const& wall : project_.walls) {
					for (auto const opening : items(child(wall.value.node, "openings"sv))) {
						add_name(wall.value.file, opening, "opening"sv, has(opening, "model"sv));
					}
				}
				for (auto const& node : project_.nodes)
					collect_node_names(node.file, node.node);
			}

			void collect_node_names(source_file const* file, ryml::ConstNodeRef const& node) {
				add_name(file, node, "node"sv, true);
				for (auto const item : items(child(node, "children"sv)))
					collect_node_names(file, item);
			}

			void add_name(source_file const* file,
			              ryml::ConstNodeRef const& owner,
			              std::string_view what,
			              bool has_node) {
				auto const name_node = child(owner, "name"sv);
				auto const name = name_of(name_node);
				if (!name) return;

				auto const here = where(file, name_node);
				auto const [it, inserted] =
				    places_.try_emplace(*name, named_place{.what = what, .where = here, .has_node = has_node});
				if (!inserted) {
					error(here, std::format("the name `{}` is already used by the {} at {}", *name, it->second.what,
					                        to_string(it->second.where)));
				}
			}

			// --- references ---

			void check_references() {
				walls_ = names_of(project_.walls);
				rooms_ = names_of(project_.rooms);
				models_ = names_of(project_.models);

				for (auto const& wall : project_.walls) {
					auto const file = wall.value.file;
					expect(file, child(child(wall.value.node, "origin"sv), "from"sv), walls_, "wall"sv);
					for (auto const opening : items(child(wall.value.node, "openings"sv))) {
						expect(file, child(opening, "model"sv), models_, "model"sv);
						check_wires(file, child(opening, "wires"sv));
					}
				}

				for (auto const& room : project_.rooms) {
					auto const file = room.value.file;
					for (auto const key : {"touches"sv, "avoids"sv}) {
						for (auto const item : items(child(room.value.node, key)))
							expect(file, item, walls_, "wall"sv);
					}
					for (auto const face : entries(child(room.value.node, "faces"sv))) {
						auto const name = std::string{view(face.key())};
						if (!walls_.contains(name))
							error(where(file, face), std::format("there is no wall `{}`", name));
					}
				}

				for (auto const& node : project_.nodes) {
					expect(node.file, child(node.node, "room"sv), rooms_, "room"sv);
					check_node(node.file, node.node);
				}

				for (auto const& camera : project_.cameras)
					expect(camera.value.file, child(camera.value.node, "room"sv), rooms_, "room"sv);
			}

			void check_node(source_file const* file, ryml::ConstNodeRef const& node) {
				expect(file, child(node, "model"sv), models_, "model"sv);
				check_wires(file, child(node, "wires"sv));
				for (auto const item : items(child(node, "children"sv)))
					check_node(file, item);
			}

			// a name of `what`, from `known`
			void expect(source_file const* file,
			            ryml::ConstNodeRef const& node,
			            name_set const& known,
			            std::string_view what) {
				auto const name = name_of(node);
				if (name && !known.contains(*name))
					error(where(file, node), std::format("there is no {} `{}`", what, *name));
			}

			void check_wires(source_file const* file, ryml::ConstNodeRef const& wires) {
				for (auto const wire : entries(wires)) {
					auto targets = items(wire);
					if (targets.empty()) targets.push_back(wire);
					for (auto const target : targets)
						check_wire_target(file, target);
				}
			}

			void check_wire_target(source_file const* file, ryml::ConstNodeRef const& target) {
				auto const reference = name_of(target);
				if (!reference) return;

				auto const node = reference->substr(0, reference->find('/'));
				auto const it = places_.find(node);
				if (it == places_.end()) {
					error(where(file, target), std::format("there is no node `{}`", node));
				} else if (!it->second.has_node) {
					error(where(file, target),
					      std::format("the opening `{}` has no model, so there is nothing to wire to", node));
				}
			}

			// --- walls starting from other walls ---

			struct wall_link {
				// the wall it starts from, if there is one
				std::optional<size_t> from{};
				bool in_cycle{false};
				std::optional<std::optional<double>> direction{};
			};

			void check_walls() {
				std::map<std::string, size_t, std::less<>> by_name{};
				for (size_t index = 0; index < project_.walls.size(); ++index) {
					if (!project_.walls[index].name.empty()) by_name.emplace(project_.walls[index].name, index);
				}

				links_.assign(project_.walls.size(), {});
				for (size_t index = 0; index < project_.walls.size(); ++index) {
					auto const name = name_of(from_node(index));
					if (!name) continue;
					if (auto const it = by_name.find(*name); it != by_name.end()) links_[index].from = it->second;
				}

				find_cycles();
				for (size_t index = 0; index < project_.walls.size(); ++index)
					check_parallel(index);
			}

			ryml::ConstNodeRef from_node(size_t index) const {
				return child(child(project_.walls[index].value.node, "origin"sv), "from"sv);
			}

			// Every wall starts from one wall at most, so following the
			// walls from each one either ends, or comes back to a wall
			// seen on the way.
			void find_cycles() {
				enum class mark { unseen, on_the_way, done };
				std::vector<mark> marks(links_.size(), mark::unseen);

				for (size_t start = 0; start < links_.size(); ++start) {
					std::vector<size_t> path{};
					std::optional<size_t> current = start;
					while (current && marks[*current] == mark::unseen) {
						marks[*current] = mark::on_the_way;
						path.push_back(*current);
						current = links_[*current].from;
					}

					if (current && marks[*current] == mark::on_the_way) {
						auto const first = std::ranges::find(path, *current);
						report_cycle(std::vector<size_t>{first, path.end()});
					}
					for (auto const index : path)
						marks[index] = mark::done;
				}
			}

			void report_cycle(std::vector<size_t> cycle) {
				// from the wall declared first
				std::ranges::rotate(cycle, std::ranges::min_element(cycle));

				std::string chain{};
				for (auto const index : cycle) {
					links_[index].in_cycle = true;
					chain += std::format("`{}` -> ", project_.walls[index].name);
				}
				chain += std::format("`{}`", project_.walls[cycle.front()].name);

				auto const& first = project_.walls[cycle.front()].value;
				error(where(first.file, from_node(cycle.front())),
				      std::format("the walls start from one another in a cycle: {}", chain));
			}

			// The angle of a wall, through the walls it starts from; nothing
			// for a wall in a cycle, or starting from a missing wall.
			std::optional<double> direction(size_t index) {
				auto& link = links_[index];
				if (link.direction) return *link.direction;

				std::optional<double> result{};
				auto const node = child(project_.walls[index].value.node, "direction"sv);
				if (auto const angle = node.invalid() ? std::nullopt : yaml::number(node)) {
					result = *angle;
				} else if (auto const side = name_of(node); side && link.from && !link.in_cycle) {
					auto const base = direction(*link.from);
					if (base && *side == "left"sv) result = *base - 90.0;
					if (base && *side == "right"sv) result = *base + 90.0;
				}
				link.direction = result;
				return result;
			}

			void check_parallel(size_t index) {
				auto const& link = links_[index];
				if (!link.from || link.in_cycle) return;
				auto const own = direction(index);
				auto const base = direction(*link.from);
				if (!own || !base) return;

				auto const difference = std::abs(normalized(*own - *base));
				if (difference > angle_epsilon && std::abs(difference - 180.0) > angle_epsilon) return;

				auto const& wall = project_.walls[index].value;
				auto const& name = project_.walls[*link.from].name;
				if (auto const measurement = child(wall.node, "measurement"sv); !measurement.invalid()) {
					error(where(wall.file, measurement),
					      std::format("this wall lies on the line of `{}`, which it starts from, so it cannot set "
					                  "`measurement`",
					                  name));
				}
				if (auto const side = child(child(wall.node, "origin"sv), "side"sv); !side.invalid()) {
					error(where(wall.file, side),
					      std::format("this wall lies on the line of `{}`, which it starts from, so its `origin` "
					                  "cannot set `side`",
					                  name));
				}
			}

			// --- rooms ---

			void check_rooms() {
				for (auto const& room : project_.rooms) {
					if (room.value.node.is_map() && !has(room.value.node, "name"sv))
						warning(room.value.where(), "this room has no `name`, so nothing can be placed in it"s);
				}
			}

			project& project_;
			std::map<std::string, named_place, std::less<>> places_{};
			name_set walls_{};
			name_set rooms_{};
			name_set models_{};
			std::vector<wall_link> links_{};
		};
	}  // namespace

	void verify_project(project& project) { verifier{project}.run(); }
}  // namespace plans
