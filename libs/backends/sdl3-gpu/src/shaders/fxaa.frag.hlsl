// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

// Fast Approximate Anti-Aliasing, after the algorithm of Timothy Lottes
// (NVIDIA, 2009-2011): the display target, brought to the screen with its
// edges smoothed. The image is encoded for the screen already; the luma
// below is taken from the sRGB of it, which is close to how bright the eye
// sees it, and for the HDR outputs, from the luminance under the sRGB curve,
// with the paper white at 1. For each pixel:
//
// 1. The contrast of the luma around the pixel decides, if it is on an edge
//    at all; flat areas and noise too faint to see are copied as they are.
// 2. The second derivatives of the luma across the rows and the columns
//    tell, if the edge runs horizontally or vertically, and the steeper of
//    the two neighbors across it, which side of the pixel the edge is on.
// 3. From halfway towards that neighbor, the shader walks along the edge
//    both ways, until the average luma there no longer looks like the edge.
//    The nearer end tells how far along the staircase step the pixel is,
//    and so how much it is covered by the other side.
// 4. The pixel is sampled again, moved across the edge by that coverage,
//    with the bilinear filter doing the blending. Pixels thinner than the
//    edge search can see (a lone dot, a one pixel line) are blended by the
//    contrast with their neighbors instead.
//
// The thresholds are the ones of the "quality" preset of FXAA 3.11, with an
// edge search of up to 12 steps. The uniform block is mirrored in
// src/output_uniforms.hpp; a change here needs a change there.

#include "output.hlsli"

// as in scene.hlsli: a combined image sampler in SPIR-V, in space2
#ifdef __spirv__
#define COMBINED_IMAGE_SAMPLER [[vk::combinedImageSampler]]
#else
#define COMBINED_IMAGE_SAMPLER
#endif

// fragment slot 0, pushed once a frame
cbuffer output_uniforms : register(b0, space3) {
	// the values of pyxel::app::output_mode
	uint output_mode;
	// in nits
	float paper_white;
};

// the finished image, encoded for the screen; sampled with a bilinear filter, clamped to
// the edges of the screen
COMBINED_IMAGE_SAMPLER Texture2D<float4> display_map : register(t0, space2);
COMBINED_IMAGE_SAMPLER SamplerState display_sampler : register(s0, space2);

// the contrast under which nothing is done: a share of the brightest luma
// around the pixel...
static const float EDGE_THRESHOLD = 0.125f;
// ...but no less than this, so the darks are left alone
static const float EDGE_THRESHOLD_MIN = 0.0312f;
// how much the pixels thinner than an edge are blended; 0 keeps them sharp,
// 1 softens them the most
static const float SUBPIXEL_QUALITY = 0.75f;

// the steps of the edge search, in pixels; longer ones further away, where
// the precision matters less
static const uint SEARCH_STEPS = 12;
static const float STEP_LENGTHS[SEARCH_STEPS] = {
    1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.5f, 2.0f, 2.0f, 2.0f, 2.0f, 4.0f, 8.0f,
};

float luma(float3 color) {
	if (output_mode == OUTPUT_SDR) return dot(color, float3(0.299f, 0.587f, 0.114f));
	float3 relative = decode_output(color, output_mode, paper_white);
	return linear_to_srgb(max(dot(relative, float3(0.2126f, 0.7152f, 0.0722f)), 0.0f));
}

float3 sample_color(float2 uv) { return display_map.SampleLevel(display_sampler, uv, 0.0f).rgb; }

float sample_luma(float2 uv) { return luma(sample_color(uv)); }

float4 main(float4 position : SV_Position) : SV_Target0 {
	float2 size;
	display_map.GetDimensions(size.x, size.y);
	float2 texel = 1.0f / size;
	float2 uv = position.xy * texel;

	// 1. the contrast around the pixel; N is up, at a lower v
	float3 center_color = sample_color(uv);
	float center = luma(center_color);
	float north = sample_luma(uv + float2(0.0f, -texel.y));
	float south = sample_luma(uv + float2(0.0f, texel.y));
	float west = sample_luma(uv + float2(-texel.x, 0.0f));
	float east = sample_luma(uv + float2(texel.x, 0.0f));

	float lowest = min(center, min(min(north, south), min(west, east)));
	float highest = max(center, max(max(north, south), max(west, east)));
	float range = highest - lowest;
	if (range < max(EDGE_THRESHOLD_MIN, highest * EDGE_THRESHOLD)) return float4(center_color, 1.0f);

	float north_west = sample_luma(uv + float2(-texel.x, -texel.y));
	float north_east = sample_luma(uv + float2(texel.x, -texel.y));
	float south_west = sample_luma(uv + float2(-texel.x, texel.y));
	float south_east = sample_luma(uv + float2(texel.x, texel.y));

	// 2. a horizontal edge changes the luma along the columns, a vertical
	// one along the rows; the middle column and row count twice
	float horizontal = abs(north_west + south_west - 2.0f * west) + 2.0f * abs(north + south - 2.0f * center) +
	                   abs(north_east + south_east - 2.0f * east);
	float vertical = abs(north_west + north_east - 2.0f * north) + 2.0f * abs(west + east - 2.0f * center) +
	                 abs(south_west + south_east - 2.0f * south);
	bool is_horizontal = horizontal >= vertical;

	// the neighbors across the edge, and the pixel's step towards them
	float before = is_horizontal ? north : west;
	float after = is_horizontal ? south : east;
	float step_across = is_horizontal ? texel.y : texel.x;
	float gradient_before = before - center;
	float gradient_after = after - center;
	bool before_is_steeper = abs(gradient_before) >= abs(gradient_after);
	// the change of the luma, which still counts as the same edge
	float gradient = 0.25f * max(abs(gradient_before), abs(gradient_after));
	float edge_luma;
	if (before_is_steeper) {
		step_across = -step_across;
		edge_luma = 0.5f * (before + center);
	} else {
		edge_luma = 0.5f * (after + center);
	}

	// 3. halfway towards the other side, so the bilinear filter gives the
	// average of the two pixels across the edge
	float2 on_edge = uv;
	if (is_horizontal)
		on_edge.y += 0.5f * step_across;
	else
		on_edge.x += 0.5f * step_across;
	float2 along = is_horizontal ? float2(texel.x, 0.0f) : float2(0.0f, texel.y);

	float2 uv_negative = on_edge;
	float2 uv_positive = on_edge;
	float end_negative = 0.0f;
	float end_positive = 0.0f;
	bool done_negative = false;
	bool done_positive = false;
	for (uint index = 0; index < SEARCH_STEPS; ++index) {
		if (!done_negative) {
			uv_negative -= along * STEP_LENGTHS[index];
			end_negative = sample_luma(uv_negative) - edge_luma;
			done_negative = abs(end_negative) >= gradient;
		}
		if (!done_positive) {
			uv_positive += along * STEP_LENGTHS[index];
			end_positive = sample_luma(uv_positive) - edge_luma;
			done_positive = abs(end_positive) >= gradient;
		}
		if (done_negative && done_positive) break;
	}

	float distance_negative = is_horizontal ? uv.x - uv_negative.x : uv.y - uv_negative.y;
	float distance_positive = is_horizontal ? uv_positive.x - uv.x : uv_positive.y - uv.y;
	bool negative_is_nearer = distance_negative < distance_positive;
	float nearest = min(distance_negative, distance_positive);
	float edge_length = distance_negative + distance_positive;

	// Half a pixel at the end of the step, nothing in its middle. Only when
	// the luma at the nearer end moves away from this pixel's side of the
	// edge, is it the end of this step; otherwise the step goes on, and the
	// pixel stays as it is.
	float edge_offset = 0.5f - nearest / edge_length;
	bool center_is_darker = center < edge_luma;
	bool ends_here = ((negative_is_nearer ? end_negative : end_positive) < 0.0f) != center_is_darker;
	edge_offset = ends_here ? edge_offset : 0.0f;

	// 4. the pixels thinner than the edge: by the contrast to the average of
	// the neighbors, the diagonal ones counting half
	float average = (2.0f * (north + south + west + east) + north_west + north_east + south_west + south_east) / 12.0f;
	float subpixel = saturate(abs(average - center) / range);
	subpixel = smoothstep(0.0f, 1.0f, subpixel);
	float subpixel_offset = subpixel * subpixel * SUBPIXEL_QUALITY;

	float offset = max(edge_offset, subpixel_offset);
	float2 final_uv = uv;
	if (is_horizontal)
		final_uv.y += offset * step_across;
	else
		final_uv.x += offset * step_across;

	// the swapchain stays opaque, as the pipeline writes no alpha
	return float4(sample_color(final_uv), 1.0f);
}
