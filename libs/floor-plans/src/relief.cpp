// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <plans/relief.hpp>
#include <string>
#include <vector>

namespace plans {
	namespace {
		// in [0, 1], the mean of the color channels
		double gray_at(pyxel::gfx::loaded_model::image const& image, unsigned x, unsigned y) {
			auto const* pixel = image.pixels.data() + (static_cast<size_t>(y) * image.width + x) * 4;
			return (pixel[0] + pixel[1] + pixel[2]) / (3.0 * 255.0);
		}

		std::uint8_t encoded(double value) {
			return static_cast<std::uint8_t>(std::lround(std::clamp((value * 0.5 + 0.5) * 255.0, 0.0, 255.0)));
		}
	}  // namespace

	pyxel::gfx::loaded_model::image normals_of(pyxel::gfx::loaded_model::image const& bump_map,
	                                           size_2d const& tile,
	                                           length max_depth) {
		pyxel::gfx::loaded_model::image result{
		    .name = bump_map.name + "#normals",
		    .width = bump_map.width,
		    .height = bump_map.height,
		};
		auto const width = bump_map.width;
		auto const height = bump_map.height;
		if (!width || !height || bump_map.pixels.size() < static_cast<size_t>(width) * height * 4) {
			result.width = result.height = 0;
			return result;
		}

		result.pixels.resize(static_cast<size_t>(width) * height * 4);
		// the depth of a step of the gray, over the size of a pixel
		auto const depth = max_depth.count();
		auto const pixel_width = tile.width.count() / width;
		auto const pixel_height = tile.height.count() / height;

		auto* out = result.pixels.data();
		for (unsigned y = 0; y < height; ++y) {
			auto const up = y ? y - 1 : y;
			auto const down = y + 1 < height ? y + 1 : y;
			for (unsigned x = 0; x < width; ++x) {
				auto const left = x ? x - 1 : x;
				auto const right = x + 1 < width ? x + 1 : x;

				// the heights go up with the gray: black is `depth` below white
				auto const along_x = right == left ? 0.0
				                                   : (gray_at(bump_map, right, y) - gray_at(bump_map, left, y)) *
				                                         depth / ((right - left) * pixel_width);
				auto const along_y = down == up ? 0.0
				                                : (gray_at(bump_map, x, down) - gray_at(bump_map, x, up)) * depth /
				                                      ((down - up) * pixel_height);

				// the rows of the picture go down, the green goes up
				auto const nx = -along_x;
				auto const ny = along_y;
				auto const scale = 1.0 / std::sqrt(nx * nx + ny * ny + 1.0);
				*out++ = encoded(nx * scale);
				*out++ = encoded(ny * scale);
				*out++ = encoded(scale);
				*out++ = 255;
			}
		}
		return result;
	}
}  // namespace plans
