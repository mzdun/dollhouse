// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include "area_light.hlsli"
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

// The normal of the surface: the normal of the vertices, tilted by the
// normal texture in the tangent space of the mesh. The texture is read on
// the coordinates KHR_texture_transform turns and mirrors, so its red and
// green are turned back, onto the tangent and bitangent of the mesh, which
// follow the coordinates as they are.
float3 surface_normal(fragment_input input) {
	float3 normal = normalize(input.normal);
	// no tangent to tilt along: a mesh with no texture coordinates
	float3 tangent = input.tangent.xyz - normal * dot(normal, input.tangent.xyz);
	float length2 = dot(tangent, tangent);
	if (length2 < 1e-12f) return normal;
	tangent *= rsqrt(length2);
	float3 bitangent = cross(normal, tangent) * (input.tangent.w < 0.0f ? -1.0f : 1.0f);

	float3 tilted = normal_map.Sample(normal_sampler, texture_uv(normal_coords, input)).xyz * 2.0f - 1.0f;
	// the texture goes up the image, where V goes down
	float2 turned = float2(tilted.x, -tilted.y) * normal_scale;
	// the columns of the transform, as unit vectors: U and V of the mesh,
	// as seen on the texture; the scale is left out, so a tiled texture is
	// as steep as one which is not
	float2 u_column = normalize(float2(normal_coords.u_row.x, normal_coords.v_row.x));
	float2 v_column = normalize(float2(normal_coords.u_row.y, normal_coords.v_row.y));
	float2 along = float2(dot(u_column, turned), -dot(v_column, turned));

	return normalize(along.x * tangent + along.y * bitangent + tilted.z * normal);
}

// The luminance of the surface lit by the lights of the model, with the
// falloff and the spot cone of KHR_lights_punctual (see gfx::light): the
// intensity over the distance squared, windowed by the range.
float3 model_lights(surface material, float3 normal, float3 to_camera, float3 position) {
	float3 result = float3(0.0f, 0.0f, 0.0f);
	uint count = min(light_count, (uint)MAX_LIGHTS);
	for (uint index = 0; index < count; ++index) {
		punctual_light light = lights[index];
		if (light.directional != 0) {
			result += directional_light(material, normal, -light.direction, to_camera, light.intensity);
			continue;
		}

		float3 to_light = light.position - position;
		// a surface at the light itself would be lit infinitely
		float distance2 = max(dot(to_light, to_light), 1e-8f);
		float3 towards = to_light * rsqrt(distance2);

		float falloff = 1.0f / distance2;
		if (light.range > 0.0f) {
			float ratio2 = distance2 / (light.range * light.range);
			float window = saturate(1.0f - ratio2 * ratio2);
			falloff *= window * window;
		}

		float cone = saturate(dot(light.direction, -towards) * light.cone_scale + light.cone_offset);
		float reaching = falloff * cone * cone;
		if (reaching <= 0.0f) continue;

		result += directional_light(material, normal, towards, to_camera, light.intensity * reaching);
	}
	return result;
}

// The metallic/roughness material of glTF 2, lit by the sun, by the lights
// of the model (for the area lights, see area_light.hlsli) and by the
// ambient light coming evenly from every direction (see brdf.hlsli), with
// the light it emits on its own.
float4 main(fragment_input input) : SV_Target0 {
	float3 normal = surface_normal(input);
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
	                   model_lights(material, normal, to_camera, input.world_position) +
	                   area_lights_luminance(material, normal, to_camera, input.world_position) +
	                   occlusion * ambient_light(material, surface_roughness, normal, to_camera, ambient_illuminance) +
	                   emitted * emissive_luminance;

	float3 color = apply_tone_map(tone_map, luminance * exposure);
	// The alpha is what the transparent pipeline blends with; neither of the
	// pipelines writes it to the swapchain, which stays opaque. The blending
	// happens after the tone map, on the colors of the screen, not on the
	// luminance, until there is a floating-point target to blend into.
	return float4(linear_to_srgb(color), base.a);
}
