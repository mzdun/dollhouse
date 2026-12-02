// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gtest/gtest.h>
#include <cstdint>
#include <cstring>
#include <scene_shaders.hpp>
#include <span>
#include <string>
#include <string_view>

namespace pyxel::sdl3::gpu::testing {
	namespace {
		struct named_shader {
			std::string_view name{};
			compiled_shader const* shader{};
		};

		std::string_view as_text(std::span<std::uint8_t const> bytes, size_t length) {
			return {reinterpret_cast<char const*>(bytes.data()), length};
		}

		class embedded_shader : public ::testing::TestWithParam<named_shader> {};

		TEST_P(embedded_shader, is_spirv) {
			auto const bytes = GetParam().shader->spirv;
			ASSERT_GE(bytes.size(), 20u);  // the header is five words
			EXPECT_EQ(bytes.size() % 4, 0u);
			EXPECT_EQ(reinterpret_cast<std::uintptr_t>(bytes.data()) % 4, 0u);

			std::uint32_t magic{};
			std::memcpy(&magic, bytes.data(), sizeof(magic));
			EXPECT_EQ(magic, 0x07230203u);
		}

		TEST_P(embedded_shader, is_dxil) {
			auto const bytes = GetParam().shader->dxil;
			ASSERT_GE(bytes.size(), 32u);
			// a DXBC container, with a DXIL part in it
			EXPECT_EQ(as_text(bytes, 4), "DXBC");
			auto const text = as_text(bytes, bytes.size());
			EXPECT_NE(text.find("DXIL"), std::string_view::npos);
		}

		INSTANTIATE_TEST_SUITE_P(scene,
		                         embedded_shader,
		                         ::testing::Values(named_shader{"fullscreen_vert", &shaders::fullscreen_vert},
		                                           named_shader{"fxaa_frag", &shaders::fxaa_frag},
		                                           named_shader{"scene_vert", &shaders::scene_vert},
		                                           named_shader{"scene_frag", &shaders::scene_frag},
		                                           named_shader{"sky_vert", &shaders::sky_vert},
		                                           named_shader{"sky_frag", &shaders::sky_frag},
		                                           named_shader{"taa_frag", &shaders::taa_frag},
		                                           named_shader{"tone_map_frag", &shaders::tone_map_frag},
		                                           named_shader{"ui_overlay_frag", &shaders::ui_overlay_frag}),
		                         [](auto const& info) { return std::string{info.param.name}; });

		TEST(compiled_shader, spirv_first) {
			auto const code = shaders::scene_vert.code_for(SDL_GPU_SHADERFORMAT_SPIRV | SDL_GPU_SHADERFORMAT_DXIL);
			EXPECT_EQ(code.format, SDL_GPU_SHADERFORMAT_SPIRV);
			EXPECT_EQ(code.bytes.data(), shaders::scene_vert.spirv.data());
			EXPECT_EQ(code.bytes.size(), shaders::scene_vert.spirv.size());
		}

		TEST(compiled_shader, dxil_when_no_spirv) {
			auto const code = shaders::scene_frag.code_for(SDL_GPU_SHADERFORMAT_DXIL | SDL_GPU_SHADERFORMAT_DXBC);
			EXPECT_EQ(code.format, SDL_GPU_SHADERFORMAT_DXIL);
			EXPECT_EQ(code.bytes.data(), shaders::scene_frag.dxil.data());
		}

		TEST(compiled_shader, nothing_for_metal) {
			auto const code = shaders::scene_frag.code_for(SDL_GPU_SHADERFORMAT_MSL | SDL_GPU_SHADERFORMAT_METALLIB);
			EXPECT_EQ(code.format, SDL_GPU_SHADERFORMAT_INVALID);
			EXPECT_TRUE(code.bytes.empty());
		}

		TEST(compiled_shader, nothing_from_an_empty_shader) {
			compiled_shader const empty{};
			EXPECT_EQ(empty.code_for(SDL_GPU_SHADERFORMAT_SPIRV | SDL_GPU_SHADERFORMAT_DXIL).format,
			          SDL_GPU_SHADERFORMAT_INVALID);
		}
	}  // namespace
}  // namespace pyxel::sdl3::gpu::testing
