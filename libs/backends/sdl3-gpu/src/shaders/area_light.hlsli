// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

// The light of an area light, glowing evenly over a rectangle or an
// ellipse: the illuminance is the integral of the cosine over the solid
// angle the light covers, seen from the surface, which for a polygon has
// a closed form, a sum over its edges (Lambert's form factor). The polygon
// is clipped to the half-space above the surface first, as the part below
// would take light away. An ellipse is a polygon of AREA_SIDES sides, with
// the same area.
//
// The highlights integrate the GGX lobe over the polygon the same way: a
// linear transformation turns the lobe into a cosine, so the polygon,
// transformed with its inverse, is integrated as above (the linearly
// transformed cosines of Heitz, Dupuy, Hill and Neubelt, "Real-Time
// Polygonal-Light Shading with Linearly Transformed Cosines", SIGGRAPH
// 2016, with their tables, see src/ltc_tables.cpp).

#ifndef AREA_LIGHT_HLSLI
#define AREA_LIGHT_HLSLI

#include "brdf.hlsli"
#include "scene.hlsli"

// the sides of the polygon standing in for an ellipse
#define AREA_SIDES 16

// The share of the edge from `a` to `b` (both of unit length) in the
// integral of the cosine around z over a polygon, divided by π: the arc
// between them, weighted by the z of the normal of its plane. θ / sin θ is
// the rational fit of the ltc_code shaders (IntegrateEdgeVec), which also
// divides by 2π; past a right angle, it goes through π - θ.
float edge_integral(float3 a, float3 b) {
	float x = dot(a, b);
	float y = abs(x);
	float fitted = (0.8543985f + (0.4965155f + 0.0145206f * y) * y) / (3.4175940f + (4.1616724f + y) * y);
	float theta_over_sine = x > 0.0f ? fitted : 0.5f * rsqrt(max(1.0f - x * x, 1e-7f)) - fitted;
	return cross(a, b).z * theta_over_sine;
}

// The integral over a convex polygon, clipped to the half-space above the
// horizon (z > 0), added up edge by edge: the parts of the edges above the
// horizon, then the arc of the horizon from where the polygon goes below
// it to where it comes back. Nothing is kept in an array, so the corners
// stay in registers.
struct horizon_clip {
	float sum;
	float3 exit;
	float3 entry;
	bool clipped;
};

horizon_clip start_clip() {
	horizon_clip clip;
	clip.sum = 0.0f;
	clip.exit = float3(0.0f, 0.0f, 0.0f);
	clip.entry = float3(0.0f, 0.0f, 0.0f);
	clip.clipped = false;
	return clip;
}

// `a` and `b` of unit length
void add_edge(inout horizon_clip clip, float3 a, float3 b) {
	bool above_a = a.z > 0.0f;
	bool above_b = b.z > 0.0f;
	if (above_a && above_b) {
		clip.sum += edge_integral(a, b);
	} else if (above_a) {
		float3 cut = normalize(a.z * b - b.z * a);
		clip.sum += edge_integral(a, cut);
		clip.exit = cut;
		clip.clipped = true;
	} else if (above_b) {
		float3 cut = normalize(b.z * a - a.z * b);
		clip.sum += edge_integral(cut, b);
		clip.entry = cut;
	}
}

// The integral of the cosine around z over the clipped polygon, divided
// by π: 1 for a polygon covering the whole sky.
float finish_clip(horizon_clip clip) {
	float sum = clip.sum;
	// The arc of the horizon lies in its plane, so its share is the angle
	// alone, exact up to π. The fit would lose it, as a light seen from
	// near its own plane covers almost half of the horizon.
	if (clip.clipped)
		sum += atan2(cross(clip.exit, clip.entry).z, dot(clip.exit, clip.entry)) / (2.0f * PI);
	// the corners go either way around, so the sign tells nothing; above
	// the horizon, the integral is never negative
	return abs(sum);
}

// The integral of the cosine around z over the light, `center` relative
// to the point lit, transformed by `m` (to the tangent frame for the
// diffuse light, to the space of the lobe for the highlights).
float light_integral(area_light light, float3x3 m, float3 center) {
	float3 c = mul(m, center);
	float3 u = mul(m, light.half_width);
	float3 v = mul(m, light.half_height);
	horizon_clip clip = start_clip();

	if (light.ellipse == 0) {
		float3 l0 = normalize(c - u - v);
		float3 l1 = normalize(c + u - v);
		float3 l2 = normalize(c + u + v);
		float3 l3 = normalize(c - u + v);
		add_edge(clip, l0, l1);
		add_edge(clip, l1, l2);
		add_edge(clip, l2, l3);
		add_edge(clip, l3, l0);
		return finish_clip(clip);
	}

	// a polygon in an ellipse is smaller than the ellipse; it is
	// stretched to the same area, so the same radiance gives the same
	// light
	const float step = 2.0f * PI / AREA_SIDES;
	const float stretch = sqrt(step / sin(step));
	u *= stretch;
	v *= stretch;
	float3 first = normalize(c + u);
	float3 previous = first;
	[unroll] for (uint index = 1; index < AREA_SIDES; ++index) {
		float angle = step * index;
		float3 corner = normalize(c + cos(angle) * u + sin(angle) * v);
		add_edge(clip, previous, corner);
		previous = corner;
	}
	add_edge(clip, previous, first);
	return finish_clip(clip);
}

// The point of the light nearest to `position`. For an ellipse, it is found
// on the line from its middle, which is exact for disks only (as in
// gfx::light::illuminance_at).
float3 nearest_on(area_light light, float3 position) {
	float3 offset = position - light.center;
	float width2 = dot(light.half_width, light.half_width);
	float height2 = dot(light.half_height, light.half_height);
	float2 along = float2(width2 > 0.0f ? dot(offset, light.half_width) / width2 : 0.0f,
	                      height2 > 0.0f ? dot(offset, light.half_height) / height2 : 0.0f);
	if (light.ellipse != 0) {
		float radius = length(along);
		if (radius > 1.0f) along /= radius;
	} else {
		along = clamp(along, -1.0f, 1.0f);
	}
	return light.center + along.x * light.half_width + along.y * light.half_height;
}

// How much of the light reaches `position`, from 0 to 1: nothing behind
// the light, and nothing outside of its spread and range.
float area_reaching(area_light light, float3 position) {
	// the light glows to its front only
	if (dot(position - light.center, light.direction) <= 0.0f) return 0.0f;

	// The spread and the range are measured from the nearest point of the
	// light, not from its middle: the end of a long strip still shines
	// straight down.
	float3 from_nearest = position - nearest_on(light, position);
	float distance2 = dot(from_nearest, from_nearest);
	float reaching = 1.0f;
	if (light.cos_half_spread > 0.0f) {
		float cosine = distance2 > 0.0f ? dot(from_nearest, light.direction) * rsqrt(distance2) : 1.0f;
		// a soft edge of about a degree, so the cut does not flicker
		reaching = smoothstep(light.cos_half_spread - 0.01f, light.cos_half_spread + 0.01f, cosine);
	}
	if (light.range > 0.0f) {
		float ratio2 = distance2 / (light.range * light.range);
		float window = saturate(1.0f - ratio2 * ratio2);
		reaching *= window * window;
	}
	return reaching;
}

// The rows of a tangent frame, x along the view, z along the normal.
float3x3 tangent_frame(float3 n, float3 v) {
	float3 along = v - n * dot(v, n);
	float length2 = dot(along, along);
	// looked at straight on, the lobe is round and any tangent will do
	float3 t1 = length2 > 1e-8f ? along * rsqrt(length2)
	                            : normalize(abs(n.x) < 0.9f ? cross(n, float3(1.0f, 0.0f, 0.0f))
	                                                        : cross(n, float3(0.0f, 1.0f, 0.0f)));
	float3 t2 = cross(n, t1);
	return float3x3(t1, t2, n);
}

// The lobe of the GGX for a surface seen along `v`, as a matrix from the
// tangent frame to the space in which the lobe is a cosine around z: the
// inverse matrix of the table (see src/ltc_tables.hpp).
float3x3 ltc_lobe(float4 table) {
	return float3x3(table.x, 0.0f, table.z, 0.0f, 1.0f, 0.0f, table.y, 0.0f, table.w);
}

// The luminance of a surface lit by the area lights, seen along `v`: the
// diffuse part, with what the Fresnel reflection leaves of the light, and
// the highlights.
float3 area_lights_luminance(surface s, float3 n, float3 v, float3 position) {
	uint count = min(area_light_count, (uint)MAX_AREA_LIGHTS);
	if (count == 0) return float3(0.0f, 0.0f, 0.0f);

	float n_dot_v = saturate(dot(n, v));
	// the middle of the texels at the edges of the tables, for 0 and 1
	float2 uv = float2(sqrt(s.alpha), sqrt(1.0f - n_dot_v)) * (63.0f / 64.0f) + 0.5f / 64.0f;
	float4 table = ltc_matrix_map.SampleLevel(ltc_matrix_sampler, uv, 0.0f);
	float2 scale = ltc_scale_map.SampleLevel(ltc_scale_sampler, uv, 0.0f).xy;
	float3x3 frame = tangent_frame(n, v);
	float3x3 lobe = mul(ltc_lobe(table), frame);

	// the integrals divided by π: the radiance times the form factor is
	// the illuminance divided by π
	float3 diffuse_light = float3(0.0f, 0.0f, 0.0f);
	float3 highlight = float3(0.0f, 0.0f, 0.0f);
	for (uint index = 0; index < count; ++index) {
		area_light light = area_lights[index];
		float reaching = area_reaching(light, position);
		if (reaching <= 0.0f) continue;

		float3 center = light.center - position;
		float3 radiance = light.radiance * reaching;
		diffuse_light += radiance * light_integral(light, frame, center);
		highlight += radiance * light_integral(light, lobe, center);
	}

	float3 fresnel = F_schlick(s.f0, max(n_dot_v, 1e-4f));
	float3 diffuse = (1.0f - fresnel) * s.diffuse_color * diffuse_light;
	// the integral of a cosine lobe over the whole half-space is 1 here,
	// where the lobe reflects all of the light
	float3 specular = (s.f0 * scale.x + (1.0f - s.f0) * scale.y) * highlight;
	return diffuse + specular;
}

#endif  // AREA_LIGHT_HLSLI
