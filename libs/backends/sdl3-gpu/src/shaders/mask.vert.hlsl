// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

// The highlighted meshes, as a silhouette: the position of the vertices of
// the scene (TEXCOORD0, as in scene.hlsli), and nothing else. The uniform
// block is mirrored in src/highlight_uniforms.hpp; a change here needs a
// change there.

// vertex slot 0, pushed for every draw
cbuffer mask_uniforms : register(b0, space1) {
	// the camera's view-projection, with no jitter, times the matrix of the
	// node
	float4x4 clip_from_model;
};

float4 main(float3 position : TEXCOORD0) : SV_Position { return mul(clip_from_model, float4(position, 1.0f)); }
