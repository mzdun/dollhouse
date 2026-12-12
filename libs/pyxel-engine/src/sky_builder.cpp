// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <pyxel/sky_builder.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <numbers>
#include <thread>
#include <utility>
#include <vector>

// The steps follow tools/prepare_sky.py, which has the reasons behind them.
namespace pyxel {
	namespace {
		// the file is little-endian, as is every machine it runs on
		static_assert(std::endian::native == std::endian::little);

		constexpr double pi = std::numbers::pi;
		constexpr glm::dvec3 luma{0.2126, 0.7152, 0.0722};

		double luminance_of(glm::dvec3 const& color) noexcept { return glm::dot(color, luma); }

		// The six faces, size by size texels each, in the order of the cube
		// maps of D3D and Vulkan: +X, -X, +Y, -Y, +Z, -Z, row by row.
		struct cube {
			unsigned size{};
			std::vector<glm::dvec3> texels{};

			explicit cube(unsigned size) : size{size}, texels(sky_map::faces * size * size) {}

			glm::dvec3& at(unsigned face, unsigned row, unsigned column) noexcept {
				return texels[(static_cast<size_t>(face) * size + row) * size + column];
			}
			glm::dvec3 const& at(unsigned face, unsigned row, unsigned column) const noexcept {
				return texels[(static_cast<size_t>(face) * size + row) * size + column];
			}
		};

		// from -1 to 1 across a face, at the given offset into a texel
		double coord(unsigned index, unsigned size, double offset = 0.5) noexcept {
			return (index + offset) / size * 2.0 - 1.0;
		}

		glm::dvec3 face_direction(unsigned face, double s, double t) noexcept {
			glm::dvec3 result{};
			switch (face) {
				case 0:
					result = {1.0, -t, -s};
					break;
				case 1:
					result = {-1.0, -t, s};
					break;
				case 2:
					result = {s, 1.0, t};
					break;
				case 3:
					result = {s, -1.0, -t};
					break;
				case 4:
					result = {s, -t, 1.0};
					break;
				default:
					result = {-s, -t, -1.0};
					break;
			}
			return glm::normalize(result);
		}

		double solid_angle(unsigned size, double s, double t) noexcept {
			auto const side = 2.0 / size;
			return side * side / std::pow(1.0 + s * s + t * t, 1.5);
		}

		// Runs `row` for each of the rows, on every core; false, if stopped.
		template <typename Row>
		bool each_row(size_t count, std::stop_token const& token, Row const& row) {
			std::atomic<size_t> next{0};
			auto const workers = std::max(1u, std::thread::hardware_concurrency());
			{
				std::vector<std::jthread> threads{};
				threads.reserve(workers);
				for (unsigned index = 0; index < workers; ++index) {
					threads.emplace_back([&] {
						for (auto current = next++; current < count && !token.stop_requested(); current = next++) {
							row(current);
						}
					});
				}
			}
			return !token.stop_requested();
		}

		// every face, with two by two samples in each texel, averaged, so a
		// picture larger than the cube is not undersampled
		std::optional<cube> sample(sky_source const& source, unsigned size, std::stop_token const& token) {
			cube result{size};
			auto const done = each_row(sky_map::faces * size, token, [&](size_t index) {
				auto const face = static_cast<unsigned>(index / size);
				auto const row = static_cast<unsigned>(index % size);
				for (unsigned column = 0; column < size; ++column) {
					glm::dvec3 sum{};
					for (auto const dt : {0.25, 0.75}) {
						for (auto const ds : {0.25, 0.75}) {
							auto const direction = face_direction(face, coord(column, size, ds), coord(row, size, dt));
							sum += glm::dvec3{source(glm::vec3{direction})};
						}
					}
					result.at(face, row, column) = sum / 4.0;
				}
			});
			if (!done) return std::nullopt;
			return result;
		}

		cube downsample(cube const& source) {
			cube result{source.size / 2};
			for (unsigned face = 0; face < sky_map::faces; ++face) {
				for (unsigned row = 0; row < result.size; ++row) {
					for (unsigned column = 0; column < result.size; ++column) {
						result.at(face, row, column) =
						    (source.at(face, 2 * row, 2 * column) + source.at(face, 2 * row, 2 * column + 1) +
						     source.at(face, 2 * row + 1, 2 * column) + source.at(face, 2 * row + 1, 2 * column + 1)) /
						    4.0;
					}
				}
			}
			return result;
		}

		// calls `texel` with the direction, the solid angle and the value
		// of each texel
		template <typename Texel>
		void each_texel(cube const& map, Texel const& texel) {
			for (unsigned face = 0; face < sky_map::faces; ++face) {
				for (unsigned row = 0; row < map.size; ++row) {
					auto const t = coord(row, map.size);
					for (unsigned column = 0; column < map.size; ++column) {
						auto const s = coord(column, map.size);
						texel(face_direction(face, s, t), solid_angle(map.size, s, t), map.at(face, row, column));
					}
				}
			}
		}

		double weighted_median(std::vector<std::pair<double, double>> values) {
			std::ranges::sort(values);
			auto total = 0.0;
			for (auto const& [value, weight] : values) {
				total += weight;
			}
			auto sum = 0.0;
			for (auto const& [value, weight] : values) {
				sum += weight;
				if (sum >= total / 2) return value;
			}
			// GCOV_EXCL_START
			[[unlikely]];
			return values.empty() ? 0.0 : values.back().first;
			// GCOV_EXCL_STOP
		}

		// The sun: the texels near the brightest spot, brighter than most of
		// the sky by far, lose what they have above that; nothing, if no
		// texel is that bright.
		std::optional<found_sun> cut_out_sun(cube& map) {
			// as bright as a clear sky gets near the sun, and no brighter
			static constexpr double above_median = 64.0;
			static constexpr double sun_radius = 10.0 * pi / 180.0;

			std::vector<std::pair<double, double>> luminances{};
			luminances.reserve(map.texels.size());
			each_texel(map, [&](glm::dvec3 const&, double angle, glm::dvec3 const& value) {
				luminances.emplace_back(luminance_of(value), angle);
			});
			auto const limit = weighted_median(std::move(luminances)) * above_median;
			if (limit <= 0.0) return std::nullopt;

			// the brightest spot, at the size of a few degrees
			auto coarse = map;
			while (coarse.size > 32) {
				coarse = downsample(coarse);
			}
			glm::dvec3 brightest{};
			auto peak = 0.0;
			each_texel(coarse, [&](glm::dvec3 const& direction, double, glm::dvec3 const& value) {
				if (auto const luminance = luminance_of(value); luminance > peak) {
					peak = luminance;
					brightest = direction;
				}
			});
			if (peak <= limit) return std::nullopt;

			auto const near_cos = std::cos(sun_radius);
			auto const near = [&](glm::dvec3 const& direction, double luminance) {
				return luminance > limit && glm::dot(direction, brightest) >= near_cos;
			};

			// where the light above the limit comes from
			glm::dvec3 towards{};
			each_texel(map, [&](glm::dvec3 const& direction, double angle, glm::dvec3 const& value) {
				auto const luminance = luminance_of(value);
				if (near(direction, luminance)) towards += direction * ((luminance - limit) * angle);
			});
			if (glm::length(towards) <= 0.0) return std::nullopt;
			towards = glm::normalize(towards);

			glm::dvec3 illuminance{};
			for (unsigned face = 0; face < sky_map::faces; ++face) {
				for (unsigned row = 0; row < map.size; ++row) {
					auto const t = coord(row, map.size);
					for (unsigned column = 0; column < map.size; ++column) {
						auto const s = coord(column, map.size);
						auto const direction = face_direction(face, s, t);
						auto& value = map.at(face, row, column);
						auto const luminance = luminance_of(value);
						if (!near(direction, luminance)) continue;
						auto const kept = value * (limit / luminance);
						illuminance += (value - kept) *  // GCOV_EXCL_LINE -- next is visited, this one is not...
						               (solid_angle(map.size, s, t) * std::max(glm::dot(direction, towards), 0.0));
						value = kept;
					}
				}
			}
			return found_sun{.towards = glm::vec3{towards}, .illuminance = glm::vec3{illuminance}};
		}

		// bilinear within a face, with no filtering across the edges
		glm::dvec3 bilinear(cube const& map, unsigned face, double s, double t) noexcept {
			auto const last = static_cast<double>(map.size - 1);
			auto const fs = std::clamp(s * map.size - 0.5, 0.0, last);
			auto const ft = std::clamp(t * map.size - 0.5, 0.0, last);
			auto const s0 = static_cast<unsigned>(fs);
			auto const t0 = static_cast<unsigned>(ft);
			auto const s1 = std::min(s0 + 1, map.size - 1);
			auto const t1 = std::min(t0 + 1, map.size - 1);
			auto const a = fs - s0;
			auto const b = ft - t0;
			auto const top = map.at(face, t0, s0) * (1 - a) + map.at(face, t0, s1) * a;
			auto const bottom = map.at(face, t1, s0) * (1 - a) + map.at(face, t1, s1) * a;
			return top * (1 - b) + bottom * b;
		}

		// linear between the levels of the pyramid
		glm::dvec3 sample_pyramid(std::vector<cube> const& pyramid, glm::dvec3 const& direction, double lod) noexcept {
			auto const ax = std::abs(direction.x);
			auto const ay = std::abs(direction.y);
			auto const az = std::abs(direction.z);
			unsigned face{};
			double major{};
			double sc{};
			double tc{};
			if (ax >= ay && ax >= az) {
				face = direction.x > 0 ? 0 : 1;
				major = ax;
				sc = direction.x > 0 ? -direction.z : direction.z;
				tc = -direction.y;
			} else if (ay >= az) {
				face = direction.y > 0 ? 2 : 3;
				major = ay;
				sc = direction.x;
				tc = direction.y > 0 ? direction.z : -direction.z;
			} else {
				face = direction.z > 0 ? 4 : 5;
				major = az;
				sc = direction.z > 0 ? direction.x : -direction.x;
				tc = -direction.y;
			}
			auto const s = (sc / major + 1.0) * 0.5;
			auto const t = (tc / major + 1.0) * 0.5;

			lod = std::clamp(lod, 0.0, static_cast<double>(pyramid.size() - 1));
			auto const low = static_cast<size_t>(lod);
			auto const fraction = lod - static_cast<double>(low);
			auto here = bilinear(pyramid[low], face, s, t);
			if (low + 1 < pyramid.size() && fraction > 0.0) {
				here = here * (1 - fraction) + bilinear(pyramid[low + 1], face, s, t) * fraction;
			}
			return here;
		}

		// the bits of an index in the reverse order, as a fraction (the van
		// der Corput sequence)
		double radical_inverse(std::uint32_t bits) noexcept {
			bits = (bits << 16) | (bits >> 16);
			bits = ((bits & 0x55555555u) << 1) | ((bits & 0xAAAAAAAAu) >> 1);
			bits = ((bits & 0x33333333u) << 2) | ((bits & 0xCCCCCCCCu) >> 2);
			bits = ((bits & 0x0F0F0F0Fu) << 4) | ((bits & 0xF0F0F0F0u) >> 4);
			bits = ((bits & 0x00FF00FFu) << 8) | ((bits & 0xFF00FF00u) >> 8);
			return static_cast<double>(bits) / 4294967296.0;
		}

		// One direction of the GGX lobe, around +Z, with N = V = R (the
		// split sum): where the light comes from, its weight and the level
		// of the pyramid as wide as the part of the lobe it stands for.
		struct lobe_sample {
			glm::dvec3 half{};
			double cos_theta{};
			double n_dot_l{};
			double lod{};
		};

		std::vector<lobe_sample> lobe(double roughness, unsigned samples, unsigned source_size) {
			auto const alpha = roughness * roughness;
			auto const alpha2 = alpha * alpha;
			auto const source_texel = 4.0 * pi / (6.0 * source_size * source_size);

			std::vector<lobe_sample> result{};
			for (unsigned index = 0; index < samples; ++index) {
				auto const u1 = static_cast<double>(index) / samples;
				auto const u2 = radical_inverse(index);
				auto const phi = 2.0 * pi * u1;
				auto const cos_theta = std::sqrt((1.0 - u2) / (1.0 + (alpha2 - 1.0) * u2));
				auto const sin_theta = std::sqrt(1.0 - cos_theta * cos_theta);
				auto const n_dot_l = 2.0 * cos_theta * cos_theta - 1.0;
				if (n_dot_l <= 0.0) continue;
				auto const ggx = cos_theta * cos_theta * (alpha2 - 1.0) + 1.0;
				auto const d = alpha2 / (pi * ggx * ggx);
				auto const sample_angle = 4.0 / (samples * d);
				result.push_back({
				    .half = {sin_theta * std::cos(phi), sin_theta * std::sin(phi), cos_theta},
				    .cos_theta = cos_theta,
				    .n_dot_l = n_dot_l,
				    .lod = 0.5 * std::log2(sample_angle / source_texel) + 1.0,
				});
			}
			return result;
		}

		std::optional<cube> prefilter(std::vector<cube> const& pyramid,
		                              unsigned size,
		                              double roughness,
		                              unsigned samples,
		                              std::stop_token const& token) {
			auto const directions = lobe(roughness, samples, pyramid.front().size);
			cube result{size};
			auto const done = each_row(sky_map::faces * size, token, [&](size_t index) {
				auto const face = static_cast<unsigned>(index / size);
				auto const row = static_cast<unsigned>(index % size);
				for (unsigned column = 0; column < size; ++column) {
					auto const normal = face_direction(face, coord(column, size), coord(row, size));
					auto const up = std::abs(normal.z) < 0.999 ? glm::dvec3{0.0, 0.0, 1.0} : glm::dvec3{1.0, 0.0, 0.0};
					auto const tangent = glm::normalize(glm::cross(up, normal));
					auto const bitangent = glm::cross(normal, tangent);

					glm::dvec3 total{};
					auto weight = 0.0;
					for (auto const& item : directions) {
						auto const half = tangent * item.half.x + bitangent * item.half.y + normal * item.half.z;
						auto const light = 2.0 * item.cos_theta * half - normal;
						total += sample_pyramid(pyramid, light, item.lod) * item.n_dot_l;
						weight += item.n_dot_l;
					}
					result.at(face, row, column) = weight > 0.0 ? total / weight : glm::dvec3{};
				}
			});
			if (!done) return std::nullopt;
			return result;
		}

		constexpr unsigned harmonics_size = 64;

		std::array<double, sky_map::harmonics> basis(glm::dvec3 const& d) noexcept {
			return {
			    0.282095,
			    0.488603 * d.y,
			    0.488603 * d.z,
			    0.488603 * d.x,
			    1.092548 * d.x * d.y,
			    1.092548 * d.y * d.z,
			    0.315392 * (3.0 * d.z * d.z - 1.0),
			    1.092548 * d.x * d.z,
			    0.546274 * (d.x * d.x - d.y * d.y),
			};
		}

		// the convolution with the cosine, by the band of each coefficient
		constexpr std::array<double, sky_map::harmonics> bands{
		    pi, 2.0 * pi / 3.0, 2.0 * pi / 3.0, 2.0 * pi / 3.0, pi / 4.0, pi / 4.0, pi / 4.0, pi / 4.0, pi / 4.0,
		};

		std::array<glm::dvec3, sky_map::harmonics> irradiance_harmonics(cube const& map) {
			std::array<glm::dvec3, sky_map::harmonics> result{};
			each_texel(map, [&](glm::dvec3 const& direction, double angle, glm::dvec3 const& value) {
				auto const functions = basis(direction);
				for (size_t index = 0; index < result.size(); ++index) {
					result[index] += value * (functions[index] * angle);
				}
			});
			for (size_t index = 0; index < result.size(); ++index) {
				result[index] *= bands[index];
			}
			return result;
		}

		// IEEE 754 half precision, rounded to the nearest, ties to even;
		// for the values from 0 to 60000
		std::uint32_t half_bits(float value) noexcept {
			if (!(value > 0.0f)) return 0;
			auto const bits = std::bit_cast<std::uint32_t>(value);
			auto const exponent = static_cast<int>((bits >> 23) & 0xFF) - 127 + 15;
			auto mantissa = bits & 0x7FFFFFu;
			if (exponent <= 0) {
				if (exponent < -10) return 0;
				mantissa |= 0x800000u;
				auto const shift = static_cast<unsigned>(14 - exponent);
				auto half = mantissa >> shift;
				auto const rest = mantissa & ((1u << shift) - 1);
				auto const halfway = 1u << (shift - 1);
				if (rest > halfway || (rest == halfway && (half & 1u) != 0)) ++half;
				return half;
			}
			auto half = (static_cast<std::uint32_t>(exponent) << 10) | (mantissa >> 13);
			auto const rest = mantissa & 0x1FFFu;
			if (rest > 0x1000u || (rest == 0x1000u && (half & 1u) != 0)) ++half;
			return half;
		}

		// R11G11B10_UFLOAT, red in the low bits, as numpy's float16 packs it
		std::uint32_t packed(glm::dvec3 const& color) noexcept {
			auto const channel = [](double value) {
				return half_bits(static_cast<float>(std::clamp(value, 0.0, 60000.0)));
			};
			auto const red = (channel(color.r) + 0x8u) >> 4;
			auto const green = (channel(color.g) + 0x8u) >> 4;
			auto const blue = (channel(color.b) + 0x10u) >> 5;
			return (red & 0x7FFu) | ((green & 0x7FFu) << 11) | ((blue & 0x3FFu) << 22);
		}

		template <typename Value>
		void write(std::vector<std::byte>& bytes, Value const& value) {
			auto const offset = bytes.size();
			bytes.resize(offset + sizeof(value));
			std::memcpy(bytes.data() + offset, &value, sizeof(value));
		}
	}  // namespace

	std::optional<built_sky> build_sky(sky_source const& source,
	                                   sky_build_options const& options,
	                                   std::stop_token const& token) {
		auto const size = std::bit_floor(std::max(options.size, 1u));
		auto const levels = std::clamp(options.levels, 1u, static_cast<unsigned>(std::bit_width(size)));

		auto map = sample(source, size, token);
		if (!map) return std::nullopt;

		built_sky result{};
		if (options.find_sun) result.sun = cut_out_sun(*map);

		// the average luminance over the sphere becomes 1; over the solid
		// angles of the texels, which come close to 4π, but not quite
		auto total = 0.0;
		auto sphere = 0.0;
		std::vector<std::pair<double, double>> luminances{};
		luminances.reserve(map->texels.size());
		each_texel(*map, [&](glm::dvec3 const&, double angle, glm::dvec3 const& value) {
			auto const luminance = luminance_of(value);
			total += luminance * angle;
			sphere += angle;
			luminances.emplace_back(luminance, angle);
		});
		auto const average = total / sphere;
		auto median = 1.0;
		if (average > 0.0) {
			for (auto& texel : map->texels) {
				texel /= average;
			}
			for (auto& [luminance, angle] : luminances) {
				luminance /= average;
			}
			median = weighted_median(std::move(luminances));
			result.scale = static_cast<float>(average);
		} else {
			std::ranges::fill(map->texels, glm::dvec3{1.0});
		}
		// the background is divided by it
		if (!(median > 0.0)) median = 1.0;
		if (token.stop_requested()) return std::nullopt;

		std::vector<cube> pyramid{};
		pyramid.push_back(std::move(*map));
		while (pyramid.back().size > 1) {
			pyramid.push_back(downsample(pyramid.back()));
		}

		std::vector<cube> filtered{};
		filtered.push_back(pyramid.front());
		for (unsigned level = 1; level < levels; ++level) {
			auto const roughness = static_cast<double>(level) / (levels - 1);
			auto next = prefilter(pyramid, size >> level, roughness, std::max(options.samples, 1u), token);
			if (!next) return std::nullopt;
			filtered.push_back(std::move(*next));
		}

		auto const& small =
		    *std::ranges::find_if(pyramid, [](cube const& item) { return item.size <= harmonics_size; });
		auto const harmonics = irradiance_harmonics(small);

		auto& bytes = result.bytes;
		bytes.reserve(16 + sky_map::harmonics * 16 + filtered.size() * sky_map::faces * size * size * 4);
		// not through insert(): inlined at -O2 and up, its reallocation trips
		// GCC's -Wstringop-overflow
		write(bytes, std::array{'S', 'K', 'Y', '1'});
		write(bytes, static_cast<std::uint32_t>(size));
		write(bytes, static_cast<std::uint32_t>(levels));
		write(bytes, static_cast<float>(median));
		for (auto const& coefficient : harmonics) {
			write(bytes, glm::vec4{glm::vec3{coefficient}, 0.0f});
		}
		for (auto const& level : filtered) {
			for (auto const& texel : level.texels) {
				write(bytes, packed(texel));
			}
		}
		return result;
	}

	glm::vec3 irradiance_at(sky_map const& map, glm::vec3 const& normal) noexcept {
		auto const functions = basis(glm::dvec3{normal});
		glm::dvec3 result{};
		for (size_t index = 0; index < functions.size(); ++index) {
			result += glm::dvec3{map.irradiance[index]} * functions[index];
		}
		return glm::vec3{result};
	}
}  // namespace pyxel
