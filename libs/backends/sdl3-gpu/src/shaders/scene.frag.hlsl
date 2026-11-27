// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include "scene.hlsli"

// The sRGB transfer function; the swapchain is in the SDR composition, with
// a UNORM format, which does not encode the color on its own.
float3 linear_to_srgb(float3 color) {
	float3 low = color * 12.92f;
	float3 high = 1.055f * pow(color, 1.0f / 2.4f) - 0.055f;
	return select(color <= 0.0031308f, low, high);
}

// A Lambertian surface: the luminance is albedo / pi times the illuminance
// reaching the surface, the sun's falling with the cosine of its angle.
float4 main(fragment_input input) : SV_Target0 {
	float3 normal = normalize(input.normal);
	float facing = saturate(dot(normal, towards_sun));
	float3 illuminance = ambient_illuminance + sun_illuminance * facing;
	float3 luminance = base_color.rgb / PI * illuminance;

	// no tone mapping yet: whatever is over 1 is clipped
	float3 color = saturate(luminance * exposure);
	// the alpha is what the transparent pipeline blends with; neither of the
	// pipelines writes it to the swapchain, which stays opaque
	return float4(linear_to_srgb(color), base_color.a);
}
