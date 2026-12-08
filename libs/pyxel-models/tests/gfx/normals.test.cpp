// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gtest/gtest.h>
#include <algorithm>
#include <cmath>
#include <numbers>
#include <pyxel/gfx.hpp>
#include <pyxel/gfx/csg.hpp>
#include <pyxel/gfx/sink.hpp>
#include <pyxel/gfx/solid.hpp>
#include <pyxel/gfx/transform.hpp>
#include <pyxel/math/glm.hpp>
#include <set>
#include <stdexcept>
#include <tuple>
#include <vector>

namespace pyxel::gfx::testing {
	namespace {
		using namespace math::literals;

		constexpr double close = 1e-9;

		// the solid has a list of normals for each face, with a unit normal
		// for each corner
		void expect_complete(solid const& obj) {
			ASSERT_EQ(obj.normals().size(), obj.faces().size());
			for (size_t index = 0; index < obj.faces().size(); ++index) {
				ASSERT_EQ(obj.normals()[index].size(), obj.faces()[index].size()) << "face " << index;
				for (auto const& normal : obj.normals()[index])
					EXPECT_NEAR(glm::length(normal), 1.0, close);
			}
		}

		// Newell's method; unit length
		glm::dvec3 plane_normal(solid const& obj, size_t face_index) {
			auto const& face = obj.faces()[face_index];
			glm::dvec3 normal{};
			for (size_t index = 0; index < face.size(); ++index) {
				auto const cur = obj.vertices()[face[index]].to_glm();
				auto const next = obj.vertices()[face[(index + 1) % face.size()]].to_glm();
				normal.x += (cur.y - next.y) * (cur.z + next.z);
				normal.y += (cur.z - next.z) * (cur.x + next.x);
				normal.z += (cur.x - next.x) * (cur.y + next.y);
			}
			return glm::normalize(normal);
		}

		// calls `check` with the position and the normal of every corner
		template <typename Check>
		void for_each_corner(solid const& obj, Check check) {
			for (size_t face_index = 0; face_index < obj.faces().size(); ++face_index) {
				auto const& face = obj.faces()[face_index];
				auto const& normals = obj.normals()[face_index];
				for (size_t index = 0; index < face.size(); ++index)
					check(obj.vertices()[face[index]].to_glm(), normals[index], face_index);
			}
		}

		// every corner normal points out of the face it belongs to: less
		// than 90 degrees off the normal of its plane
		void expect_outwards(solid const& obj) {
			for_each_corner(obj, [&](glm::dvec3 const&, glm::dvec3 const& normal, size_t face_index) {
				EXPECT_GT(glm::dot(normal, plane_normal(obj, face_index)), 0.0) << "face " << face_index;
			});
		}

		// the different normals of the corners at the vertex
		std::set<std::tuple<long long, long long, long long>> normals_at(solid const& obj, glm::dvec3 const& point) {
			std::set<std::tuple<long long, long long, long long>> result{};
			auto const r = [](double value) { return std::llround(value * 1e6); };
			for_each_corner(obj, [&](glm::dvec3 const& position, glm::dvec3 const& normal, size_t) {
				if (glm::distance(position, point) < close) result.insert({r(normal.x), r(normal.y), r(normal.z)});
			});
			return result;
		}

		glm::dvec3 radial(glm::dvec3 const& position) {
			return glm::normalize(glm::dvec3{position.x, 0.0, position.z});
		}
	}  // namespace

	// ---- solid ------------------------------------------------------------

	TEST(gfx_normals, faces_without_normals_have_empty_lists) {
		solid obj{{{}, offset::at_x(1_m), offset::at_y(1_m)}, {{0, 1, 2}}};
		obj.add_face(size_t{0}, size_t{2}, size_t{1});
		obj.add_face(std::vector<size_t>{0, 1, 2});
		ASSERT_EQ(obj.normals().size(), 3u);
		for (auto const& normals : obj.normals())
			EXPECT_TRUE(normals.empty());
	}

	TEST(gfx_normals, add_face_normalizes) {
		solid obj{};
		obj.add_face({0, 1, 2}, {{0, 0, 2}, {0, 3, 0}, {4, 0, 0}});
		ASSERT_EQ(obj.normals().size(), 1u);
		EXPECT_EQ(obj.normals()[0], (solid::corner_normals{{0, 0, 1}, {0, 1, 0}, {1, 0, 0}}));
	}

	TEST(gfx_normals, add_face_rejects_bad_normals) {
		solid obj{};
		EXPECT_THROW(obj.add_face({0, 1, 2}, {{0, 0, 1}}), std::invalid_argument);
		EXPECT_THROW(obj.add_face({0, 1, 2}, {{0, 0, 1}, {0, 0, 0}, {0, 0, 1}}), std::invalid_argument);
		EXPECT_THROW(obj.add_face({0, 1, 2}, {{0, 0, 1}, {0, 0, 1}, {0, 0, std::nan("")}}), std::invalid_argument);
		EXPECT_THROW(obj.add_face({0, 1, 2}, {{0, 0, 1}, {0, 0, 1}, {0, 0, INFINITY}}), std::invalid_argument);
		EXPECT_TRUE(obj.faces().empty());
		EXPECT_TRUE(obj.normals().empty());
	}

	TEST(gfx_normals, constructor_checks_the_normals) {
		std::vector<offset> const vertices{{}, offset::at_x(1_m), offset::at_y(1_m)};
		std::vector<std::vector<size_t>> const faces{{0, 1, 2}, {0, 2, 1}};
		EXPECT_THROW((solid{vertices, faces, {{}}}), std::invalid_argument);
		EXPECT_THROW((solid{vertices, faces, {{}, {{0, 0, 1}}}}), std::invalid_argument);

		solid const obj{vertices, faces, {{}, {{0, 0, -2}, {0, 0, -2}, {0, 0, -2}}}};
		EXPECT_TRUE(obj.normals()[0].empty());
		EXPECT_EQ(obj.normals()[1], (solid::corner_normals(3, {0, 0, -1})));
	}

	TEST(gfx_normals, transform_keeps_normals_at_right_angle) {
		// a slanted face: x + y = 1, stretched along x
		solid const obj{{offset::at_x(1_m), offset::at_y(1_m), offset{1_m, 0_m, 1_m}},
		                {{0, 1, 2}},
		                {solid::corner_normals(3, {1, 1, 0})}};
		auto const stretched = obj.transform(scale(identity_matrix, 2.0, 1.0, 1.0));
		expect_complete(stretched);
		// now x / 2 + y = 1, with the normal (1/2, 1, 0)
		auto const expected = glm::normalize(glm::dvec3{.5, 1, 0});
		for (auto const& normal : stretched.normals()[0])
			EXPECT_NEAR(glm::distance(normal, expected), 0.0, close);
	}

	TEST(gfx_normals, mirroring_reverses_the_normals_with_the_faces) {
		solid const obj{{{}, offset::at_x(1_m), offset::at_y(1_m)}, {{0, 1, 2}}, {{{1, 0, 1}, {0, 1, 1}, {0, 0, 1}}}};
		auto const mirrored = obj.transform(scale(identity_matrix, -1.0, 1.0, 1.0));
		EXPECT_EQ(mirrored.faces()[0], (std::vector<size_t>{2, 1, 0}));
		auto const& normals = mirrored.normals()[0];
		ASSERT_EQ(normals.size(), 3u);
		EXPECT_NEAR(glm::distance(normals[0], glm::dvec3{0, 0, 1}), 0.0, close);
		EXPECT_NEAR(glm::distance(normals[1], glm::normalize(glm::dvec3{0, 1, 1})), 0.0, close);
		EXPECT_NEAR(glm::distance(normals[2], glm::normalize(glm::dvec3{-1, 0, 1})), 0.0, close);
	}

	TEST(gfx_normals, flattening_drops_the_normals) {
		auto const flat = solid::cube(1_m, 1_m, 1_m).transform(scale(identity_matrix, 1.0, 0.0, 1.0));
		ASSERT_EQ(flat.normals().size(), flat.faces().size());
		for (auto const& normals : flat.normals())
			EXPECT_TRUE(normals.empty());
	}

	// ---- generators -------------------------------------------------------

	TEST(gfx_normals, cube_is_flat) {
		auto const obj = solid::cube(1_m, 2_m, 3_m);
		expect_complete(obj);
		for_each_corner(obj, [&](glm::dvec3 const&, glm::dvec3 const& normal, size_t face_index) {
			EXPECT_NEAR(glm::distance(normal, plane_normal(obj, face_index)), 0.0, close);
		});
	}

	TEST(gfx_normals, prism_sides_are_radial_and_caps_flat) {
		auto const obj = solid::prism(30_cm, 5_cm, 12);
		expect_complete(obj);
		expect_outwards(obj);
		for_each_corner(obj, [&](glm::dvec3 const& position, glm::dvec3 const& normal, size_t face_index) {
			auto const face = plane_normal(obj, face_index);
			if (std::abs(face.y) > .5)
				EXPECT_NEAR(glm::distance(normal, face), 0.0, close);
			else
				EXPECT_NEAR(glm::distance(normal, radial(position)), 0.0, close);
		});
	}

	TEST(gfx_normals, prism_rim_has_a_normal_for_each_side) {
		auto const obj = solid::prism(30_cm, 5_cm, 12);
		EXPECT_EQ(normals_at(obj, {.05, .3, 0}).size(), 2u);
		EXPECT_EQ(normals_at(obj, {.05, 0, 0}).size(), 2u);
	}

	TEST(gfx_normals, pyramid_tip_looks_at_the_middle_of_its_triangle) {
		auto const sides = size_t{8};
		auto const obj = solid::pyramid(30_cm, 5_cm, sides);
		expect_complete(obj);
		expect_outwards(obj);
		// one tip normal per side, each the one of the middle of the side
		EXPECT_EQ(normals_at(obj, {0, .3, 0}).size(), sides);
		auto const slope = glm::normalize(glm::dvec2{.3, .05});
		for (size_t side = 0; side < sides; ++side) {
			auto const angle = 2 * std::numbers::pi * (static_cast<double>(side) + .5) / static_cast<double>(sides);
			auto const expected = glm::dvec3{slope.x * std::cos(angle), slope.y, slope.x * std::sin(angle)};
			auto found = false;
			for_each_corner(obj, [&](glm::dvec3 const& position, glm::dvec3 const& normal, size_t) {
				if (glm::length(position - glm::dvec3{0, .3, 0}) < close && glm::distance(normal, expected) < close)
					found = true;
			});
			EXPECT_TRUE(found) << "side " << side;
		}
	}

	TEST(gfx_normals, revolve_either_way_points_outwards) {
		std::vector<solid::profile_point> profile{{3_cm, 0_mm}, {5_cm, 0_mm}, {5_cm, 30_cm}, {3_cm, 30_cm}};
		auto const forward = solid::revolve(profile, 16);
		std::ranges::reverse(profile);
		auto const backward = solid::revolve(profile, 16);
		for (auto const* obj : {&forward, &backward}) {
			expect_complete(*obj);
			expect_outwards(*obj);
		}
	}

	TEST(gfx_normals, revolve_with_normals_shares_them) {
		// a quarter of a circle, from the rim of the base up to the axis
		std::vector<solid::profile_point> const profile{
		    {0_mm, 0_mm}, {10_cm, 0_mm}, {7.071_cm, 7.071_cm}, {0_mm, 10_cm}};
		std::vector<solid::profile_normal> const normals{{0, -1}, {1, 0}, {1, 1}, {0, 1}};
		auto const obj = solid::revolve(profile, 16, normals);
		expect_complete(obj);
		expect_outwards(obj);
		// in the middle of the arc, one normal for both bands
		EXPECT_EQ(normals_at(obj, {.07071, .07071, 0}).size(), 1u);
		// the rim of the flat base keeps two
		EXPECT_EQ(normals_at(obj, {.1, 0, 0}).size(), 2u);
	}

	TEST(gfx_normals, revolve_rejects_bad_normals) {
		std::vector<solid::profile_point> const profile{{0_mm, 0_mm}, {5_cm, 0_mm}, {0_mm, 30_cm}};
		std::vector<solid::profile_normal> const too_few{{0, -1}, {1, 0}};
		std::vector<solid::profile_normal> const zero{{0, -1}, {0, 0}, {0, 1}};
		std::vector<solid::profile_normal> const nan{{0, -1}, {std::nan(""), 0}, {0, 1}};
		EXPECT_THROW(solid::revolve(profile, 8, too_few), std::invalid_argument);
		EXPECT_THROW(solid::revolve(profile, 8, zero), std::invalid_argument);
		EXPECT_THROW(solid::revolve(profile, 8, nan), std::invalid_argument);
	}

	TEST(gfx_normals, sphere_points_away_from_its_center) {
		auto const obj = solid::sphere(10_cm, 12);
		expect_complete(obj);
		for_each_corner(obj, [&](glm::dvec3 const& position, glm::dvec3 const& normal, size_t) {
			EXPECT_NEAR(glm::distance(normal, glm::normalize(position)), 0.0, close);
		});
	}

	TEST(gfx_normals, oval_sphere_has_the_normals_of_the_ellipsoid) {
		auto const obj = solid::oval_sphere(10_cm, 20_cm, 5_cm, 16);
		expect_complete(obj);
		glm::dvec3 const radii{.1, .2, .05};
		for_each_corner(obj, [&](glm::dvec3 const& position, glm::dvec3 const& normal, size_t) {
			// the gradient of (x/a)² + (y/b)² + (z/c)²
			auto const expected = glm::normalize(position / (radii * radii));
			EXPECT_NEAR(glm::distance(normal, expected), 0.0, 1e-9);
		});
	}

	TEST(gfx_normals, rounded_cube_turns_around_the_centers_of_its_arcs) {
		auto const width = .4;
		auto const height = .3;
		auto const depth = .2;
		auto const radius = .05;
		auto const obj = solid::rounded_cube(40_cm, 30_cm, 20_cm, 5_cm, 4);
		expect_complete(obj);
		expect_outwards(obj);
		glm::dvec3 const half{width / 2, height / 2, depth / 2};
		glm::dvec3 const inner = half - radius;
		for_each_corner(obj, [&](glm::dvec3 const& position, glm::dvec3 const& normal, size_t) {
			// the nearest point of the inner box is the center of the arc
			auto const local = position - half;
			auto const center = glm::clamp(local, -inner, inner);
			auto const away = local - center;
			EXPECT_NEAR(glm::length(away), radius, 1e-9);
			EXPECT_NEAR(glm::distance(normal, away / radius), 0.0, 1e-9);
		});
	}

	TEST(gfx_normals, rounded_cube_front_stays_flat) {
		auto const obj = solid::rounded_cube(40_cm, 30_cm, 20_cm, 5_cm, 4);
		for_each_corner(obj, [&](glm::dvec3 const& position, glm::dvec3 const& normal, size_t) {
			if (position.z > .2 - close) {
				EXPECT_EQ(normal, (glm::dvec3{0, 0, 1}));
			}
		});
	}

	TEST(gfx_normals, oval_rounded_cube_with_one_radius_zero) {
		// with no rounding along an axis, the faces across it are flat, and
		// the curved ones have no part of their normals along it
		for (glm::length_t axis = 0; axis < 3; ++axis) {
			length radii[3]{5_cm, 5_cm, 5_cm};
			radii[axis] = 0_mm;
			auto const obj = solid::oval_rounded_cube(40_cm, 30_cm, 20_cm, radii[0], radii[1], radii[2], 4);
			expect_complete(obj);
			expect_outwards(obj);
			for_each_corner(obj, [&](glm::dvec3 const&, glm::dvec3 const& normal, size_t face_index) {
				auto const face = plane_normal(obj, face_index);
				if (std::abs(face[axis]) > .5)
					EXPECT_NEAR(glm::distance(normal, face), 0.0, close) << "axis " << axis;
				else
					EXPECT_EQ(normal[axis], 0.0) << "axis " << axis;
			});
		}
	}

	// ---- sink -------------------------------------------------------------

	TEST(gfx_normals, sink_bakes_the_normals) {
		sink::glm_solid mesh{};
		auto const matrix = rotate_y(identity_matrix, 90_deg);
		mesh.add_solid(solid::sphere(10_cm, 8), matrix);
		ASSERT_EQ(mesh.normals().size(), mesh.faces().size());
		for (size_t face_index = 0; face_index < mesh.faces().size(); ++face_index) {
			auto const& face = mesh.faces()[face_index];
			auto const& normals = mesh.normals()[face_index];
			ASSERT_EQ(normals.size(), face.size());
			for (size_t index = 0; index < face.size(); ++index)
				EXPECT_NEAR(glm::distance(normals[index], glm::normalize(mesh.vertices()[face[index]])), 0.0, close);
		}
	}

	TEST(gfx_normals, sink_mirrors_the_normals_with_the_faces) {
		sink::glm_solid mesh{};
		mesh.add_solid(solid::sphere(10_cm, 8), scale(identity_matrix, -1.0, 1.0, 1.0));
		for (size_t face_index = 0; face_index < mesh.faces().size(); ++face_index) {
			auto const& face = mesh.faces()[face_index];
			auto const& normals = mesh.normals()[face_index];
			for (size_t index = 0; index < face.size(); ++index)
				EXPECT_NEAR(glm::distance(normals[index], glm::normalize(mesh.vertices()[face[index]])), 0.0, close);
		}
	}

	TEST(gfx_normals, sink_keeps_unknown_normals_unknown) {
		sink::glm_solid mesh{};
		mesh.add_solid(solid{{{}, offset::at_x(1_m), offset::at_y(1_m)}, {{0, 1, 2}}}, identity_matrix);
		ASSERT_EQ(mesh.normals().size(), 1u);
		EXPECT_TRUE(mesh.normals()[0].empty());
	}

	// ---- operations -------------------------------------------------------

	TEST(gfx_normals, hole_walls_point_to_the_axis) {
		// a box with a vertical hole of 3 cm radius through its middle
		auto const block = solid::cube(20_cm, 10_cm, 20_cm).transform(translate(identity_matrix, -10_cm, 0_cm, -10_cm));
		auto const drill = solid::prism(30_cm, 3_cm, 16).transform(translate(identity_matrix, offset::at_y(-10_cm)));
		for (auto const& obj : {subtract(block, drill), cleanup(subtract(block, drill))}) {
			expect_complete(obj);
			expect_outwards(obj);
			auto walls = 0;
			for_each_corner(obj, [&](glm::dvec3 const& position, glm::dvec3 const& normal, size_t face_index) {
				auto const face = plane_normal(obj, face_index);
				auto const in_hole = glm::length(glm::dvec2{position.x, position.z}) < .031;
				if (!in_hole || std::abs(face.y) > .5) return;
				++walls;
				EXPECT_NEAR(glm::distance(normal, -radial(position)), 0.0, 1e-9);
			});
			EXPECT_GT(walls, 0);
		}
	}

	TEST(gfx_normals, cut_corners_get_normals_along_the_edge) {
		// cut a sphere in half; the new corners on the equator of a
		// sphere with an odd number of latitudes are between its rings
		auto const ball = solid::sphere(10_cm, 10);
		auto const lower =
		    solid::cube(40_cm, 20_cm, 40_cm).transform(translate(identity_matrix, -20_cm, -20_cm, -20_cm));
		auto const half = intersect(ball, lower);
		expect_complete(half);
		expect_outwards(half);
		for_each_corner(half, [&](glm::dvec3 const& position, glm::dvec3 const& normal, size_t face_index) {
			if (plane_normal(half, face_index).y > .99) return;  // the cut
			// between two normals of the sphere: no part out of their plane
			EXPECT_LT(normal.y, 1e-9);
			EXPECT_NEAR(glm::length(normal), 1.0, close);
			// close to the true one; the chord of the 36° band is off by 18° at most
			EXPECT_GT(glm::dot(normal, glm::normalize(position)), std::cos(std::numbers::pi / 10) - 1e-9);
		});
	}

	TEST(gfx_normals, cleanup_merges_flat_faces_only) {
		// two boxes side by side make one box, with flat normals
		auto const left = solid::cube(10_cm, 10_cm, 10_cm);
		auto const right = left.transform(translate(identity_matrix, offset::at_x(10_cm)));
		auto const merged = cleanup(unite(left, right));
		EXPECT_EQ(merged.faces().size(), 6u);
		expect_complete(merged);
		for_each_corner(merged, [&](glm::dvec3 const&, glm::dvec3 const& normal, size_t face_index) {
			EXPECT_NEAR(glm::distance(normal, plane_normal(merged, face_index)), 0.0, close);
		});

		// the bands of a sphere are not flat, and keep their corners
		auto const ball = solid::sphere(10_cm, 16);
		auto const tidy = cleanup(ball);
		EXPECT_EQ(tidy.faces().size(), ball.faces().size());
		expect_complete(tidy);
	}

	TEST(gfx_normals, unknown_normals_stay_unknown_through_operations) {
		auto const cube = solid::cube(10_cm, 10_cm, 10_cm);
		solid const box{cube.vertices(), cube.faces()};
		auto const other = box.transform(translate(identity_matrix, 5_cm, 5_cm, 5_cm));
		for (auto const& obj : {unite(box, other), cleanup(unite(box, other))}) {
			ASSERT_EQ(obj.normals().size(), obj.faces().size());
			for (auto const& normals : obj.normals())
				EXPECT_TRUE(normals.empty());
		}
	}
}  // namespace pyxel::gfx::testing
