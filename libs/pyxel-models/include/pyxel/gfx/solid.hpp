// Copyright (c) 2025 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <map>
#include <optional>
#include <pyxel/gfx/space.hpp>
#include <span>
#include <tuple>
#include <utility>
#include <vector>

namespace pyxel::gfx {
	struct solid {
		// (x, y) in the XY plane: x is the distance from the Y axis
		using profile_point = std::pair<length, length>;
		// (x, y) in the XY plane, pointing outwards; need not be of unit length
		using profile_normal = glm::dvec2;
		// The normals of the corners of one face, in the order of the face,
		// all of unit length; empty, if the normals are not known, and the
		// exporter has to work them out from the neighboring faces.
		//
		// A curved surface, approximated by the faces, has the normal of the
		// surface in each corner, so the faces meeting there share it, and
		// are shaded smooth; a sharp edge, like the rim of a prism, has
		// a different normal on each side.
		using corner_normals = std::vector<glm::dvec3>;

		solid() = default;
		// vertices are kept as given, duplicates included, since the faces
		// refer to their indices; throws std::invalid_argument for a vertex
		// with a coordinate, which is not finite
		solid(std::vector<offset> vertices, std::vector<std::vector<size_t>> faces);
		// the same, with the normals of the corners: one list per face, see
		// corner_normals; throws std::invalid_argument, if there is not
		// a list for each face, or if a list is neither empty, nor of the
		// size of its face, or for a normal, which is zero or not finite
		solid(std::vector<offset> vertices,
		      std::vector<std::vector<size_t>> faces,
		      std::vector<corner_normals> normals);

		// Solid of revolution: the profile, a closed polygon in the XY plane,
		// is copied `sides` times around the Y axis, and the copies are joined
		// with faces. The last point is joined back to the first one, segments
		// lying on the axis add no faces, and a segment going flat out from
		// the axis becomes a single cap, so
		//
		//   - (0, 0), (r, 0), (r, h), (0, h) is a regular prism,
		//   - (0, 0), (r, 0), (0, h) is a regular pyramid,
		//   - (r1, 0), (r2, 0), (r2, h), (r1, h) is a tube with a hole.
		//
		// The coordinates are kept as given, so a profile starting at (0, 0)
		// has the origin in the middle of its base. Either direction of the
		// profile gives faces pointing outwards; the profile must not cross
		// itself. Throws std::invalid_argument, if `sides` is less than 3, if
		// any x is negative, or if the profile encloses no area.
		//
		// Every point of the profile is taken as a corner: the faces made of
		// a segment have the normal of the segment, turned around the axis,
		// so the solid is smooth around the axis, and sharp along the
		// profile. A cap is flat.
		static solid revolve(std::span<profile_point const> profile, size_t sides);

		// The same, with a normal for each point of the profile, for profiles
		// following a curve: the faces on both sides of a point share its
		// normal. The caps stay flat. Throws std::invalid_argument also, if
		// there is not a normal for each point, or for a normal, which is
		// zero or not finite.
		static solid revolve(std::span<profile_point const> profile,
		                     size_t sides,
		                     std::span<profile_normal const> normals);

		// Basic solids. The boxes have their minimal corner at the origin, the
		// prism and the pyramid stand on the XZ plane, with the origin in the
		// middle of the base, and the sphere has the origin in its center.
		// Throw std::invalid_argument for lengths not larger than zero, or for
		// too few sides.

		// box of the given width (x), height (y) and depth (z), from (0, 0, 0)
		// to (width, height, depth)
		static solid cube(length width, length height, length depth);

		// regular prism of `sides` sides, around a circle of `radius`
		static solid prism(length height, length radius, size_t sides);

		// regular pyramid of `sides` sides, around a circle of `radius`
		static solid pyramid(length height, length radius, size_t sides);

		// UV sphere, going from y = -radius to y = radius; `longitudes`
		// meridians (at least 4) and half as many bands of latitude
		static solid sphere(length radius, size_t longitudes);

		// sphere stretched along the axes, with the radii rx, ry and rz; the
		// missing ones are equal to rx
		static solid oval_sphere(length rx, std::optional<length> ry, std::optional<length> rz, size_t longitudes);

		// box with its edges and corners rounded with `radius`, but never
		// more than half of the smallest dimension; `segments` per quarter of
		// a circle (at least 1); a zero radius gives a plain box
		static solid rounded_cube(length width, length height, length depth, length radius, size_t segments);

		// rounded cube with the edges and corners rounded with separate radii
		// along each axis, each of them never more than half of its own
		// dimension; the missing radii are equal to rx; all radii zero give
		// a plain box
		static solid oval_rounded_cube(length width,
		                               length height,
		                               length depth,
		                               length rx,
		                               std::optional<length> ry,
		                               std::optional<length> rz,
		                               size_t segments);

		void reserve(size_t vertex_count, size_t face_count);

		std::vector<offset> const& vertices() const noexcept { return vertices_; }

		std::vector<std::vector<size_t>> const& faces() const noexcept { return faces_; }

		// one list per face, see corner_normals
		std::vector<corner_normals> const& normals() const noexcept { return normals_; }

		// returns index of an equal vertex, if there is one already; only the
		// new vertices are appended; throws std::invalid_argument for NaN or
		// infinite coordinates, which have no place in the lookup map
		size_t add_vert(offset const& v);
		size_t add_vert(length x, length y, length z) { return add_vert({x, y, z}); }

		template <std::same_as<size_t>... Index>
		void add_face(Index... index) {
			faces_.push_back({index...});
			normals_.emplace_back();
		}

		void add_face(std::vector<size_t> const& indexes);
		// with the normals of the corners, normalized here; throws
		// std::invalid_argument, if the normals are neither empty, nor of the
		// size of the face, or for a normal, which is zero or not finite
		void add_face(std::vector<size_t> const& indexes, corner_normals normals);

		// true, if every face refers only to the vertices added so far; faces
		// may be added before their vertices, so this can change over time
		bool is_valid() const noexcept;

		// copy with every vertex transformed as a point, and every normal
		// with the inverse transpose of the matrix, so it stays at right
		// angle to the surface; if the matrix mirrors, the faces are
		// reversed, so they still face outwards; a matrix flattening the
		// solid has no inverse, and the copy has no normals
		solid transform(glm::dmat4 const& matrix) const;

	private:
		struct offset_less {
			bool operator()(offset const& lhs, offset const& rhs) const noexcept {
				return std::tie(lhs.x, lhs.y, lhs.z) < std::tie(rhs.x, rhs.y, rhs.z);
			}
		};

		std::vector<offset> vertices_{};
		std::vector<std::vector<size_t>> faces_{};
		// always as many as faces_
		std::vector<corner_normals> normals_{};
		std::map<offset, size_t, offset_less> lookup_{};
	};
}  // namespace pyxel::gfx
