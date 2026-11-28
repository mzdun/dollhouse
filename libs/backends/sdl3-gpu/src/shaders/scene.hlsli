// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

// The interface of the scene shaders. The uniform blocks are mirrored in
// src/scene_uniforms.hpp; a change here needs a change there.
//
// SDL GPU fixes the register spaces: the uniform buffers of a vertex shader
// are in space1, the ones of a fragment shader in space3; the slot of a block
// is the slot given to SDL_PushGPU{Vertex,Fragment}UniformData. The vertex
// inputs use TEXCOORD{N} semantics, N being the location of the attribute.
//
// The matrices come from glm, which keeps them column-major, as the cbuffers
// do by default: they are uploaded as they are and used as mul(M, v).

#ifndef SCENE_HLSLI
#define SCENE_HLSLI

// vertex slot 0, pushed for every draw
cbuffer draw_uniforms : register(b0, space1) {
	// the camera's view-projection times the matrix of the node
	float4x4 clip_from_model;
	// inverse transpose of the matrix of the node, in the upper 3x3; kept as
	// a 4x4 to stay clear of the padding rules of a float3x3
	float4x4 normal_from_model;
	// the matrix of the node
	float4x4 world_from_model;
};

// fragment slot 0, pushed for every draw
cbuffer material_uniforms : register(b0, space3) {
	// linear RGB, with the opacity as alpha
	float4 base_color;
	// metallic/roughness, as in glTF 2
	float metallic;
	float roughness;
	float2 pad_material;
};

// fragment slot 1, pushed once a frame
cbuffer light_uniforms : register(b1, space3) {
	// towards the sun, in the world; normalized
	float3 towards_sun;
	// multiplies the luminance before it is written out
	float exposure;
	// linear RGB times the illuminance, in lux, on a surface facing the sun
	float3 sun_illuminance;
	// the values of pyxel::tone_map; see tone_map.hlsli
	uint tone_map;
	// the same, coming from every direction at once
	float3 ambient_illuminance;
	float pad1;
	// where the camera is, in the world
	float3 camera_position;
	float pad2;
};

struct vertex_input {
	float3 position : TEXCOORD0;  // in the space of the model, in meters
	float3 normal : TEXCOORD1;
};

struct fragment_input {
	float4 position : SV_Position;
	float3 normal : TEXCOORD0;  // in the world, not normalized
	float3 world_position : TEXCOORD1;
};

#endif  // SCENE_HLSLI
