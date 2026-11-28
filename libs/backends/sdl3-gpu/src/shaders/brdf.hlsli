// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

// The metallic/roughness BRDF of glTF 2 (appendix B of the specification):
// GGX for the microfacets, the height-correlated Smith visibility and the
// Schlick Fresnel, over a Lambertian diffuse part, which metals do not have.

#ifndef BRDF_HLSLI
#define BRDF_HLSLI

static const float PI = 3.14159265358979f;

// Below this, the highlight of the sun is too small to land on any pixel;
// the roughness of 0 would also divide by zero in D_ggx.
static const float MIN_ROUGHNESS = 0.045f;

// what a surface of the material is made of, as the BRDF uses it
struct surface {
	float3 diffuse_color;  // the base color, without the metallic part
	float3 f0;             // the reflectance looked at straight on
	float alpha;           // the roughness, squared
};

surface surface_of(float3 base_color, float metallic, float roughness) {
	float perceptual = clamp(roughness, MIN_ROUGHNESS, 1.0f);
	metallic = saturate(metallic);

	surface result;
	// glTF 2 sets the reflectance of every dielectric to 4%
	result.f0 = lerp(float3(0.04f, 0.04f, 0.04f), base_color, metallic);
	result.diffuse_color = lerp(base_color, float3(0.0f, 0.0f, 0.0f), metallic);
	result.alpha = perceptual * perceptual;
	return result;
}

float3 F_schlick(float3 f0, float v_dot_h) {
	float m = 1.0f - v_dot_h;
	float m2 = m * m;
	return f0 + (1.0f - f0) * (m2 * m2 * m);
}

// the share of microfacets facing along `h`
float D_ggx(float n_dot_h, float alpha) {
	float alpha2 = alpha * alpha;
	float d = n_dot_h * n_dot_h * (alpha2 - 1.0f) + 1.0f;
	return alpha2 / (PI * d * d);
}

// the height-correlated Smith masking and shadowing, with the 4·N·L·N·V of
// the specular denominator already in it
float V_smith_ggx(float n_dot_l, float n_dot_v, float alpha) {
	float alpha2 = alpha * alpha;
	float ggx_v = n_dot_l * sqrt(n_dot_v * n_dot_v * (1.0f - alpha2) + alpha2);
	float ggx_l = n_dot_v * sqrt(n_dot_l * n_dot_l * (1.0f - alpha2) + alpha2);
	float sum = ggx_v + ggx_l;
	return sum > 0.0f ? 0.5f / sum : 0.0f;
}

// The luminance of a surface lit by a directional light of the given
// illuminance (on a surface facing it), seen along `v`; `n`, `l` and `v`
// are normalized and point away from the surface.
float3 directional_light(surface s, float3 n, float3 l, float3 v, float3 illuminance) {
	float n_dot_l = saturate(dot(n, l));
	if (n_dot_l <= 0.0f) return float3(0.0f, 0.0f, 0.0f);

	// a normal turned slightly away from the camera, which interpolation
	// gives on the silhouette, still has a tiny N·V
	float n_dot_v = max(dot(n, v), 1e-4f);
	float3 h = normalize(l + v);
	float n_dot_h = saturate(dot(n, h));
	float v_dot_h = saturate(dot(v, h));

	float3 fresnel = F_schlick(s.f0, v_dot_h);
	float3 specular = fresnel * (D_ggx(n_dot_h, s.alpha) * V_smith_ggx(n_dot_l, n_dot_v, s.alpha));
	float3 diffuse = (1.0f - fresnel) * s.diffuse_color / PI;
	return (diffuse + specular) * illuminance * n_dot_l;
}

// The share of a uniform surrounding the specular part reflects towards
// `v`, for the F0 of the surface: the scale and the bias of the "split sum"
// (Karis, "Real Shading in Unreal Engine 4"), from the analytic fit of his
// "Physically Based Shading on Mobile", so no lookup texture is needed.
float3 ambient_specular_share(float3 f0, float roughness, float n_dot_v) {
	const float4 c0 = float4(-1.0f, -0.0275f, -0.572f, 0.022f);
	const float4 c1 = float4(1.0f, 0.0425f, 1.04f, -0.04f);
	float4 r = clamp(roughness, MIN_ROUGHNESS, 1.0f) * c0 + c1;
	float a004 = min(r.x * r.x, exp2(-9.28f * n_dot_v)) * r.x + r.y;
	float2 ab = float2(-1.04f, 1.04f) * a004 + r.zw;
	return f0 * ab.x + ab.y;
}

// The luminance of a surface lit evenly from every direction, with the
// illuminance on any of its sides. Until there is a sky box, this stands in
// for the light reflected from around: without it, a metal is black outside
// of the highlight of the sun. The surrounding is as bright as the ambient
// light everywhere, so it reflects in the specular part with the share
// above, and in the diffuse part with what is left of the light.
float3 ambient_light(surface s, float roughness, float3 n, float3 v, float3 illuminance) {
	float n_dot_v = max(dot(n, v), 1e-4f);
	float3 specular = ambient_specular_share(s.f0, roughness, n_dot_v);
	float3 diffuse = (1.0f - specular) * s.diffuse_color;
	// a uniform surrounding has the luminance of illuminance / π
	return (diffuse + specular) * illuminance / PI;
}

#endif  // BRDF_HLSLI
