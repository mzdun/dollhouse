// Copyright (c) 2025 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <algorithm>
#include <cmath>
#include <optional>
#include <pyxel/gfx/sink.hpp>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace pyxel::gfx {
	sink::sink() : nodes_(1) {}

	void sink::add_solid(solid const& solid, glm::dmat4 const& matrix) {
		static std::string const no_material{};
		auto const& material = materials_.empty() ? no_material : materials_.back();
		auto& meshes = nodes_[current_].meshes;
		auto const it = meshes.find(material);
		if (it != meshes.end()) {
			it->second.add_solid(solid, matrix, smoothing());
			return;
		}
		// a failed bake must not leave an empty mesh behind
		glm_solid mesh{};
		mesh.add_solid(solid, matrix, smoothing());
		meshes.emplace(material, std::move(mesh));
	}

	void sink::add_light(gfx::light const& light, glm::dmat4 const& matrix) {
		nodes_[current_].lights.push_back({.light = light, .matrix = matrix});
	}

	void sink::add_active_object(interactions::active_object const& declaration) {
		nodes_[current_].active_objects.push_back(declaration);
	}

	void sink::push_node(std::string name, glm::dmat4 const& local) {
		auto const id = nodes_.size();
		nodes_.push_back({.parent = current_, .name = std::move(name), .local = local});
		nodes_[current_].children.push_back(id);
		current_ = id;
	}

	void sink::pop_node() {
		if (auto const parent = nodes_[current_].parent) current_ = *parent;
	}

	glm::dmat4 sink::global_matrix(node_id id) const {
		glm::dmat4 result{1.0};
		for (std::optional<node_id> next = id; next; next = nodes_.at(*next).parent)
			result = nodes_[*next].local * result;
		return result;
	}

	sink::scope_context::scope_context(sink& out,
	                                   std::string const& name,
	                                   std::string const& material,
	                                   std::optional<glm::dmat4> const& matrix)
	    : out_{out}, has_name_{!name.empty()}, has_material_{!material.empty()} {
		if (matrix && !has_name_) {
			throw std::invalid_argument("sink.scope: a matrix needs a name, to open a node for it");
		}
		if (has_name_) out_.push_node(name, matrix.value_or(glm::dmat4{1.0}));
		if (has_material_) out_.push_material(material);
	}

	sink::scope_context::~scope_context() {
		if (has_material_) out_.pop_material();
		if (has_name_) out_.pop_node();
	}

	void sink::push_material(std::string const& name) { materials_.emplace_back(name); }

	void sink::pop_material() {
		if (!materials_.empty()) materials_.pop_back();
	}

	void sink::push_smoothing(angle smoothing) { smoothings_.push_back(smoothing); }

	void sink::pop_smoothing() {
		if (!smoothings_.empty()) smoothings_.pop_back();
	}

	sink::smoothing_context::smoothing_context(sink& out, std::optional<angle> const& smoothing)
	    : out_{out}, has_smoothing_{smoothing.has_value()} {
		if (has_smoothing_) out_.push_smoothing(*smoothing);
	}

	sink::smoothing_context::~smoothing_context() {
		if (has_smoothing_) out_.pop_smoothing();
	}

	size_t sink::glm_solid::add_vertex(glm::dvec3 const& vertex) {
		auto const [it, inserted] = lookup_.try_emplace(vertex, vertices_.size());
		if (inserted) vertices_.push_back(vertex);
		return it->second;
	}

	void sink::glm_solid::add_solid(solid const& obj, glm::dmat4 const& matrix, angle smoothing) {
		// baked in full first: a vertex out of range throws before the mesh
		// changes; NaN would break the ordering of the lookup map
		std::vector<glm::dvec3> baked{};
		baked.reserve(obj.vertices().size());
		for (auto const& vertex : obj.vertices()) {
			auto const point = vertex.apply(matrix).to_glm();
			if (glm::any(glm::isnan(point)) || glm::any(glm::isinf(point)))
				throw std::invalid_argument(
				    "sink: a solid baked with this matrix has coordinates, which are not finite");
			baked.push_back(point);
		}

		std::vector<size_t> remap{};
		remap.reserve(baked.size());
		for (auto const& point : baked)
			remap.push_back(add_vertex(point));

		// a mirroring transform turns the faces inside out; reverse the
		// winding to keep them facing outwards
		auto const mirrored = glm::determinant(matrix) < 0.0;

		// the normals stay at right angle to the surface with the inverse
		// transpose; a flattening matrix has none, and the normals are lost
		auto const linear = glm::dmat3{matrix};
		auto const determinant = glm::determinant(linear);
		std::optional<glm::dmat3> const turn = determinant != 0.0 && std::isfinite(determinant)
		                                           ? std::optional{glm::transpose(glm::inverse(linear))}
		                                           : std::nullopt;

		auto const solid_index = solids_++;
		faces_.reserve(faces_.size() + obj.faces().size());
		shading_.reserve(shading_.size() + obj.faces().size());
		normals_.reserve(normals_.size() + obj.faces().size());
		for (size_t face_index = 0; face_index < obj.faces().size(); ++face_index) {
			auto const& src_face = obj.faces()[face_index];
			auto const* src_normals =
			    face_index < obj.normals().size() && obj.normals()[face_index].size() == src_face.size() && turn
			        ? &obj.normals()[face_index]
			        : nullptr;

			face_t face{};
			solid::corner_normals normals{};
			face.reserve(src_face.size());
			auto valid = true;
			for (size_t corner = 0; corner < src_face.size(); ++corner) {
				auto const index = src_face[corner];
				if (index >= remap.size()) {
					valid = false;
					break;
				}
				auto const mapped = remap[index];
				// merged vertices may produce repeated corners
				if (!face.empty() && face.back() == mapped) continue;
				face.push_back(mapped);
				if (src_normals) normals.push_back(glm::normalize(*turn * (*src_normals)[corner]));
			}
			if (!valid) continue;

			while (face.size() > 1 && face.front() == face.back()) {
				face.pop_back();
				if (src_normals) normals.pop_back();
			}
			if (face.size() < 3) continue;

			if (mirrored) {
				std::reverse(face.begin(), face.end());
				std::reverse(normals.begin(), normals.end());
			}
			faces_.push_back(std::move(face));
			shading_.push_back({.solid = solid_index, .smoothing = smoothing});
			normals_.push_back(std::move(normals));
		}
	}
}  // namespace pyxel::gfx
