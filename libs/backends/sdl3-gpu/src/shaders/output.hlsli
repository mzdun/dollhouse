// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

// How the screen takes the colors: the encodings of pyxel::app::output_mode.
// The colors are relative to the paper white, linear, with the primaries of
// sRGB (BT.709), before they are encoded, and after they are decoded.

#ifndef OUTPUT_HLSLI
#define OUTPUT_HLSLI

// the values of pyxel::app::output_mode
static const uint OUTPUT_SDR = 0;
static const uint OUTPUT_HDR_LINEAR = 1;
static const uint OUTPUT_HDR10 = 2;

// scRGB: 1 is 80 nits
static const float SCRGB_NITS = 80.0f;
// PQ: 1 is 10000 nits
static const float PQ_NITS = 10000.0f;

// The sRGB transfer function; the swapchain is in the SDR composition, with
// a UNORM format, which does not encode the color on its own.
float3 linear_to_srgb(float3 color) {
	float3 low = color * 12.92f;
	float3 high = 1.055f * pow(color, 1.0f / 2.4f) - 0.055f;
	return select(color <= 0.0031308f, low, high);
}

float linear_to_srgb(float value) { return linear_to_srgb(value.xxx).x; }

float3 srgb_to_linear(float3 color) {
	float3 low = color / 12.92f;
	float3 high = pow((color + 0.055f) / 1.055f, 2.4f);
	return select(color <= 0.04045f, low, high);
}

// SMPTE ST 2084, from [0, 1] of 10000 nits
static const float PQ_M1 = 2610.0f / 16384.0f;
static const float PQ_M2 = 2523.0f / 4096.0f * 128.0f;
static const float PQ_C1 = 3424.0f / 4096.0f;
static const float PQ_C2 = 2413.0f / 4096.0f * 32.0f;
static const float PQ_C3 = 2392.0f / 4096.0f * 32.0f;

float3 pq_encode(float3 linear_value) {
	float3 y = pow(saturate(linear_value), PQ_M1);
	return pow((PQ_C1 + PQ_C2 * y) / (1.0f + PQ_C3 * y), PQ_M2);
}

float3 pq_decode(float3 encoded) {
	float3 e = pow(saturate(encoded), 1.0f / PQ_M2);
	return pow(max(e - PQ_C1, 0.0f) / (PQ_C2 - PQ_C3 * e), 1.0f / PQ_M1);
}

// BT.709 to BT.2020 primaries (ITU-R BT.2087), and back; row-major, for
// mul(matrix, color)
static const float3x3 BT709_TO_BT2020 = {
    0.6274040f, 0.3292820f, 0.0433136f,  //
    0.0690970f, 0.9195400f, 0.0113612f,  //
    0.0163916f, 0.0880132f, 0.8955950f,  //
};
static const float3x3 BT2020_TO_BT709 = {
    1.6604910f,  -0.5876411f, -0.0728499f,  //
    -0.1245505f, 1.1328999f,  -0.0083494f,  //
    -0.0181508f, -0.1005789f, 1.1187297f,   //
};

// `color` relative to the paper white, of `paper_white` nits, for the
// screen; the SDR output is clipped at the white, the HDR outputs at what
// they can carry
float3 encode_output(float3 color, uint mode, float paper_white) {
	switch (mode) {
		case OUTPUT_HDR_LINEAR:
			return max(color, 0.0f) * (paper_white / SCRGB_NITS);
		case OUTPUT_HDR10:
			return pq_encode(mul(BT709_TO_BT2020, max(color, 0.0f)) * (paper_white / PQ_NITS));
		default:
			break;
	}
	return linear_to_srgb(saturate(color));
}

// the color on the screen, relative to the paper white again
float3 decode_output(float3 color, uint mode, float paper_white) {
	switch (mode) {
		case OUTPUT_HDR_LINEAR:
			return color * (SCRGB_NITS / paper_white);
		case OUTPUT_HDR10:
			return mul(BT2020_TO_BT709, pq_decode(color)) * (PQ_NITS / paper_white);
		default:
			break;
	}
	return srgb_to_linear(color);
}

#endif  // OUTPUT_HLSLI
