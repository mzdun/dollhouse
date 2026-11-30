// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

// The scene target, brought to the screen. The uniform block is mirrored in
// src/tone_map_uniforms.hpp; a change here needs a change there.

#include "tone_map.hlsli"

// as in scene.hlsli: a combined image sampler in SPIR-V, in space2
#ifdef __spirv__
#define COMBINED_IMAGE_SAMPLER [[vk::combinedImageSampler]]
#else
#define COMBINED_IMAGE_SAMPLER
#endif

// The luminance of the scene, after the exposure, in linear light; the alpha
// is how much of the background still shows through.
COMBINED_IMAGE_SAMPLER Texture2D<float4> scene_map : register(t0, space2);
COMBINED_IMAGE_SAMPLER SamplerState scene_sampler : register(s0, space2);

// fragment slot 0, pushed once a frame
cbuffer tone_map_uniforms : register(b0, space3) {
	// linear, on the screen: the clear color of the renderer
	float3 background;
	// the values of pyxel::tone_map
	uint tone_map;
};

float4 main(float4 position : SV_Position) : SV_Target0 {
	float2 size;
	scene_map.GetDimensions(size.x, size.y);
	float4 scene = scene_map.SampleLevel(scene_sampler, position.xy / size, 0.0f);

	// The background is a color of the screen already, so it stays out of
	// the tone map; the scene is drawn over it, as the meshes left it.
	float3 color = apply_tone_map(tone_map, scene.rgb) + scene.a * background;
	// the swapchain stays opaque, as the pipeline writes no alpha
	return float4(linear_to_srgb(saturate(color)), 1.0f);
}
