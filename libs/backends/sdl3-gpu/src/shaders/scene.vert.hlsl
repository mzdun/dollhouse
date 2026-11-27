// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include "scene.hlsli"

fragment_input main(vertex_input input) {
	fragment_input output;
	output.position = mul(clip_from_model, float4(input.position, 1.0f));
	output.normal = mul((float3x3)normal_from_model, input.normal);
	return output;
}
