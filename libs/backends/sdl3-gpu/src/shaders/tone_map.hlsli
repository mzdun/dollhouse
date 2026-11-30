// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

// The tone maps of pyxel::tone_map, bringing the linear luminance, after the
// exposure, into the range of the screen: [0, 1] of the paper white for the
// SDR output, [0, headroom] for the HDR ones, where the headroom is the peak
// of the display over the paper white. Still linear; output.hlsli encodes
// it for the screen.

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
// reflectance of a dielectric); the colors brighter than about 0.76 of the
// peak are compressed into it, and desaturated on the way. With a peak of
// 1, it is the curve of Khronos; with a higher one, the shoulder stretches
// with it, and the colors under it stay as in SDR.
float3 tone_map_neutral(float3 color, float peak_white) {
	const float start_fraction = 0.8f - 0.04f;
	const float desaturation = 0.15f;

	float x = min(color.r, min(color.g, color.b));
	float offset = x < 0.08f ? x - 6.25f * x * x : 0.04f;
	color -= offset;

	float start_compression = start_fraction * peak_white;
	float peak = max(color.r, max(color.g, color.b));
	if (peak < start_compression) return color;

	float d = peak_white - start_compression;
	float new_peak = peak_white - d * d / (peak + d - start_compression);
	color *= new_peak / peak;

	float g = 1.0f - 1.0f / (desaturation * (peak - new_peak) / peak_white + 1.0f);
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

// `color` through the tone map `mode`, into [0, headroom]. The curves with
// no peak of their own (ACES, Reinhard) are stretched over the headroom, as
// `headroom * curve(color * input_scale / headroom)`, with the input scale
// keeping the middle grey (0.18) where the curve puts it in SDR (see
// tone_map_pass); 1 for the SDR output.
float3 apply_tone_map(uint mode, float3 color, float headroom, float input_scale) {
	color = max(color, 0.0f);
	float3 stretched = color * (input_scale / headroom);
	switch (mode) {
		case TONE_MAP_NEUTRAL:
			color = tone_map_neutral(color, headroom);
			break;
		case TONE_MAP_ACES:
			color = tone_map_aces(stretched) * headroom;
			break;
		case TONE_MAP_REINHARD:
			color = tone_map_reinhard(stretched) * headroom;
			break;
		default:
			break;
	}
	return clamp(color, 0.0f, headroom);
}

#endif  // TONE_MAP_HLSLI
