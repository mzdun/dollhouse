// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

// The tone maps of pyxel::tone_map, bringing the linear luminance, after the
// exposure, into the [0, 1] of the screen; still linear, before the sRGB
// transfer function, which is here, too.

#ifndef TONE_MAP_HLSLI
#define TONE_MAP_HLSLI

// the values of pyxel::tone_map
static const uint TONE_MAP_NONE = 0;
static const uint TONE_MAP_NEUTRAL = 1;
static const uint TONE_MAP_ACES = 2;
static const uint TONE_MAP_REINHARD = 3;

// Khronos PBR Neutral (https://github.com/KhronosGroup/ToneMapping): keeps
// the hue and the saturation of a base color as they are, so a material
// looks as authored. A small toe lowers the darks by up to 0.04 (the
// reflectance of a dielectric); the colors brighter than about 0.76 are
// compressed into white, and desaturated on the way.
float3 tone_map_neutral(float3 color) {
	const float start_compression = 0.8f - 0.04f;
	const float desaturation = 0.15f;

	float x = min(color.r, min(color.g, color.b));
	float offset = x < 0.08f ? x - 6.25f * x * x : 0.04f;
	color -= offset;

	float peak = max(color.r, max(color.g, color.b));
	if (peak < start_compression) return color;

	const float d = 1.0f - start_compression;
	float new_peak = 1.0f - d * d / (peak + d - start_compression);
	color *= new_peak / peak;

	float g = 1.0f - 1.0f / (desaturation * (peak - new_peak) + 1.0f);
	return lerp(color, new_peak.xxx, g);
}

// The fit of the ACES film curve by Krzysztof Narkowicz ("ACES Filmic Tone
// Mapping Curve"), on each channel; without his 0.6 of the exposure, which
// the exposure slider is for.
float3 tone_map_aces(float3 color) {
	const float a = 2.51f;
	const float b = 0.03f;
	const float c = 2.43f;
	const float d = 0.59f;
	const float e = 0.14f;
	return saturate(color * (a * color + b) / (color * (c * color + d) + e));
}

float3 tone_map_reinhard(float3 color) { return color / (1.0f + color); }

float3 apply_tone_map(uint mode, float3 color) {
	color = max(color, 0.0f);
	switch (mode) {
		case TONE_MAP_NEUTRAL:
			color = tone_map_neutral(color);
			break;
		case TONE_MAP_ACES:
			color = tone_map_aces(color);
			break;
		case TONE_MAP_REINHARD:
			color = tone_map_reinhard(color);
			break;
		default:
			break;
	}
	return saturate(color);
}

// The sRGB transfer function; the swapchain is in the SDR composition, with
// a UNORM format, which does not encode the color on its own.
float3 linear_to_srgb(float3 color) {
	float3 low = color * 12.92f;
	float3 high = 1.055f * pow(color, 1.0f / 2.4f) - 0.055f;
	return select(color <= 0.0031308f, low, high);
}

#endif  // TONE_MAP_HLSLI
