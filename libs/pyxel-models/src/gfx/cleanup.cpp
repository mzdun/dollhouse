// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <algorithm>
#include <cmath>
#include <map>
#include <numeric>
#include <optional>
#include <pyxel/gfx/csg.hpp>
#include <pyxel/math/glm.hpp>
#include <span>
#include <utility>
#include <vector>

namespace pyxel::gfx {
	namespace {
		// in meters; the same as the plane tolerance of the operations
		constexpr double tolerance = 1e-7;
		// for unit normals; ~0.01 degree
		constexpr double normal_tolerance = 1e-4;

		using face_t = std::vector<size_t>;
		using faces_t = std::vector<face_t>;

		struct plane {
			glm::dvec3 normal{};
			double w{};
		};

		// Newell's method; not normalized, so the length is twice the area
		glm::dvec3 newell(std::span<glm::dvec3 const> points, face_t const& face) {
			glm::dvec3 normal{};
			for (size_t index = 0; index < face.size(); ++index) {
				auto const& cur = points[face[index]];
				auto const& next = points[face[(index + 1) % face.size()]];
				normal.x += (cur.y - next.y) * (cur.z + next.z);
				normal.y += (cur.z - next.z) * (cur.x + next.x);
				normal.z += (cur.x - next.x) * (cur.y + next.y);
			}
			return normal;
		}

		std::optional<plane> plane_of(std::span<glm::dvec3 const> points, face_t const& face) {
			auto const normal = newell(points, face);
			auto const length = glm::length(normal);
			if (!(length > tolerance * tolerance)) return std::nullopt;
			return plane{normal / length, glm::dot(normal / length, points[face[0]])};
		}

		using normals_t = solid::corner_normals;

		// drops repeated neighbors, including the last and the first, with
		// their normals, if there are any
		void drop_repeats(face_t& face, normals_t& normals) {
			auto const has_normals = normals.size() == face.size();
			face_t kept{};
			normals_t kept_normals{};
			for (size_t index = 0; index < face.size(); ++index) {
				if (!kept.empty() && kept.back() == face[index]) continue;
				kept.push_back(face[index]);
				if (has_normals) kept_normals.push_back(normals[index]);
			}
			while (kept.size() > 1 && kept.front() == kept.back()) {
				kept.pop_back();
				if (has_normals) kept_normals.pop_back();
			}
			face = std::move(kept);
			normals = std::move(kept_normals);
		}

		// the face has the normal of its plane in every corner, or none known
		bool is_flat(normals_t const& normals, plane const& surface) {
			return std::ranges::all_of(normals, [&](glm::dvec3 const& normal) {
				return glm::distance(normal, surface.normal) <= normal_tolerance;
			});
		}

		// ---- 1. welding ----------------------------------------------------

		struct mesh {
			std::vector<glm::dvec3> points{};
			faces_t faces{};
			// one list per face: one normal per corner, or empty
			std::vector<normals_t> normals{};
		};

		mesh weld(solid const& obj) {
			auto const& vertices = obj.vertices();

			std::vector<size_t> order(vertices.size());
			std::iota(order.begin(), order.end(), size_t{0});
			std::ranges::sort(order, [&](size_t lhs, size_t rhs) { return vertices[lhs].x < vertices[rhs].x; });

			// sweep along x; each vertex goes to the first close one found
			constexpr auto unassigned = static_cast<size_t>(-1);
			std::vector<size_t> remap(vertices.size(), unassigned);
			mesh result{};
			for (size_t pos = 0; pos < order.size(); ++pos) {
				auto const index = order[pos];
				if (remap[index] != unassigned) continue;

				auto const point = vertices[index].to_glm();
				remap[index] = result.points.size();
				for (size_t next = pos + 1; next < order.size(); ++next) {
					auto const other = vertices[order[next]].to_glm();
					if (other.x - point.x > tolerance) break;
					if (remap[order[next]] == unassigned && glm::distance(point, other) <= tolerance)
						remap[order[next]] = result.points.size();
				}
				result.points.push_back(point);
			}

			auto const past_the_end = [&](size_t index) { return index >= vertices.size(); };
			for (size_t face_index = 0; face_index < obj.faces().size(); ++face_index) {
				auto const& face = obj.faces()[face_index];
				if (std::ranges::any_of(face, past_the_end)) continue;
				face_t mapped{};
				mapped.reserve(face.size());
				for (auto const index : face)
					mapped.push_back(remap[index]);
				normals_t normals{};
				if (face_index < obj.normals().size() && obj.normals()[face_index].size() == face.size())
					normals = obj.normals()[face_index];
				drop_repeats(mapped, normals);
				if (mapped.size() >= 3 && plane_of(result.points, mapped)) {
					result.faces.push_back(std::move(mapped));
					result.normals.push_back(std::move(normals));
				}
			}
			return result;
		}

		// ---- 2. T-junctions ------------------------------------------------

		void split_edges(mesh& data) {
			std::vector<size_t> by_x(data.points.size());
			std::iota(by_x.begin(), by_x.end(), size_t{0});
			std::ranges::sort(by_x, [&](size_t lhs, size_t rhs) { return data.points[lhs].x < data.points[rhs].x; });

			for (size_t face_index = 0; face_index < data.faces.size(); ++face_index) {
				auto& face = data.faces[face_index];
				auto& normals = data.normals[face_index];
				auto const has_normals = normals.size() == face.size();
				face_t result{};
				normals_t result_normals{};
				for (size_t index = 0; index < face.size(); ++index) {
					auto const next = (index + 1) % face.size();
					auto const from = face[index];
					auto const to = face[next];
					result.push_back(from);
					if (has_normals) result_normals.push_back(normals[index]);

					auto const& start = data.points[from];
					auto const& end = data.points[to];
					auto const edge = end - start;
					auto const length = glm::length(edge);
					if (!(length > tolerance)) continue;

					// only the vertices within the x range of the edge
					auto const low = std::min(start.x, end.x) - tolerance;
					auto const high = std::max(start.x, end.x) + tolerance;
					auto it = std::ranges::lower_bound(by_x, low, {}, [&](size_t i) { return data.points[i].x; });

					std::vector<std::pair<double, size_t>> inside{};
					for (; it != by_x.end() && data.points[*it].x <= high; ++it) {
						auto const candidate = *it;
						if (candidate == from || candidate == to) continue;
						auto const along = glm::dot(data.points[candidate] - start, edge) / length;
						if (along <= tolerance || along >= length - tolerance) continue;
						auto const closest = start + edge * (along / length);
						if (glm::distance(closest, data.points[candidate]) <= tolerance)
							inside.emplace_back(along, candidate);
					}
					std::ranges::sort(inside);
					for (auto const& [distance, candidate] : inside) {
						result.push_back(candidate);
						if (has_normals) {
							// along the edge, as the shading would go
							auto const mixed = glm::mix(normals[index], normals[next], distance / length);
							auto const mixed_length = glm::length(mixed);
							result_normals.push_back(mixed_length > 0.0 ? mixed / mixed_length : normals[index]);
						}
					}
				}
				drop_repeats(result, result_normals);
				face = std::move(result);
				normals = std::move(result_normals);
			}
		}

		// ---- 3. coplanar faces ---------------------------------------------

		// boundary loops of the faces, or nothing, if the boundary does not
		// make simple closed loops around the faces
		std::optional<faces_t> merge(std::span<glm::dvec3 const> points, plane const& surface, faces_t const& faces) {
			// an edge shared by two faces is walked once each way, so they cancel out
			std::map<std::pair<size_t, size_t>, int> edges{};
			for (auto const& face : faces) {
				for (size_t index = 0; index < face.size(); ++index) {
					auto const from = face[index];
					auto const to = face[(index + 1) % face.size()];
					auto const reverse = edges.find({to, from});
					if (reverse != edges.end() && reverse->second > 0) {
						if (--reverse->second == 0) edges.erase(reverse);
					} else {
						++edges[{from, to}];
					}
				}
			}

			std::multimap<size_t, size_t> outgoing{};
			for (auto const& [edge, count] : edges) {
				for (int copy = 0; copy < count; ++copy)
					outgoing.emplace(edge.first, edge.second);
			}

			faces_t loops{};
			while (!outgoing.empty()) {
				auto const start = outgoing.begin()->first;
				face_t loop{};
				auto current = start;
				do {
					auto const it = outgoing.find(current);
					if (it == outgoing.end()) return std::nullopt;  // open chain
					loop.push_back(current);
					current = it->second;
					outgoing.erase(it);
				} while (current != start);

				// a loop running the other way round is a hole
				if (glm::dot(newell(points, loop), surface.normal) <= 0) return std::nullopt;
				loops.push_back(std::move(loop));
			}
			return loops;
		}

		// Only the flat faces are merged: the ones with no normals known with
		// each other, and the ones with the normal of their plane in every
		// corner with each other. A face of a curved surface, which happens
		// to lie in the plane of its neighbors, keeps its normals, and stays
		// as it is.
		void merge_coplanar(mesh& data) {
			struct group {
				plane surface;
				// no normals known; false for the curved faces, too
				bool unknown{};
				bool flat{};
				faces_t faces{};
				std::vector<normals_t> normals{};
			};

			std::vector<group> groups{};
			for (size_t index = 0; index < data.faces.size(); ++index) {
				auto& face = data.faces[index];
				auto& normals = data.normals[index];
				auto const surface = *plane_of(data.points, face);
				auto const unknown = normals.empty();
				auto const flat = is_flat(normals, surface);
				auto const same = std::ranges::find_if(groups, [&](group const& other) {
					return flat && other.flat && other.unknown == unknown &&
					       glm::distance(other.surface.normal, surface.normal) <= normal_tolerance &&
					       std::abs(other.surface.w - surface.w) <= tolerance;
				});
				if (same == groups.end()) {
					groups.push_back({surface, unknown, flat, {std::move(face)}, {std::move(normals)}});
				} else {
					same->faces.push_back(std::move(face));
					same->normals.push_back(std::move(normals));
				}
			}

			data.faces.clear();
			data.normals.clear();
			for (auto& [surface, unknown, flat, faces, normals] : groups) {
				auto merged = faces.size() > 1 ? merge(data.points, surface, faces) : std::nullopt;
				if (!merged) {
					data.faces.insert(data.faces.end(), std::make_move_iterator(faces.begin()),
					                  std::make_move_iterator(faces.end()));
					data.normals.insert(data.normals.end(), std::make_move_iterator(normals.begin()),
					                    std::make_move_iterator(normals.end()));
					continue;
				}
				for (auto& loop : *merged) {
					data.normals.push_back(unknown ? normals_t{} : normals_t(loop.size(), surface.normal));
					data.faces.push_back(std::move(loop));
				}
			}
		}

		// ---- 4. vertices on straight edges ---------------------------------

		bool is_straight(std::span<glm::dvec3 const> points, size_t prev, size_t cur, size_t next) {
			auto const& start = points[prev];
			auto const edge = points[next] - start;
			auto const length = glm::length(edge);
			if (!(length > tolerance)) return false;
			auto const along = glm::dot(points[cur] - start, edge) / length;
			if (along <= 0 || along >= length) return false;
			return glm::length(glm::cross(points[cur] - start, edge)) / length <= tolerance;
		}

		void drop_straight(mesh& data) {
			// a vertex stays, if it is a corner of at least one face, or if
			// it is on a face of a curved surface, where it has a normal of
			// its own
			std::vector<bool> corner(data.points.size(), false);
			for (size_t face_index = 0; face_index < data.faces.size(); ++face_index) {
				auto const& face = data.faces[face_index];
				auto const surface = plane_of(data.points, face);
				auto const curved = surface && !is_flat(data.normals[face_index], *surface);
				for (size_t index = 0; index < face.size(); ++index) {
					auto const prev = face[(index + face.size() - 1) % face.size()];
					auto const next = face[(index + 1) % face.size()];
					if (curved || !is_straight(data.points, prev, face[index], next)) corner[face[index]] = true;
				}
			}

			faces_t kept{};
			std::vector<normals_t> kept_normals{};
			for (size_t face_index = 0; face_index < data.faces.size(); ++face_index) {
				auto const& face = data.faces[face_index];
				auto const& normals = data.normals[face_index];
				face_t face_left{};
				normals_t normals_left{};
				for (size_t index = 0; index < face.size(); ++index) {
					if (!corner[face[index]]) continue;
					face_left.push_back(face[index]);
					if (!normals.empty()) normals_left.push_back(normals[index]);
				}
				if (face_left.size() >= 3) {
					kept.push_back(std::move(face_left));
					kept_normals.push_back(std::move(normals_left));
				}
			}
			data.faces = std::move(kept);
			data.normals = std::move(kept_normals);
		}

		// only the vertices used by the faces, in the order of first use
		solid to_solid(mesh const& data) {
			solid result{};
			for (size_t face_index = 0; face_index < data.faces.size(); ++face_index) {
				auto const& face = data.faces[face_index];
				face_t mapped{};
				mapped.reserve(face.size());
				for (auto const index : face)
					mapped.push_back(result.add_vert(offset::from(data.points[index])));
				result.add_face(mapped, data.normals[face_index]);
			}
			return result;
		}
	}  // namespace

	solid cleanup(solid const& obj) {
		auto data = weld(obj);
		split_edges(data);
		merge_coplanar(data);
		drop_straight(data);
		return to_solid(data);
	}
}  // namespace pyxel::gfx
