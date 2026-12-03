// Copyright (c) 2025 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <algorithm>
#include <cmath>
#include <pyxel/gfx/solid.hpp>
#include <stdexcept>
#include <utility>
#include <vector>

namespace pyxel::gfx {
	namespace {
		// NaN breaks the ordering of the lookup map, and infinite
		// coordinates are no geometry
		void require_finite(offset const& v) {
			if (!std::isfinite(v.x.count()) || !std::isfinite(v.y.count()) || !std::isfinite(v.z.count()))
				throw std::invalid_argument("solid: vertex coordinates must be finite");
		}

		// checks the normals against the face, and makes them unit vectors
		void normalize_corners(solid::corner_normals& normals, size_t corners) {
			if (normals.empty()) return;
			if (normals.size() != corners)
				throw std::invalid_argument("solid: a face needs one normal for each corner, or none");
			for (auto& normal : normals) {
				auto const length = glm::length(normal);
				if (!(length > 0.0) || !std::isfinite(length))
					throw std::invalid_argument("solid: the normals must be finite, and not zero");
				normal /= length;
			}
		}
	}  // namespace

	solid::solid(std::vector<offset> vertices, std::vector<std::vector<size_t>> faces)
	    : vertices_{std::move(vertices)}, faces_{std::move(faces)}, normals_(faces_.size()) {
		for (auto const& vertex : vertices_)
			require_finite(vertex);
		// the first of equal vertices is the one add_vert returns
		for (size_t index = 0; index < vertices_.size(); ++index)
			lookup_.try_emplace(vertices_[index], index);
	}

	solid::solid(std::vector<offset> vertices,
	             std::vector<std::vector<size_t>> faces,
	             std::vector<corner_normals> normals)
	    : solid{std::move(vertices), std::move(faces)} {
		if (normals.size() != faces_.size())
			throw std::invalid_argument("solid: there must be a list of normals for each face");
		for (size_t index = 0; index < faces_.size(); ++index)
			normalize_corners(normals[index], faces_[index].size());
		normals_ = std::move(normals);
	}

	void solid::reserve(size_t vertex_count, size_t face_count) {
		vertices_.reserve(vertex_count);
		faces_.reserve(face_count);
		normals_.reserve(face_count);
	}

	size_t solid::add_vert(offset const& v) {
		require_finite(v);
		auto const [it, inserted] = lookup_.try_emplace(v, vertices_.size());
		if (inserted) vertices_.push_back(v);
		return it->second;
	}

	void solid::add_face(std::vector<size_t> const& indexes) {
		faces_.push_back(indexes);
		normals_.emplace_back();
	}

	void solid::add_face(std::vector<size_t> const& indexes, corner_normals normals) {
		normalize_corners(normals, indexes.size());
		faces_.push_back(indexes);
		normals_.push_back(std::move(normals));
	}

	solid solid::transform(glm::dmat4 const& matrix) const {
		std::vector<offset> vertices{};
		vertices.reserve(vertices_.size());
		for (auto const& vertex : vertices_)
			vertices.push_back(vertex.apply(matrix));

		auto const linear = glm::dmat3{matrix};
		auto const determinant = glm::determinant(linear);
		auto faces = faces_;
		auto normals = normals_;

		if (determinant != 0.0 && std::isfinite(determinant)) {
			auto const turn = glm::transpose(glm::inverse(linear));
			for (auto& corners : normals) {
				for (auto& normal : corners)
					normal = glm::normalize(turn * normal);
			}
		} else {
			for (auto& corners : normals)
				corners.clear();
		}

		if (determinant < 0) {
			for (auto& face : faces)
				std::ranges::reverse(face);
			for (auto& corners : normals)
				std::ranges::reverse(corners);
		}

		solid result{std::move(vertices), std::move(faces)};
		result.normals_ = std::move(normals);
		return result;
	}

	bool solid::is_valid() const noexcept {
		auto const count = vertices_.size();
		return std::ranges::all_of(faces_, [count](auto const& face) {
			return std::ranges::all_of(face, [count](size_t index) { return index < count; });
		});
	}
}  // namespace pyxel::gfx
