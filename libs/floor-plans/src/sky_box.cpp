// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <plans/sky_box.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <format>
#include <numbers>
#include <pyxel/base/str.hpp>
#include <pyxel/io/picture.hpp>
#include <pyxel/sky.hpp>
#include <utility>
#include <vector>

namespace plans {
	namespace {
		constexpr double pi = std::numbers::pi;
		constexpr glm::vec3 luma{0.2126f, 0.7152f, 0.0722f};

		double radians(angle value) noexcept { return value.count() * pi / 180.0; }
		angle degrees(double value) noexcept { return as_deg(value * 180.0 / pi); }

		// bilinear, in the rectangle of the picture from (left, top), width
		// by height texels, at (u, v) from 0 to 1 across it; with `wrap`,
		// the left and the right edges meet
		glm::vec3 bilinear(pyxel::io::radiance_picture const& picture,
		                   double left,
		                   double top,
		                   double width,
		                   double height,
		                   double u,
		                   double v,
		                   bool wrap = false) noexcept {
			auto const x = u * width - 0.5;
			auto const y = std::clamp(v * height - 0.5, 0.0, height - 1.0);
			auto const fx = std::floor(x);
			auto const fy = std::floor(y);
			auto const a = static_cast<float>(x - fx);
			auto const b = static_cast<float>(y - fy);

			auto const columns = static_cast<long long>(width);
			auto const rows = static_cast<long long>(height);
			auto column = [&](long long index) {
				index = wrap ? ((index % columns) + columns) % columns : std::clamp(index, 0ll, columns - 1);
				return static_cast<unsigned>(static_cast<long long>(left) + index);
			};
			auto row = [&](long long index) {
				return static_cast<unsigned>(static_cast<long long>(top) + std::clamp(index, 0ll, rows - 1));
			};
			auto const x0 = static_cast<long long>(fx);
			auto const y0 = static_cast<long long>(fy);
			auto const upper = picture.at(column(x0), row(y0)) * (1 - a) + picture.at(column(x0 + 1), row(y0)) * a;
			auto const lower =
			    picture.at(column(x0), row(y0 + 1)) * (1 - a) + picture.at(column(x0 + 1), row(y0 + 1)) * a;
			return upper * (1 - b) + lower * b;
		}

		// the middle looks along -Z, the edges meet along +Z, the top
		// looks up (see tools/prepare_sky.py)
		glm::vec3 equirectangular(pyxel::io::radiance_picture const& picture, glm::vec3 const& direction) noexcept {
			auto const u = 0.5 + std::atan2(direction.x, -direction.z) / (2.0 * pi);
			auto const v = std::acos(std::clamp(static_cast<double>(direction.y), -1.0, 1.0)) / pi;
			return bilinear(picture, 0, 0, picture.width, picture.height, u, v, true);
		}

		// The side of the cube a direction looks at, and where on it, from
		// (0, 0) in the top left corner to (1, 1), each side turned as its
		// square in the `cross` (see Pictures in plans-schema.md).
		struct on_side {
			cube_side side{};
			double u{};
			double v{};
		};

		on_side side_of(glm::vec3 const& d) noexcept {
			auto const ax = std::abs(d.x);
			auto const ay = std::abs(d.y);
			auto const az = std::abs(d.z);
			cube_side side{};
			double s{};
			double t{};
			if (ax >= ay && ax >= az) {
				side = d.x > 0 ? cube_side::right : cube_side::left;
				s = (d.x > 0 ? d.z : -d.z) / ax;
				t = -d.y / ax;
			} else if (ay >= az) {
				side = d.y > 0 ? cube_side::up : cube_side::down;
				s = d.x / ay;
				t = (d.y > 0 ? -d.z : d.z) / ay;
			} else {
				side = d.z > 0 ? cube_side::front : cube_side::back;
				s = (d.z > 0 ? -d.x : d.x) / az;
				t = -d.y / az;
			}
			return {.side = side, .u = (s + 1.0) / 2.0, .v = (t + 1.0) / 2.0};
		}

		// the squares of the sides in the `cross`, by cube_side
		constexpr std::array<std::array<unsigned, 2>, 6> cross_squares{{
		    {0, 1},  // left
		    {2, 1},  // right
		    {1, 1},  // back
		    {3, 1},  // front
		    {1, 2},  // down
		    {1, 0},  // up
		}};

		pyxel::sky_source source_of(sky::layout kind, std::vector<pyxel::io::radiance_picture> const& pictures) {
			using enum sky::layout;
			switch (kind) {
				case cube:
					return [&pictures](glm::vec3 const& direction) {
						auto const [side, u, v] = side_of(direction);
						auto const& picture = pictures[static_cast<size_t>(side)];
						return bilinear(picture, 0, 0, picture.width, picture.height, u, v);
					};
				case cross:
					return [&picture = pictures.front()](glm::vec3 const& direction) {
						auto const [side, u, v] = side_of(direction);
						auto const width = picture.width / 4.0;
						auto const height = picture.height / 3.0;
						auto const [column, row] = cross_squares[static_cast<size_t>(side)];
						// whole texels, so no side takes in its neighbor
						auto const left = std::floor(column * width);
						auto const top = std::floor(row * height);
						return bilinear(picture, left, top, std::floor((column + 1) * width) - left,
						                std::floor((row + 1) * height) - top, u, v);
					};
				case panorama:
				case hdri:
					break;
			}
			return [&picture = pictures.front()](glm::vec3 const& direction) {
				return equirectangular(picture, direction);
			};
		}

		// from the space of the sky to the world, as the scene shader turns
		// the sky by pyxel::lighting::sky_yaw
		glm::vec3 turned(glm::vec3 const& direction, double yaw) noexcept {
			auto const c = static_cast<float>(std::cos(yaw));
			auto const s = static_cast<float>(std::sin(yaw));
			return {direction.x * c + direction.z * s, direction.y, -direction.x * s + direction.z * c};
		}
	}  // namespace

	std::optional<pyxel::built_sky> build_sky_map(sky const& box,
	                                              pyxel::io::file_list& files,
	                                              std::stop_token const& token,
	                                              pyxel::sky_build_options options) {
		auto const expected = box.kind == sky::layout::cube ? 6u : 1u;
		if (box.pictures.size() != expected) {
			throw sky_box_error{std::format("the sky box needs {} pictures, not {}", expected, box.pictures.size()),
			                    box.pictures.empty() ? resource{} : box.pictures.front()};
		}

		std::vector<pyxel::io::radiance_picture> pictures{};
		pictures.reserve(box.pictures.size());
		for (auto const& item : box.pictures) {
			auto const stats = pyxel::io::stats_of(item.path);
			files.add(item.path, stats);
			auto picture = stats ? pyxel::io::read_radiance(item.path) : std::nullopt;
			if (!picture) {
				throw sky_box_error{
				    std::format("cannot read the picture of the sky box: {}", pyxel::as_sv(item.path.u8string())),
				    item};
			}
			pictures.push_back(std::move(*picture));
			if (token.stop_requested()) return std::nullopt;
		}

		options.find_sun = box.kind == sky::layout::hdri;
		return pyxel::build_sky(source_of(box.kind, pictures), options, token);
	}

	glm::vec3 direction_of(compass_aim const& aim, angle north) noexcept {
		// on the plan, the direction lies `yaw` clockwise from north
		auto const on_plan = radians(north + aim.yaw);
		auto const pitch = radians(aim.pitch);
		return glm::normalize(glm::vec3{
		    static_cast<float>(std::cos(on_plan) * std::cos(pitch)),
		    static_cast<float>(std::sin(pitch)),
		    static_cast<float>(std::sin(on_plan) * std::cos(pitch)),
		});
	}

	compass_aim compass_of(glm::vec3 const& direction, angle north) noexcept {
		auto const length = static_cast<double>(glm::length(direction));
		if (length <= 0.0) return {};
		auto const pitch = std::asin(std::clamp(static_cast<double>(direction.y) / length, -1.0, 1.0));
		// straight up or down, any yaw is as good
		auto const flat = std::hypot(static_cast<double>(direction.x), static_cast<double>(direction.z));
		auto yaw =
		    flat > 0.0 ? std::fmod(degrees(std::atan2(direction.z, direction.x)).count() - north.count(), 360.0) : 0.0;
		if (yaw < 0.0) yaw += 360.0;
		return {.yaw = as_deg(yaw), .pitch = degrees(pitch)};
	}

	float sky_yaw_of(angle north, angle seam) noexcept {
		// the seam is +Z of the map, which the yaw takes to (sin, 0, cos)
		// in the world, at 90 degrees less the yaw on the plan
		return static_cast<float>(std::remainder(radians(90.0_deg - north - seam), 2.0 * pi));
	}

	pyxel::lighting light_of(sky const& box, angle north, pyxel::built_sky const& built, angle seam) {
		auto const map = pyxel::read_sky_map(built.bytes);

		pyxel::lighting result{};
		result.sky_yaw = sky_yaw_of(north, seam);
		auto const yaw = static_cast<double>(result.sky_yaw);

		// the light of the sky on the ground, with the map of 1 on average
		auto const sky_up =
		    map ? static_cast<double>(glm::dot(pyxel::irradiance_at(*map, {0.0f, 1.0f, 0.0f}), luma)) : pi;
		auto sun_yaw = box.sun.yaw;
		auto sun_pitch = box.sun.pitch;
		auto intensity = box.sun.intensity;
		auto ambience = box.sun.ambience;
		glm::vec3 sun_color{1.0f};
		if (box.kind == sky::layout::hdri) {
			// the picture's own units, in lux
			auto const found_sky = sky_up * built.scale;
			auto const found_sun = built.sun ? static_cast<double>(glm::dot(built.sun->illuminance, luma)) : 0.0;
			auto scale = 0.0;
			if (ambience && found_sky > 0.0) {
				scale = *ambience / found_sky;
			} else if (intensity && found_sun > 0.0) {
				scale = *intensity / found_sun;
			} else if (found_sky > 0.0) {
				scale = sunlight::default_ambience / found_sky;
			}
			if (!ambience) ambience = found_sky * scale;
			if (!intensity) intensity = found_sun * scale;

			if (built.sun && found_sun > 0.0) {
				sun_color = built.sun->illuminance / static_cast<float>(found_sun);
				// where the sun of the picture is, in the world
				auto const found = compass_of(turned(built.sun->towards, yaw), north);
				if (!sun_pitch) sun_pitch = found.pitch;
				if (!sun_yaw) sun_yaw = found.yaw;
			}
		}

		auto const pitch = radians(sun_pitch.value_or(sunlight::default_pitch));
		result.towards_sun = direction_of(
		    {.yaw = sun_yaw.value_or(sunlight::default_yaw), .pitch = sun_pitch.value_or(sunlight::default_pitch)},
		    north);

		auto const sun_lux = intensity.value_or(sunlight::default_intensity);
		auto const sky_lux = ambience.value_or(sunlight::default_ambience);
		// below the horizon, the ground is in the way; the trace of it left
		// keeps the background, which the shader scales by the sun, in sight
		static constexpr double trace = 1e-6;
		auto const shining = pitch >= 0.0 && sun_lux > 0.0 ? sun_lux : std::max(sky_lux, 1.0) * trace;
		result.sun_illuminance = sun_color * static_cast<float>(shining);
		// the sky lights the ground with the ambience, as π lights it from
		// a sky of 1 everywhere
		result.ambient_illuminance = glm::vec3{static_cast<float>(sky_lux * pi / (sky_up > 0.0 ? sky_up : pi))};

		// a white surface facing the sun shows as with the viewer's own sun
		// of 1 lux and its ambient light of 0.2 of it (see pyxel::sun)
		auto const lit = shining + sky_lux;
		result.exposure = lit > 0.0 ? static_cast<float>(1.2 / lit) : 1.0f;
		result.emissive_luminance /= result.exposure;

		// the median of the sky as bright as the sky is: background_stops
		// sets it against a grey card of 18% facing the sun
		auto const median = map ? static_cast<double>(map->median) : 1.0;
		auto const sun_luminance = static_cast<double>(glm::dot(result.sun_illuminance, luma));
		auto const ambient = static_cast<double>(result.ambient_illuminance.g);
		if (sun_luminance > 0.0 && ambient > 0.0) {
			result.background_stops = static_cast<float>(std::log2(ambient * median / (0.18 * sun_luminance)));
		}
		return result;
	}
}  // namespace plans
