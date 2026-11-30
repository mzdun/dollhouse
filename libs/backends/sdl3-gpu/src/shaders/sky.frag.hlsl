// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

// The sky behind the scene, drawn into the scene target before the meshes.
// The uniform block is mirrored by scene::background_uniforms in
// src/scene_uniforms.hpp; a change here needs a change there.

// as in scene.hlsli: a combined image sampler in SPIR-V, in space2
#ifdef __spirv__
#define COMBINED_IMAGE_SAMPLER [[vk::combinedImageSampler]]
#else
#define COMBINED_IMAGE_SAMPLER
#endif

// the sky_map of scene.hlsli
COMBINED_IMAGE_SAMPLER TextureCube<float4> sky_map : register(t0, space2);
COMBINED_IMAGE_SAMPLER SamplerState sky_sampler : register(s0, space2);

// fragment slot 0, pushed once a frame
cbuffer background_uniforms : register(b0, space3) {
	// the inverse of the camera's projection times its view
	float4x4 world_from_clip;
	// where the camera is, in the world
	float3 eye;
	// the cosine and the sine of the turn of the sky (see
	// pyxel::lighting::sky_yaw)
	float yaw_cos;
	// the radiance shown for a sky of 1, times the exposure
	float3 scale;
	float yaw_sin;
};

struct sky_input {
	float4 position : SV_Position;
	float2 clip : TEXCOORD0;
};

float4 main(sky_input input) : SV_Target0 {
	// the point on the near plane, which is never at infinity
	float4 near = mul(world_from_clip, float4(input.clip, 0.0f, 1.0f));
	float3 seen = near.xyz / near.w - eye;
	// turned back by the yaw of the sky, as sky_direction() of sky.hlsli
	float3 along = float3(seen.x * yaw_cos - seen.z * yaw_sin, seen.y, seen.x * yaw_sin + seen.z * yaw_cos);
	// Magnified, as it mostly is, the sky shows its sharpest level, the
	// reflection off a mirror; the blurred ones only when it is shrunk.
	float3 radiance = sky_map.Sample(sky_sampler, along).rgb * scale;
	// the alpha of 0: no part of the clear color shows through the sky
	return float4(min(radiance, 65000.0f), 0.0f);
}
