// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include "brdf.hlsli"
#include "scene.hlsli"
#include "tone_map.hlsli"

// The sRGB transfer function; the swapchain is in the SDR composition, with
// a UNORM format, which does not encode the color on its own.
float3 linear_to_srgb(float3 color) {
	float3 low = color * 12.92f;
	float3 high = 1.055f * pow(color, 1.0f / 2.4f) - 0.055f;
	return select(color <= 0.0031308f, low, high);
}

// where the texture is read on this fragment
float2 texture_uv(texture_coords coords, fragment_input input) {
	float3 uv = float3(coords.u_row.w < 0.5f ? input.uv0 : input.uv1, 1.0f);
	return float2(dot(coords.u_row.xyz, uv), dot(coords.v_row.xyz, uv));
}

// The metallic/roughness material of glTF 2, lit by the sun and by the
// ambient light coming evenly from every direction (see brdf.hlsli), with
// the light it emits on its own.
float4 main(fragment_input input) : SV_Target0 {
	float3 normal = normalize(input.normal);
	float3 to_camera = normalize(camera_position - input.world_position);

	float4 base = base_color * base_color_map.Sample(base_color_sampler, texture_uv(base_color_coords, input));
	// the mask: an alpha at the cutoff stays, as in glTF 2
	clip(base.a - alpha_cutoff);

	float4 metal_rough =
	    metallic_roughness_map.Sample(metallic_roughness_sampler, texture_uv(metallic_roughness_coords, input));
	float surface_metallic = metallic * metal_rough.b;
	float surface_roughness = roughness * metal_rough.g;
	surface material = surface_of(base.rgb, surface_metallic, surface_roughness);

	// the occlusion darkens the ambient light only, as in glTF 2: the sun
	// is one direction, which the occlusion map knows nothing about
	float occluded = occlusion_map.Sample(occlusion_sampler, texture_uv(occlusion_coords, input)).r;
	float occlusion = 1.0f + occlusion_strength * (occluded - 1.0f);

	// the light of the surface itself, which nothing occludes
	float3 emitted = emissive.rgb * emissive_map.Sample(emissive_sampler, texture_uv(emissive_coords, input)).rgb;

	float3 luminance = directional_light(material, normal, towards_sun, to_camera, sun_illuminance) +
	                   occlusion * ambient_light(material, surface_roughness, normal, to_camera, ambient_illuminance) +
	                   emitted * emissive_luminance;

	float3 color = apply_tone_map(tone_map, luminance * exposure);
	// The alpha is what the transparent pipeline blends with; neither of the
	// pipelines writes it to the swapchain, which stays opaque. The blending
	// happens after the tone map, on the colors of the screen, not on the
	// luminance, until there is a floating-point target to blend into.
	return float4(linear_to_srgb(color), base.a);
}
