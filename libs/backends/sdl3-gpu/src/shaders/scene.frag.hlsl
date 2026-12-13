// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include "area_light.hlsli"
#include "brdf.hlsli"
#include "scene.hlsli"
#include "sky.hlsli"

// where the texture is read on this fragment
float2 texture_uv(texture_coords coords, fragment_input input) {
	float3 uv = float3(coords.u_row.w < 0.5f ? input.uv0 : input.uv1, 1.0f);
	return float2(dot(coords.u_row.xyz, uv), dot(coords.v_row.xyz, uv));
}

// The normal of the vertices, tilted along the tangent and the bitangent
// of the mesh by `along`, with `up` along the normal itself; the normal of
// the vertices, if the mesh has no tangent to tilt along, as a mesh with
// no texture coordinates.
float3 tilted_normal(fragment_input input, float2 along, float up) {
	float3 normal = normalize(input.normal);
	float3 tangent = input.tangent.xyz - normal * dot(normal, input.tangent.xyz);
	float length2 = dot(tangent, tangent);
	if (length2 < 1e-12f) return normal;
	tangent *= rsqrt(length2);
	float3 bitangent = cross(normal, tangent) * (input.tangent.w < 0.0f ? -1.0f : 1.0f);
	return normalize(along.x * tangent + along.y * bitangent + up * normal);
}

// The normal of the surface: the normal of the vertices, tilted by the
// normal texture in the tangent space of the mesh. The texture is read on
// the coordinates KHR_texture_transform turns and mirrors, so its red and
// green are turned back, onto the tangent and bitangent of the mesh, which
// follow the coordinates as they are.
float3 surface_normal(fragment_input input) {
	float3 tilted = normal_map.Sample(normal_sampler, texture_uv(normal_coords, input)).xyz * 2.0f - 1.0f;
	// the texture goes up the image, where V goes down
	float2 turned = float2(tilted.x, -tilted.y) * normal_scale;
	// the columns of the transform, as unit vectors: U and V of the mesh,
	// as seen on the texture; the scale is left out, so a tiled texture is
	// as steep as one which is not
	float2 u_column = normalize(float2(normal_coords.u_row.x, normal_coords.v_row.x));
	float2 v_column = normalize(float2(normal_coords.u_row.y, normal_coords.v_row.y));
	float2 along = float2(dot(u_column, turned), -dot(v_column, turned));

	return tilted_normal(input, along, tilted.z);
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

// A texel of the tiles at `at`, the coordinates of the base color texture,
// with the share of the pixel the tile covers, the rest being the grout,
// and the normal there, in the tangent space: x along U, y up the image,
// against V, and z along the normal of the vertices.
struct tiled_texel {
	float4 color;
	float on_tile;
	float3 normal;
};

// The sunk grout along one axis of the grid, where it fills [0, width) of
// the period: how far into it the point is, from 0 at the edge of a tile
// to 1 at the bottom, in x, with the normal of its profile, not
// normalized, in yz: y along the axis, z out of the face. Each side of the
// groove curves down from the edge of its tile, which it leaves straight
// down, onto the flat bottom, over `side` across and grout_depth down: a
// quarter of a circle, or of an ellipse, if the grout is too narrow for
// one. Outside of the grout, the point is on the face of a tile.
float3 grout_profile(float local, float width, float side) {
	if (local >= width) return float3(0.0f, 0.0f, 1.0f);
	// from the edge of the nearer tile, which is away from the point along
	// the axis before the middle of the groove, and towards it after
	float from_edge = min(local, width - local);
	float facing = local < width * 0.5f ? 1.0f : -1.0f;
	float x = saturate(from_edge / side);
	float sunk = sqrt(x * (2.0f - x));
	return float3(sunk, facing * (1.0f - x) * grout_depth / side, sunk);
}

// The normal of the grout sunk by grout_depth below the tiles, in the
// tangent space, as a U-shaped groove with a flat bottom; where the gaps
// cross, the side nearer to its bottom wins. The sides fade out once the
// pixel is wider than they are, as both of them meet in it.
float3 grout_normal(float2 local, float2 pixel) {
	float width = grout.w;
	float side = min(width * 0.5f, grout_depth);
	if (side <= 0.0f) return float3(0.0f, 0.0f, 1.0f);
	float3 across = grout_profile(local.x, width, side);
	float3 down = grout_profile(local.y, width, side);
	// V goes down, the bitangent up
	float3 normal = across.x >= down.x ? float3(across.y, 0.0f, across.z) : float3(0.0f, -down.y, down.z);
	float fade = saturate(side / max(pixel.x, pixel.y) - 0.5f);
	return normalize(lerp(float3(0.0f, 0.0f, 1.0f), normalize(normal), fade));
}

// Each period of the grid starts with the grout, before the tile and above
// it; the rows, then the columns, are shifted by the offsets. The picture
// and the normal texture are read with the gradients of `at` itself, which
// do not jump where the grid wraps, so the mipmap does not change at the
// edges of the tiles. The edges are smoothed over the size of the pixel,
// and once a pixel covers more than half of a period, the share of the
// tile fades into its average, as the grid cannot be told apart any more.
tiled_texel tiles_at(float2 at) {
	float2 size = tile.xy;
	float2 period = size + grout.w;
	float2 shifted = at;
	shifted.x -= tile.z * floor(shifted.y / period.y);
	shifted.y -= tile.w * floor(shifted.x / period.x);
	float2 local = shifted - floor(shifted / period) * period;

	float2 on_picture = (local - grout.w) / size;
	float2 dx = ddx(at) / size;
	float2 dy = ddy(at) / size;

	tiled_texel result;
	result.color = base_color_map.SampleGrad(base_color_sampler, on_picture, dx, dy);
	// the relief of the tile, if there is one
	float3 tilted = normal_map.SampleGrad(normal_sampler, on_picture, dx, dy).xyz * 2.0f - 1.0f;
	result.normal = normal_scale > 0.0f ? float3(tilted.xy * normal_scale, tilted.z) : float3(0.0f, 0.0f, 1.0f);
	result.on_tile = 1.0f;
	if (grout.w > 0.0f) {
		float2 pixel = max(fwidth(at), 1e-6f);
		float2 on = saturate((local - grout.w) / pixel + 0.5f) * saturate((period - local) / pixel + 0.5f);
		on = lerp(on, size / period, saturate(pixel / period * 2.0f - 1.0f));
		result.on_tile = on.x * on.y;
		result.normal = lerp(grout_normal(local, pixel), result.normal, result.on_tile);
	}
	return result;
}

// The metallic/roughness material of glTF 2, lit by the sun, by the lights
// of the model (for the area lights, see area_light.hlsli) and by the
// light of the sky around, or an even one with no sky (see sky.hlsli), with
// the light it emits on its own.
float4 main(fragment_input input) : SV_Target0 {
	float3 to_camera = normalize(camera_position - input.world_position);

	float2 base_uv = texture_uv(base_color_coords, input);
	float4 base;
	float3 normal;
	// the grout is a rough dielectric
	float on_tile = 1.0f;
	if (tile.x > 0.0f) {
		tiled_texel texel = tiles_at(base_uv);
		on_tile = texel.on_tile;
		base = base_color * texel.color;
		base.rgb = lerp(grout.rgb, base.rgb, on_tile);
		normal = tilted_normal(input, texel.normal.xy, texel.normal.z);
	} else {
		base = base_color * base_color_map.Sample(base_color_sampler, base_uv);
		normal = surface_normal(input);
	}
	// the mask: an alpha at the cutoff stays, as in glTF 2
	clip(base.a - alpha_cutoff);

	float4 metal_rough =
	    metallic_roughness_map.Sample(metallic_roughness_sampler, texture_uv(metallic_roughness_coords, input));
	float surface_metallic = lerp(0.0f, metallic * metal_rough.b, on_tile);
	float surface_roughness = lerp(1.0f, roughness * metal_rough.g, on_tile);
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
	                   occlusion * sky_light(material, surface_roughness, normal, to_camera, ambient_illuminance / PI) +
	                   emitted * emissive_luminance;

	// The luminance goes to the scene target in linear light, tone mapped
	// later (see tone_map.frag.hlsl), so the transparent pipeline blends
	// the luminance, too. The exposure keeps it near 1, well inside the
	// 65504 of a half float, which a highlight of the sun would overflow;
	// the cap keeps the rest finite. The alpha is what the transparent
	// pipeline blends with (see scene_pass.cpp).
	return float4(min(luminance * exposure, 65000.0f), base.a);
}
