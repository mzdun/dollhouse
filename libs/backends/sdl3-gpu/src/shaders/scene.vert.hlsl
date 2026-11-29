// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include "scene.hlsli"

fragment_input main(vertex_input input) {
	float4 position = float4(input.position, 1.0f);

	fragment_input output;
	output.position = mul(clip_from_model, position);
	output.normal = mul((float3x3)normal_from_model, input.normal);
	output.world_position = mul(world_from_model, position).xyz;
	output.uv0 = input.uv0;
	output.uv1 = input.uv1;
	// The tangent lies on the surface, and moves with it; a node turning
	// the model inside out turns the bitangent over, too.
	float3x3 model_to_world = (float3x3)world_from_model;
	float mirrored = determinant(model_to_world) < 0.0f ? -1.0f : 1.0f;
	output.tangent = float4(mul(model_to_world, input.tangent.xyz), input.tangent.w * mirrored);
	return output;
}
