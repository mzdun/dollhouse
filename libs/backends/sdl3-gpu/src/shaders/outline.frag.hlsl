// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

// The outline of the highlighted meshes, blended over the screen: a band
// `width` pixels wide around the pixels of the mask, outside of them, with
// its outer edge smoothed over one pixel. The color is in sRGB, as the UI
// gives it; it is decoded, and encoded for the screen, as in
// ui_overlay.frag.hlsl, premultiplied by its coverage, for the pipeline to
// blend with ONE, ONE_MINUS_SRC_ALPHA. The uniform block is mirrored in
// src/highlight_uniforms.hpp; a change here needs a change there.

#include "output.hlsli"

// as in scene.hlsli: a combined image sampler in SPIR-V, in space2
#ifdef __spirv__
#define COMBINED_IMAGE_SAMPLER [[vk::combinedImageSampler]]
#else
#define COMBINED_IMAGE_SAMPLER
#endif

// the mask, the size of the screen, read one to one
COMBINED_IMAGE_SAMPLER Texture2D<float4> mask_map : register(t0, space2);
COMBINED_IMAGE_SAMPLER SamplerState mask_sampler : register(s0, space2);

// fragment slot 0, pushed once a frame
cbuffer outline_uniforms : register(b0, space3) {
	// sRGB, with straight alpha
	float4 color;
	// the values of pyxel::app::output_mode
	uint output_mode;
	// in nits; the white of the UI
	float paper_white;
	// in pixels
	float width;
	float padding;
};

// the farthest the band reaches, whatever the width asks for
static const int MAX_REACH = 8;

bool masked(float2 pixel, float2 size) { return mask_map.SampleLevel(mask_sampler, pixel / size, 0.0f).r > 0.5f; }

float4 main(float4 position : SV_Position) : SV_Target0 {
	float2 size;
	mask_map.GetDimensions(size.x, size.y);
	// inside the meshes, the scene shows as it is
	if (masked(position.xy, size)) return float4(0.0f, 0.0f, 0.0f, 0.0f);

	int reach = min((int)ceil(width), MAX_REACH);
	float nearest = (float)MAX_REACH * 2.0f;
	[loop] for (int y = -reach; y <= reach; ++y) {
		[loop] for (int x = -reach; x <= reach; ++x) {
			float distance = length(float2(x, y));
			if (distance < nearest && masked(position.xy + float2(x, y), size)) nearest = distance;
		}
	}

	float coverage = saturate(width + 0.5f - nearest) * color.a;
	if (coverage <= 0.0f) return float4(0.0f, 0.0f, 0.0f, 0.0f);

	float3 straight = srgb_to_linear(saturate(color.rgb));
	return float4(encode_output(straight, output_mode, paper_white) * coverage, coverage);
}
