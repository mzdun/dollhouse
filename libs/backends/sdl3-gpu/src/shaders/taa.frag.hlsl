// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

// Temporal Anti-Aliasing: the scene target of this frame, drawn with the
// projection moved by a fraction of a pixel (a new one each frame), blended
// into the history, the result of the frames before. Over a few frames, each
// pixel sees the scene through several points of its area, and their
// average is what a pixel should show. The uniform block is mirrored in
// src/temporal_uniforms.hpp; a change here needs a change there.
//
// 1. The depth tells where the surface under the pixel is in the world; the
//    camera of the last frame tells where it was on the screen then, and so
//    where to read the history from. The nearest depth around the pixel is
//    used, so the edges of the meshes move with the meshes, not with the
//    background behind them. Only the camera moves the history: a mesh
//    moving on its own leaves a short trail, which the step 2 cuts down.
// 2. The history may show what is no longer there (a surface uncovered by
//    the camera moving, a light changing). The colors around the pixel in
//    this frame mark a box of what can be there; the history is pulled into
//    that box, along the line to its middle.
// 3. A tenth of this frame goes into the history; with no history at all (the
//    first frame, a new size, a new model), this frame alone.
//
// The colors are compared and blended after the luma is compressed to
// c / (1 + luma), so a few very bright pixels do not outweigh everything
// else, and expanded back after.

// as in scene.hlsli: a combined image sampler in SPIR-V, in space2
#ifdef __spirv__
#define COMBINED_IMAGE_SAMPLER [[vk::combinedImageSampler]]
#else
#define COMBINED_IMAGE_SAMPLER
#endif

// the scene target of this frame, as tone_map.frag.hlsl reads it; texel by
// texel
COMBINED_IMAGE_SAMPLER Texture2D<float4> scene_map : register(t0, space2);
COMBINED_IMAGE_SAMPLER SamplerState scene_sampler : register(s0, space2);
// its depth buffer; texel by texel
COMBINED_IMAGE_SAMPLER Texture2D<float> depth_map : register(t1, space2);
COMBINED_IMAGE_SAMPLER SamplerState depth_sampler : register(s1, space2);
// the result of the last frame, in the format of the scene target; read
// between the texels, as the camera moves
COMBINED_IMAGE_SAMPLER Texture2D<float4> history_map : register(t2, space2);
COMBINED_IMAGE_SAMPLER SamplerState history_sampler : register(s2, space2);

// fragment slot 0, pushed once a frame
cbuffer temporal_uniforms : register(b0, space3) {
	// from the clip space of this frame, as jittered, into the clip space of
	// the last one, without its jitter
	float4x4 previous_from_current;
	// the jitter of this frame, in the normalized device coordinates
	float2 jitter;
	// the share of this frame in the result
	float current_weight;
	// non-zero: no history to blend with
	uint reset;
};

float luma(float3 color) { return dot(color, float3(0.2126f, 0.7152f, 0.0722f)); }

float4 compress(float4 color) { return float4(color.rgb / (1.0f + luma(color.rgb)), color.a); }

float4 expand(float4 color) { return float4(color.rgb / max(1.0f - luma(color.rgb), 1.0e-4f), color.a); }

// the history pulled towards the middle of the box, until it is inside
float4 clip_to_box(float4 history, float4 low, float4 high) {
	float4 middle = 0.5f * (high + low);
	float4 extent = 0.5f * (high - low) + 1.0e-5f;
	float4 offset = history - middle;
	float4 scaled = abs(offset / extent);
	float furthest = max(max(scaled.r, scaled.g), max(scaled.b, scaled.a));
	return furthest > 1.0f ? middle + offset / furthest : history;
}

float4 main(float4 position : SV_Position) : SV_Target0 {
	float2 size;
	scene_map.GetDimensions(size.x, size.y);
	float2 texel = 1.0f / size;
	float2 uv = position.xy * texel;

	float4 current = compress(scene_map.SampleLevel(scene_sampler, uv, 0.0f));
	if (reset != 0) return expand(current);

	// 2. the box of the colors around the pixel, by their mean and their
	// spread, which follows the edges more tightly than the plain minimum and
	// maximum; 1. and the nearest depth among them
	float4 sum = 0.0f;
	float4 sum_squared = 0.0f;
	float nearest_depth = 1.0f;
	float2 nearest_uv = uv;
	for (int y = -1; y <= 1; ++y) {
		for (int x = -1; x <= 1; ++x) {
			float2 at = uv + float2(x, y) * texel;
			float4 color = (x == 0 && y == 0) ? current : compress(scene_map.SampleLevel(scene_sampler, at, 0.0f));
			sum += color;
			sum_squared += color * color;
			float depth = depth_map.SampleLevel(depth_sampler, at, 0.0f);
			if (depth < nearest_depth) {
				nearest_depth = depth;
				nearest_uv = at;
			}
		}
	}
	float4 mean = sum / 9.0f;
	float4 spread = sqrt(abs(sum_squared / 9.0f - mean * mean));

	// 1. +Y is up in the clip space, down in the texture
	float2 ndc = float2(nearest_uv.x * 2.0f - 1.0f, 1.0f - nearest_uv.y * 2.0f);
	float4 before = mul(previous_from_current, float4(ndc, nearest_depth, 1.0f));
	float2 motion = (ndc - jitter) - before.xy / before.w;
	float2 history_uv = uv - motion * float2(0.5f, -0.5f);
	if (any(history_uv < 0.0f) || any(history_uv > 1.0f)) return expand(current);

	float4 history = compress(history_map.SampleLevel(history_sampler, history_uv, 0.0f));
	history = clip_to_box(history, mean - spread, mean + spread);

	// 3.
	return expand(lerp(history, current, current_weight));
}
