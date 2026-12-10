// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <plans/rough_model.hpp>

#include <cmath>
#include <plans/geometry.hpp>
#include <utility>
#include <vector>

namespace plans {
	namespace {
		// the plan is in centimeters, the model in meters
		constexpr float meters(double centimeters) noexcept { return static_cast<float>(centimeters / 100.0); }

		bool same_point(point_2d const& lhs, point_2d const& rhs) {
			auto const diff = as_vec(lhs) - as_vec(rhs);
			return std::hypot(diff.x, diff.y) <= touch_epsilon;
		}

		// the faces in conflict follow each other in a cycle and lie on each
		// other, so only the first of them is raised
		bool walks_again(wall_face const& previous, wall_face const& face) {
			return previous.conflicts_with && face.conflicts_with && same_point(previous.A, face.A) &&
			       same_point(previous.B, face.B);
		}

		// Two triangles, counter-clockwise seen from the side the face looks
		// at, as glTF 2 has the front faces. The face runs clockwise around
		// its wall on the plan, so its wall lies to the right of A→B, and the
		// face looks to the left: (dy, -dx) on the plan.
		void raise(pyxel::gfx::loaded_model::mesh& mesh, wall_face const& face, double bottom, double top) {
			auto const A = as_vec(face.A);
			auto const B = as_vec(face.B);
			auto const AB = B - A;
			auto const length = std::hypot(AB.x, AB.y);
			if (length < touch_epsilon || top - bottom < touch_epsilon) return;

			auto const normal = glm::vec3{static_cast<float>(AB.y / length), 0.0f, static_cast<float>(-AB.x / length)};
			auto const first = static_cast<unsigned>(mesh.positions.size());

			mesh.positions.insert(mesh.positions.end(), {
			                                                {meters(A.x), meters(bottom), meters(A.y)},
			                                                {meters(A.x), meters(top), meters(A.y)},
			                                                {meters(B.x), meters(bottom), meters(B.y)},
			                                                {meters(B.x), meters(top), meters(B.y)},
			                                            });
			mesh.normals.insert(mesh.normals.end(), 4, normal);
			mesh.indices.insert(mesh.indices.end(), {
			                                            first + 0,
			                                            first + 1,
			                                            first + 2,
			                                            first + 2,
			                                            first + 1,
			                                            first + 3,
			                                        });
		}
	}  // namespace

	pyxel::gfx::loaded_model rough_model(floor_layout const& layout) {
		pyxel::gfx::loaded_model result{};
		result.nodes.push_back({.name = "walls"});
		result.materials.push_back({.name = "walls", .base_color = {0.8f, 0.8f, 0.8f, 1.0f}});

		pyxel::gfx::loaded_model::mesh mesh{.material = 0};
		for (auto const& cycle : layout.cycles) {
			wall_face const* previous = nullptr;
			for (auto const& face : cycle) {
				auto const& wall = layout.walls[face.parent];
				if (wall.invisible) continue;
				if (face.hidden_below) {
					raise(mesh, face, face.hidden_below->count(), wall.height.count());
					continue;
				}

				if (previous && walks_again(*previous, face)) continue;
				previous = &face;
				raise(mesh, face, 0.0, wall.height.count());
			}
		}

		if (!mesh.indices.empty()) {
			result.nodes.front().meshes.push_back(result.meshes.size());
			result.meshes.push_back(std::move(mesh));
		}
		return result;
	}
}  // namespace plans
