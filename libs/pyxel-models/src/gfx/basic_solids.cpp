// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <numbers>
#include <optional>
#include <pyxel/gfx/solid.hpp>
#include <pyxel/gfx/transform.hpp>
#include <stdexcept>
#include <utility>
#include <vector>

namespace pyxel::gfx {
	namespace {
		// `what` names the argument, e.g. "cube: the width"; NaN fails both checks
		void require_positive(length value, char const* what) {
			if (!(value > length{})) throw std::invalid_argument(std::format("{} must be larger than zero", what));
			if (!std::isfinite(value.count())) throw std::invalid_argument(std::format("{} must be finite", what));
		}

		void require_not_negative(length value, char const* what) {
			if (!(value >= length{})) throw std::invalid_argument(std::format("{} must not be negative", what));
			if (!std::isfinite(value.count())) throw std::invalid_argument(std::format("{} must be finite", what));
		}

		struct corner {
			offset point;
			glm::dvec3 normal;
		};

		// adds the face with its corners; repeated neighbors are merged,
		// keeping the normal of the first one, and faces left with less than
		// three vertices are dropped
		void add_corners(solid& result, std::vector<corner> const& corners) {
			std::vector<size_t> face{};
			solid::corner_normals normals{};
			face.reserve(corners.size());
			normals.reserve(corners.size());
			for (auto const& [point, normal] : corners) {
				auto const vertex = result.add_vert(point);
				if (!face.empty() && face.back() == vertex) continue;
				face.push_back(vertex);
				normals.push_back(normal);
			}
			while (face.size() > 1 && face.front() == face.back()) {
				face.pop_back();
				normals.pop_back();
			}
			if (face.size() >= 3) result.add_face(face, std::move(normals));
		}
	}  // namespace

	namespace {
		// A zero radius flattens the sphere along its axis, so wherever the
		// unit sphere has a part along that axis, the normal goes along it
		// only; empty, where it does not.
		std::optional<glm::dvec3> flattened(glm::dvec3 const& unit, glm::dvec3 const& radii) {
			glm::dvec3 flat{};
			for (glm::length_t axis = 0; axis < 3; ++axis) {
				if (!(radii[axis] > 0.0) && std::abs(unit[axis]) > 1e-12) flat[axis] = std::copysign(1.0, unit[axis]);
			}
			if (flat == glm::dvec3{}) return std::nullopt;
			return glm::normalize(flat);
		}

		// The normal of the point `unit` on the unit sphere, once the sphere
		// is stretched by `radii`: unit / radii, normalized; see flattened()
		// for the zero radii.
		glm::dvec3 ellipsoid_normal(glm::dvec3 const& unit, glm::dvec3 const& radii) {
			if (auto const flat = flattened(unit, radii)) return *flat;
			glm::dvec3 curved{};
			for (glm::length_t axis = 0; axis < 3; ++axis) {
				if (radii[axis] > 0.0) curved[axis] = unit[axis] / radii[axis];
			}
			return glm::normalize(curved);
		}
	}  // namespace

	solid solid::cube(length width, length height, length depth) {
		require_positive(width, "cube: the width");
		require_positive(height, "cube: the height");
		require_positive(depth, "cube: the depth");

		solid result{};
		result.reserve(8, 6);
		size_t v[8]{};
		for (size_t index = 0; index < 8; ++index) {
			v[index] = result.add_vert(index & 4 ? width : length{}, index & 2 ? height : length{},
			                           index & 1 ? depth : length{});
		}
		// counter-clockwise, when seen from outside; flat
		auto const add_face = [&result](std::vector<size_t> const& face, glm::dvec3 const& normal) {
			result.add_face(face, solid::corner_normals(face.size(), normal));
		};
		add_face({v[0], v[1], v[3], v[2]}, {-1, 0, 0});
		add_face({v[4], v[6], v[7], v[5]}, {1, 0, 0});
		add_face({v[0], v[4], v[5], v[1]}, {0, -1, 0});
		add_face({v[2], v[3], v[7], v[6]}, {0, 1, 0});
		add_face({v[0], v[2], v[6], v[4]}, {0, 0, -1});
		add_face({v[1], v[5], v[7], v[3]}, {0, 0, 1});
		return result;
	}

	solid solid::prism(length height, length radius, size_t sides) {
		require_positive(height, "prism: the height");
		require_positive(radius, "prism: the radius");
		std::array<profile_point, 4> const profile{
		    {{length{}, length{}}, {radius, length{}}, {radius, height}, {length{}, height}}};
		return revolve(profile, sides);
	}

	solid solid::pyramid(length height, length radius, size_t sides) {
		require_positive(height, "pyramid: the height");
		require_positive(radius, "pyramid: the radius");
		std::array<profile_point, 3> const profile{{{length{}, length{}}, {radius, length{}}, {length{}, height}}};
		return revolve(profile, sides);
	}

	solid solid::sphere(length radius, size_t longitudes) {
		require_positive(radius, "sphere: the radius");
		if (longitudes < 4) throw std::invalid_argument("sphere: at least 4 longitudes are needed");

		// a half circle from the south pole to the north one; the poles are
		// put exactly on the axis, where cos(±pi/2) would only be close to it;
		// the normals point away from the center
		auto const latitudes = longitudes / 2;
		std::vector<profile_point> profile{};
		std::vector<profile_normal> normals{};
		profile.reserve(latitudes + 1);
		normals.reserve(latitudes + 1);
		profile.push_back({length{}, -radius});
		normals.push_back({0.0, -1.0});
		for (size_t index = 1; index < latitudes; ++index) {
			auto const angle = std::numbers::pi * (static_cast<double>(index) / static_cast<double>(latitudes) - .5);
			profile.push_back({length{radius * std::cos(angle)}, length{radius * std::sin(angle)}});
			normals.push_back({std::cos(angle), std::sin(angle)});
		}
		profile.push_back({length{}, radius});
		normals.push_back({0.0, 1.0});
		return revolve(profile, longitudes, normals);
	}

	// stretching along the axes keeps the faces flat; the normals are
	// turned by the transformation
	solid solid::oval_sphere(length rx, std::optional<length> ry, std::optional<length> rz, size_t longitudes) {
		auto const radius_y = ry.value_or(rx);
		auto const radius_z = rz.value_or(rx);
		require_positive(rx, "oval_sphere: the radius along x");
		require_positive(radius_y, "oval_sphere: the radius along y");
		require_positive(radius_z, "oval_sphere: the radius along z");

		auto const circular = sphere(rx, longitudes);
		if (radius_y == rx && radius_z == rx) return circular;
		return circular.transform(
		    scale(identity_matrix, 1.0, radius_y.count() / rx.count(), radius_z.count() / rx.count()));
	}

	solid solid::rounded_cube(length width, length height, length depth, length radius, size_t segments) {
		require_positive(width, "rounded_cube: the width");
		require_positive(height, "rounded_cube: the height");
		require_positive(depth, "rounded_cube: the depth");
		require_not_negative(radius, "rounded_cube: the radius");
		if (segments < 1) throw std::invalid_argument("rounded_cube: at least 1 segment is needed");

		// one radius for all the axes keeps the rounding circular
		auto const r = std::min({radius, length{width / 2}, length{height / 2}, length{depth / 2}});
		return oval_rounded_cube(width, height, depth, r, r, r, segments);
	}

	// A UV sphere, stretched to the radii, cut along the equator and along the
	// four meridians at the axes; each eighth is moved out to its corner of
	// the box. The cuts open up into the flat faces and the quarter cylinders
	// along the edges.
	solid solid::oval_rounded_cube(length width,
	                               length height,
	                               length depth,
	                               length rx,
	                               std::optional<length> ry,
	                               std::optional<length> rz,
	                               size_t segments) {
		require_positive(width, "oval_rounded_cube: the width");
		require_positive(height, "oval_rounded_cube: the height");
		require_positive(depth, "oval_rounded_cube: the depth");
		auto const radius_y = ry.value_or(rx);
		auto const radius_z = rz.value_or(rx);
		require_not_negative(rx, "oval_rounded_cube: the radius along x");
		require_not_negative(radius_y, "oval_rounded_cube: the radius along y");
		require_not_negative(radius_z, "oval_rounded_cube: the radius along z");
		if (segments < 1) throw std::invalid_argument("oval_rounded_cube: at least 1 segment is needed");

		// every radius stops at half of its own dimension
		auto const r_x = std::min(rx, length{width / 2});
		auto const r_y = std::min(radius_y, length{height / 2});
		auto const r_z = std::min(radius_z, length{depth / 2});
		if (!(r_x > length{}) && !(r_y > length{}) && !(r_z > length{})) return cube(width, height, depth);

		// centers of the corner ellipsoids, relative to the center of the box
		auto const inner_x = length{width / 2} - r_x;
		auto const inner_y = length{height / 2} - r_y;
		auto const inner_z = length{depth / 2} - r_z;

		auto const quarter = std::numbers::pi / 2;
		auto const steps = static_cast<double>(segments);

		// rows from the south pole to the north one, the equator twice
		struct row {
			double angle;
			length center_y;
		};
		std::vector<row> rows{};
		for (int hemisphere = 0; hemisphere < 2; ++hemisphere) {
			for (size_t step = 0; step <= segments; ++step) {
				rows.push_back(
				    {quarter * (hemisphere - 1 + static_cast<double>(step) / steps), hemisphere ? inner_y : -inner_y});
			}
		}

		// columns around the Y axis, from +x towards +z; the meridians at the
		// axes twice
		struct column {
			double angle;
			length center_x;
			length center_z;
		};
		std::vector<column> columns{};
		for (int quadrant = 0; quadrant < 4; ++quadrant) {
			auto const center_x = quadrant == 0 || quadrant == 3 ? inner_x : -inner_x;
			auto const center_z = quadrant < 2 ? inner_z : -inner_z;
			for (size_t step = 0; step <= segments; ++step)
				columns.push_back({quarter * (quadrant + static_cast<double>(step) / steps), center_x, center_z});
		}

		// the minimal corner is at the origin
		offset const center{length{width / 2}, length{height / 2}, length{depth / 2}};
		glm::dvec3 const radii{r_x.count(), r_y.count(), r_z.count()};
		auto const point = [&](row const& lat, column const& lon) {
			// exact zeros at the poles and on the axes keep the cut faces flat
			auto const at_pole = std::abs(std::abs(lat.angle) - quarter) < 1e-12;
			auto const cos_lat = at_pole ? 0.0 : std::cos(lat.angle);
			auto const sin_lat = at_pole ? std::copysign(1.0, lat.angle) : std::sin(lat.angle);
			auto const along = [](double angle) {
				auto const turns = angle / (std::numbers::pi / 2);
				auto const nearest = std::round(turns);
				if (std::abs(turns - nearest) < 1e-12) {
					switch (static_cast<int>(nearest) % 4) {
						case 0:
							return std::pair{1.0, 0.0};
						case 1:
							return std::pair{0.0, 1.0};
						case 2:
							return std::pair{-1.0, 0.0};
						default:
							return std::pair{0.0, -1.0};
					}
				}
				return std::pair{std::cos(angle), std::sin(angle)};
			};
			auto const [cos_lon, sin_lon] = along(lon.angle);
			// the direction on the unit sphere, before stretching
			glm::dvec3 const unit{cos_lat * cos_lon, sin_lat, cos_lat * sin_lon};
			return corner{
			    offset{length{center.x + lon.center_x + r_x * unit.x}, length{center.y + lat.center_y + r_y * unit.y},
			           length{center.z + lon.center_z + r_z * unit.z}},
			    ellipsoid_normal(unit, radii)};
		};

		solid result{};
		auto const count = columns.size();
		for (size_t lat = 0; lat + 1 < rows.size(); ++lat) {
			for (size_t lon = 0; lon < count; ++lon) {
				auto const next = (lon + 1) % count;
				std::vector<corner> corners{point(rows[lat], columns[lon]), point(rows[lat + 1], columns[lon]),
				                            point(rows[lat + 1], columns[next]), point(rows[lat], columns[next])};
				// a zero radius flattens a whole band into a plane, the
				// corners on its rim included, which have the normal of the
				// side they lie on: the middle of the face tells
				auto const middle_lat = (rows[lat].angle + rows[lat + 1].angle) / 2;
				auto const last = next == 0 ? 4 * quarter : columns[next].angle;
				auto const middle_lon = (columns[lon].angle + last) / 2;
				glm::dvec3 const middle{std::cos(middle_lat) * std::cos(middle_lon), std::sin(middle_lat),
				                        std::cos(middle_lat) * std::sin(middle_lon)};
				if (auto const flat = flattened(middle, radii)) {
					for (auto& item : corners)
						item.normal = *flat;
				}
				add_corners(result, corners);
			}
		}

		// the flat bottom and top: the poles of the four quadrants
		std::vector<corner> bottom{};
		std::vector<corner> top{};
		for (auto const& lon : columns) {
			bottom.push_back(point(rows.front(), lon));
			top.push_back(point(rows.back(), lon));
		}
		add_corners(result, bottom);
		std::ranges::reverse(top);
		add_corners(result, top);
		return result;
	}
}  // namespace pyxel::gfx
