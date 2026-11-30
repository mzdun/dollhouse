// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

// The UI layer of the renderer, blended over an HDR screen. ImGui draws it
// as it would draw an SDR screen, in sRGB, over a layer cleared to nothing,
// so the colors come premultiplied by the alpha the widgets cover the pixel
// with. Here, they are decoded, brought to the paper white and the encoding
// of the screen, and premultiplied again, for the pipeline to blend with
// ONE, ONE_MINUS_SRC_ALPHA. The uniform block is mirrored in
// src/output_uniforms.hpp; a change here needs a change there.

#include "output.hlsli"

// as in scene.hlsli: a combined image sampler in SPIR-V, in space2
#ifdef __spirv__
#define COMBINED_IMAGE_SAMPLER [[vk::combinedImageSampler]]
#else
#define COMBINED_IMAGE_SAMPLER
#endif

// the UI layer, read one to one
COMBINED_IMAGE_SAMPLER Texture2D<float4> ui_map : register(t0, space2);
COMBINED_IMAGE_SAMPLER SamplerState ui_sampler : register(s0, space2);

// fragment slot 0, pushed once a frame
cbuffer output_uniforms : register(b0, space3) {
	// the values of pyxel::app::output_mode
	uint output_mode;
	// in nits; the white of the UI
	float paper_white;
};

float4 main(float4 position : SV_Position) : SV_Target0 {
	float2 size;
	ui_map.GetDimensions(size.x, size.y);
	float4 ui = ui_map.SampleLevel(ui_sampler, position.xy / size, 0.0f);
	// nothing over the scene: blending a zero leaves it as it is
	if (ui.a <= 0.0f) return float4(0.0f, 0.0f, 0.0f, 0.0f);

	float3 straight = srgb_to_linear(saturate(ui.rgb / ui.a));
	return float4(encode_output(straight, output_mode, paper_white) * ui.a, ui.a);
}
