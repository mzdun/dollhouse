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

// The metallic/roughness material of glTF 2, lit by the sun and by the
// ambient light coming evenly from every direction (see brdf.hlsli).
float4 main(fragment_input input) : SV_Target0 {
	float3 normal = normalize(input.normal);
	float3 to_camera = normalize(camera_position - input.world_position);
	surface material = surface_of(base_color.rgb, metallic, roughness);

	float3 luminance = directional_light(material, normal, towards_sun, to_camera, sun_illuminance) +
	                   ambient_light(material, roughness, normal, to_camera, ambient_illuminance);

	float3 color = apply_tone_map(tone_map, luminance * exposure);
	// The alpha is what the transparent pipeline blends with; neither of the
	// pipelines writes it to the swapchain, which stays opaque. The blending
	// happens after the tone map, on the colors of the screen, not on the
	// luminance, until there is a floating-point target to blend into.
	return float4(linear_to_srgb(color), base_color.a);
}
