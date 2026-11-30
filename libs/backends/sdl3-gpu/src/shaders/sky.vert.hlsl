// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

// The sky behind the scene: one triangle covering the whole screen, as in
// fullscreen.vert.hlsl, with its position in the clip space handed on, for
// sky.frag.hlsl to look along.

struct sky_input {
	float4 position : SV_Position;
	float2 clip : TEXCOORD0;
};

sky_input main(uint vertex : SV_VertexID) {
	float2 corner = float2((vertex << 1) & 2, vertex & 2);
	sky_input output;
	output.clip = corner * 2.0f - 1.0f;
	output.position = float4(output.clip, 0.0f, 1.0f);
	return output;
}
