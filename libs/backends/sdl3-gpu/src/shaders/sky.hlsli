// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

// The light of the sky around the scene, in place of an ambient light coming
// evenly from every direction: its diffuse part from the spherical
// harmonics of its irradiance, and its specular part from the level of the
// cube map blurred for the roughness of the surface (the "split sum" of
// Karis, "Real Shading in Unreal Engine 4", with the share of
// ambient_specular_share). With no sky, both are 1 everywhere, and this is
// the uniform ambient light.

#ifndef SKY_HLSLI
#define SKY_HLSLI

#include "brdf.hlsli"
#include "scene.hlsli"

// Where the sky, turned by its yaw about +Y, is looked up for a direction
// of the world: the direction turned back (as turned() of
// tools/prepare_sky.py).
float3 sky_direction(float3 d) {
	return float3(d.x * sky_yaw_cos - d.z * sky_yaw_sin, d.y, d.x * sky_yaw_sin + d.z * sky_yaw_cos);
}

// the irradiance of a sky of radiance 1 on average, on a surface facing `n`,
// in the space of the sky
float3 sky_irradiance_at(float3 n) {
	float3 result = sky_irradiance[0].rgb * 0.282095f;
	result += sky_irradiance[1].rgb * (0.488603f * n.y);
	result += sky_irradiance[2].rgb * (0.488603f * n.z);
	result += sky_irradiance[3].rgb * (0.488603f * n.x);
	result += sky_irradiance[4].rgb * (1.092548f * n.x * n.y);
	result += sky_irradiance[5].rgb * (1.092548f * n.y * n.z);
	result += sky_irradiance[6].rgb * (0.315392f * (3.0f * n.z * n.z - 1.0f));
	result += sky_irradiance[7].rgb * (1.092548f * n.x * n.z);
	result += sky_irradiance[8].rgb * (0.546274f * (n.x * n.x - n.y * n.y));
	// nine harmonics ring a little around the bright parts
	return max(result, 0.0f);
}

// The luminance of a surface lit by the sky, seen along `v`; `scale` is the
// ambient illuminance / π, the radiance of a sky of 1. The specular part
// reflects the sky with the share of ambient_specular_share, the diffuse
// part what is left of the light.
float3 sky_light(surface s, float roughness, float3 n, float3 v, float3 scale) {
	float n_dot_v = max(dot(n, v), 1e-4f);
	float3 specular = ambient_specular_share(s.f0, roughness, n_dot_v);
	float3 diffuse = (1.0f - specular) * s.diffuse_color;
	float3 reflected =
	    sky_map.SampleLevel(sky_sampler, sky_direction(reflect(-v, n)), roughness * sky_max_level).rgb;
	return (diffuse * sky_irradiance_at(sky_direction(n)) / PI + specular * reflected) * scale;
}

#endif  // SKY_HLSLI
