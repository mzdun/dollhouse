// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <pyxel/gfx/loaded_model.hpp>
#include <pyxel/gfx/transform.hpp>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace pyxel::gfx {
	namespace {
		namespace ia = interactions;

		template <class... Ts>
		struct overloaded : Ts... {
			using Ts::operator()...;
		};

		offset along(axis on, length by) noexcept {
			offset result{};
			result[on] = by;
			return result;
		}

		glm::dvec3 unit(axis on) noexcept {
			glm::dvec3 result{};
			result[static_cast<glm::length_t>(on)] = 1.0;
			return result;
		}

		// the matrix of a single channel, on its own
		glm::dmat4 matrix_of(ia::group_transformation const& change) {
			return std::visit(
			    overloaded{
			        [](ia::translate_axis const& item) { return translate(identity_matrix, along(item.on, item.by)); },
			        [](ia::translate_all const& item) { return translate(identity_matrix, item.by); },
			        [](ia::rotate_axis const& item) { return rotate(identity_matrix, item.by, unit(item.around)); },
			        // Rx · Ry · Rz, as glm::eulerAngleXYZ builds it
			        [](ia::rotate_all const& item) {
				        return rotate_x(identity_matrix, item.x) * rotate_y(identity_matrix, item.y) *
				               rotate_z(identity_matrix, item.z);
			        },
			        [](ia::scale_axis const& item) {
				        glm::dvec3 factors{1.0};
				        factors[static_cast<glm::length_t>(item.along)] = item.by;
				        return scale(identity_matrix, factors.x, factors.y, factors.z);
			        },
			        [](ia::scale_all const& item) { return scale(identity_matrix, item.x, item.y, item.z); },
			    },
			    change);
		}
	}  // namespace

	glm::dmat4 move_of(std::span<interactions::group_transformation const> values) {
		auto result = identity_matrix;
		for (auto const& change : values)
			result = result * matrix_of(change);
		return result;
	}

	std::optional<size_t> loaded_model::find_node(std::string_view name) const noexcept {
		auto const it = std::ranges::find(nodes, name, &node::name);
		if (it == nodes.end()) return std::nullopt;
		return static_cast<size_t>(it - nodes.begin());
	}

	std::vector<glm::mat4> loaded_model::world_matrices(std::span<glm::mat4 const> moves) const {
		auto const moved = moves.size() == nodes.size();
		std::vector<glm::mat4> result{};
		result.reserve(nodes.size());
		for (size_t index = 0; index < nodes.size(); ++index) {
			auto const& current = nodes[index];
			auto local = moved ? current.local * moves[index] : current.local;
			// a parent comes before its children, so its matrix is ready
			if (current.parent && *current.parent < index) local = result[*current.parent] * local;
			result.push_back(local);
		}
		return result;
	}

	namespace {
		void add_node(AABB& box, loaded_model const& model, size_t index, glm::mat4 const& world) {
			for (auto const mesh_index : model.nodes[index].meshes) {
				if (mesh_index >= model.meshes.size()) continue;
				for (auto const& position : model.meshes[mesh_index].positions) {
					auto const point = world * glm::vec4{position, 1.0f};
					box.add(point.x, point.y, point.z);
				}
			}
		}
	}  // namespace

	AABB loaded_model::bounds(std::span<glm::mat4 const> moves) const {
		auto const world = world_matrices(moves);
		AABB result{};
		for (size_t index = 0; index < nodes.size(); ++index)
			add_node(result, *this, index, world[index]);
		return result;
	}

	AABB loaded_model::bounds(std::span<glm::mat4 const> moves, std::span<size_t const> only) const {
		auto const world = world_matrices(moves);
		AABB result{};
		for (auto const index : only) {
			if (index < nodes.size()) add_node(result, *this, index, world[index]);
		}
		return result;
	}

	namespace {
		// M = M1 · M2 · ..., in the order of the objects; `groups_of` gives
		// the values of the group channels of an object, or nothing, if the
		// object moves nothing
		template <typename GroupsOf>
		std::vector<glm::dmat4> moves_of(loaded_model const& model, size_t count, GroupsOf groups_of) {
			std::vector<glm::dmat4> result(model.nodes.size(), identity_matrix);
			for (size_t index = 0; index < model.objects.size() && index < count; ++index) {
				auto const& active = model.objects[index];
				if (active.object.kind == ia::object_kind::light) continue;
				std::vector<std::vector<ia::group_transformation>> const* values = groups_of(index);
				if (!values) continue;

				for (size_t group = 0; group < values->size() && group < active.nodes.size(); ++group) {
					auto const node = active.nodes[group];
					if (!node || *node >= result.size()) continue;
					result[*node] = result[*node] * move_of((*values)[group]);
				}
			}
			return result;
		}
	}  // namespace

	std::vector<glm::dmat4> loaded_model::moves(std::span<std::optional<size_t> const> states) const {
		return moves_of(*this, states.size(),
		                [&](size_t index) -> std::vector<std::vector<ia::group_transformation>> const* {
			                auto const& object = objects[index].object;
			                auto const state = states[index];
			                if (!state || *state >= object.states.size()) return nullptr;
			                return &object.states[*state].values.groups;
		                });
	}

	std::vector<glm::dmat4> loaded_model::moves(std::span<interactions::storage const> storage) const {
		return moves_of(*this, storage.size(),
		                [&](size_t index) -> std::vector<std::vector<ia::group_transformation>> const* {
			                return &storage[index].channels.groups;
		                });
	}

	std::optional<loaded_model::aimed> loaded_model::aim(math::ray const& ray,
	                                                     std::span<interactions::storage const> storage) const {
		// the object each node can be aimed at for: a highlighted group goes
		// to the first object highlighting it, every other node to its
		// parent's object
		std::vector<std::optional<size_t>> owner(nodes.size());
		for (size_t index = 0; index < objects.size() && index < storage.size(); ++index) {
			auto const& active = objects[index];
			auto const& state = storage[index].state;
			if (!state || *state >= active.object.states.size()) continue;
			for (auto const group : active.object.states[*state].highlights) {
				if (group >= active.nodes.size() || !active.nodes[group]) continue;
				auto const node = *active.nodes[group];
				if (node < owner.size() && !owner[node]) owner[node] = index;
			}
		}
		auto const owned = [](std::optional<size_t> const& object) { return object.has_value(); };
		if (std::ranges::none_of(owner, owned)) return std::nullopt;

		for (size_t index = 0; index < nodes.size(); ++index) {
			auto const parent = nodes[index].parent;
			if (!owner[index] && parent && *parent < index) owner[index] = owner[*parent];
		}

		auto const precise = moves(storage);
		std::vector<glm::mat4> const node_moves(precise.begin(), precise.end());
		auto const world = world_matrices(node_moves);

		std::optional<aimed> nearest{};
		for (size_t index = 0; index < nodes.size(); ++index) {
			if (nodes[index].meshes.empty()) continue;

			// the ray in the space of the node keeps the t of every point
			glm::dmat4 const matrix{world[index]};
			if (std::abs(glm::determinant(matrix)) < 1e-18) continue;  // flattened by a scale of zero
			auto const local = ray.transformed(glm::inverse(matrix));

			for (auto const mesh_index : nodes[index].meshes) {
				if (mesh_index >= meshes.size()) continue;
				auto const& mesh = meshes[mesh_index];
				for (size_t corner = 0; corner + 2 < mesh.indices.size(); corner += 3) {
					auto const a = mesh.indices[corner];
					auto const b = mesh.indices[corner + 1];
					auto const c = mesh.indices[corner + 2];
					if (a >= mesh.positions.size() || b >= mesh.positions.size() || c >= mesh.positions.size())
						continue;
					auto const t = math::intersect(local, glm::dvec3{mesh.positions[a]}, glm::dvec3{mesh.positions[b]},
					                               glm::dvec3{mesh.positions[c]});
					if (t && (!nearest || *t < nearest->t)) nearest = aimed{.node = index, .t = *t};
				}
			}
		}

		if (!nearest || !owner[nearest->node]) return std::nullopt;
		nearest->object = *owner[nearest->node];
		return nearest;
	}

	std::vector<size_t> loaded_model::highlighted_nodes(size_t object, interactions::storage const& storage) const {
		if (object >= objects.size() || !storage.state) return {};
		auto const& active = objects[object];
		if (*storage.state >= active.object.states.size()) return {};

		std::vector<std::uint8_t> lit(nodes.size());
		for (auto const group : active.object.states[*storage.state].highlights) {
			if (group >= active.nodes.size() || !active.nodes[group]) continue;
			if (auto const node = *active.nodes[group]; node < lit.size()) lit[node] = 1;
		}

		// a parent comes before its children
		std::vector<size_t> result{};
		for (size_t index = 0; index < nodes.size(); ++index) {
			auto const parent = nodes[index].parent;
			if (!lit[index] && parent && *parent < index) lit[index] = lit[*parent];
			if (lit[index]) result.push_back(index);
		}
		return result;
	}

	std::vector<std::optional<size_t>> loaded_model::start_states() const {
		std::vector<std::optional<size_t>> result{};
		result.reserve(objects.size());
		for (auto const& active : objects)
			result.push_back(active.object.start);
		return result;
	}

	std::vector<float> loaded_model::glow_factors(std::span<double const> light_factors) const {
		// the largest factor of the light sources naming each node
		std::vector<std::optional<float>> reached(nodes.size());
		for (size_t index = 0; index < objects.size(); ++index) {
			auto const factor = index < light_factors.size() ? static_cast<float>(light_factors[index]) : 1.0f;
			for (auto const& node : objects[index].glowing) {
				if (!node || *node >= nodes.size()) continue;
				auto& value = reached[*node];
				value = value ? std::max(*value, factor) : factor;
			}
		}

		// a parent comes before its children, so it is settled already
		std::vector<float> result(nodes.size(), 1.0f);
		for (size_t index = 0; index < nodes.size(); ++index) {
			if (auto const parent = nodes[index].parent; parent && *parent < index && reached[*parent]) {
				auto& value = reached[index];
				value = value ? std::max(*value, *reached[*parent]) : *reached[*parent];
			}
			if (reached[index]) result[index] = *reached[index];
		}
		return result;
	}

	loaded_model::parts loaded_model::add_parts(loaded_model const& other) {
		parts const result{.meshes = meshes.size(), .materials = materials.size(), .images = images.size()};

		images.insert(images.end(), other.images.begin(), other.images.end());
		for (auto item : other.materials) {
			for (auto* texture : {&item.base_color_texture, &item.metallic_roughness_texture, &item.occlusion_texture,
			                      &item.emissive_texture, &item.normal_texture}) {
				if (*texture) (*texture)->image += result.images;
			}
			materials.push_back(std::move(item));
		}
		for (auto item : other.meshes) {
			item.material += result.materials;
			meshes.push_back(std::move(item));
		}
		return result;
	}

	size_t loaded_model::place(loaded_model const& other, parts const& at, glm::mat4 const& local, std::string name) {
		if (nodes.empty()) nodes.emplace_back();

		auto const placed = nodes.size();
		nodes.push_back({.parent = 0, .name = std::move(name), .local = local});

		// the nodes of `other` follow, the root of it under the new child
		auto const first = nodes.size();
		auto const first_light = lights.size();
		for (auto item : other.nodes) {
			item.parent = item.parent ? *item.parent + first : placed;
			for (auto& mesh : item.meshes)
				mesh += at.meshes;
			for (auto& light : item.lights)
				light += first_light;
			nodes.push_back(std::move(item));
		}
		for (auto item : other.lights) {
			item.node += first;
			lights.push_back(std::move(item));
		}

		auto const moved = [first](std::optional<size_t>& node) {
			if (node) *node += first;
		};
		for (auto item : other.objects) {
			std::ranges::for_each(item.nodes, moved);
			std::ranges::for_each(item.glowing, moved);
			if (item.light) *item.light += first_light;
			objects.push_back(std::move(item));
		}
		return placed;
	}

	void loaded_model::resolve(interactions::loaded_objects loaded) {
		objects.clear();
		objects.reserve(loaded.size());
		for (auto& object : loaded) {
			active_object item{.object = std::move(object)};
			if (item.object.kind == interactions::object_kind::light) {
				auto const it = std::ranges::find(lights, item.object.name, &light::name);
				if (it != lights.end()) item.light = static_cast<size_t>(it - lights.begin());
				item.glowing.reserve(item.object.glows.size());
				for (auto const& group : item.object.glows)
					item.glowing.push_back(find_node(group));
			} else {
				item.nodes.reserve(item.object.groups.size());
				for (auto const& group : item.object.groups)
					item.nodes.push_back(find_node(group.group));
			}
			objects.push_back(std::move(item));
		}
	}
}  // namespace pyxel::gfx
