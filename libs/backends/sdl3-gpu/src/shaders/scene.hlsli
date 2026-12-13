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

// Where a texture is read: its KHR_texture_transform, as the rows of a 2x3
// matrix, u' = dot(u_row.xyz, (u, v, 1)) and v' with v_row, of the set of
// texture coordinates in u_row.w (0 or 1); v_row.w is not used.
struct texture_coords {
	float4 u_row;
	float4 v_row;
};

// fragment slot 0, pushed for every draw
cbuffer material_uniforms : register(b0, space3) {
	// linear RGB, with the opacity as alpha
	float4 base_color;
	// metallic/roughness, as in glTF 2
	float metallic;
	float roughness;
	// a pixel with its alpha under it is discarded: the cutoff of a mask, 0
	// for the other modes, which discards nothing
	float alpha_cutoff;
	// how much of the occlusion there is: 0 is none, 1 all of it
	float occlusion_strength;
	texture_coords base_color_coords;
	texture_coords metallic_roughness_coords;
	texture_coords occlusion_coords;
	// linear RGB, with the strength in it
	float3 emissive;
	// multiplies the red and green of the normal texture; 0 leaves the
	// normal of the vertices as it is
	float normal_scale;
	texture_coords emissive_coords;
	texture_coords normal_coords;
	// The tiles of a floor plan, read at the coordinates of the base color
	// texture, which holds a single tile (see gfx::loaded_model::tiling):
	// the size of a tile in xy, the offset of every row along the row in z
	// and of every column along the column in w; no tiles for a size of 0
	float4 tile;
	// linear RGB of the grout, with its width in w
	float4 grout;
	// how far the grout is sunk below the faces of the tiles; the normal
	// texture, read where the base color one is, holds the relief of a tile
	float grout_depth;
	float3 pad_material;
};

// The fragment samplers, in the order of scene::sampler_slot; white for a
// material with no texture. SDL GPU keeps them in space2, as combined image
// samplers in SPIR-V: a texture and its sampler share a binding. DXIL has no
// such attribute, and warns about it.
#ifdef __spirv__
#define COMBINED_IMAGE_SAMPLER [[vk::combinedImageSampler]]
#else
#define COMBINED_IMAGE_SAMPLER
#endif
// sRGB, decoded by the GPU on reading
COMBINED_IMAGE_SAMPLER Texture2D<float4> base_color_map : register(t0, space2);
COMBINED_IMAGE_SAMPLER SamplerState base_color_sampler : register(s0, space2);
// linear: the roughness in green, the metallic in blue
COMBINED_IMAGE_SAMPLER Texture2D<float4> metallic_roughness_map : register(t1, space2);
COMBINED_IMAGE_SAMPLER SamplerState metallic_roughness_sampler : register(s1, space2);
// linear: the share of the ambient light reaching the surface, in red
COMBINED_IMAGE_SAMPLER Texture2D<float4> occlusion_map : register(t2, space2);
COMBINED_IMAGE_SAMPLER SamplerState occlusion_sampler : register(s2, space2);
// sRGB, decoded by the GPU on reading
COMBINED_IMAGE_SAMPLER Texture2D<float4> emissive_map : register(t3, space2);
COMBINED_IMAGE_SAMPLER SamplerState emissive_sampler : register(s3, space2);
// linear: the normal in the tangent space, red along the tangent, green
// along the bitangent, blue along the normal
COMBINED_IMAGE_SAMPLER Texture2D<float4> normal_map : register(t4, space2);
COMBINED_IMAGE_SAMPLER SamplerState normal_sampler : register(s4, space2);
// The tables of the area lights, the same for every material (see
// src/ltc_tables.hpp): the inverse matrix of the lobe, and in red and green,
// its scale and the part of it due to the Fresnel.
COMBINED_IMAGE_SAMPLER Texture2D<float4> ltc_matrix_map : register(t5, space2);
COMBINED_IMAGE_SAMPLER SamplerState ltc_matrix_sampler : register(s5, space2);
COMBINED_IMAGE_SAMPLER Texture2D<float4> ltc_scale_map : register(t6, space2);
COMBINED_IMAGE_SAMPLER SamplerState ltc_scale_sampler : register(s6, space2);
// The sky (see pyxel::sky_map): a cube map of radiance, 1 on average, whose
// mip level n is the reflection off a surface of a roughness of
// n / sky_max_level; a single white texel, with no sky.
COMBINED_IMAGE_SAMPLER TextureCube<float4> sky_map : register(t7, space2);
COMBINED_IMAGE_SAMPLER SamplerState sky_sampler : register(s7, space2);

// fragment slot 1, pushed once a frame
cbuffer light_uniforms : register(b1, space3) {
	// towards the sun, in the world; normalized
	float3 towards_sun;
	// multiplies the luminance before it is written to the scene target
	float exposure;
	// linear RGB times the illuminance, in lux, on a surface facing the sun
	float3 sun_illuminance;
	float pad1;
	// the same, coming from every direction at once
	float3 ambient_illuminance;
	// the luminance of an emissive 1
	float emissive_luminance;
	// where the camera is, in the world
	float3 camera_position;
	float pad2;
};

// one light of the model, in the world (see pyxel::punctual_light)
struct punctual_light {
	float3 position;
	// 0 for no range
	float range;
	// the direction the light shines along; normalized
	float3 direction;
	// the spot cone: saturate(cos · cone_scale + cone_offset)², with the
	// cosine of the angle off the direction; 0 and 1 outside of a spot
	float cone_scale;
	// linear RGB times candela, or lux for a directional light
	float3 intensity;
	float cone_offset;
	// 1 for a directional light, 0 for the others
	uint directional;
	uint3 pad;
};

// one area light of the model, in the world (see pyxel::area_light)
struct area_light {
	float3 center;
	// 0 for no range
	float range;
	// the local x of the light, times half of the width
	float3 half_width;
	// the cosine of half of the spread, the largest angle off the
	// direction the light reaches; 0 for the whole front half-space
	float cos_half_spread;
	// the local y of the light, times half of the height
	float3 half_height;
	// 1 for an ellipse in the rectangle of the half axes, 0 for the
	// rectangle itself
	uint ellipse;
	// the side the light shines to; normalized
	float3 direction;
	float pad4;
	// linear RGB times the luminance of the surface, in cd/m²
	float3 radiance;
	float pad5;
};

// max_lights and max_area_lights in src/scene_uniforms.hpp
#define MAX_LIGHTS 32
#define MAX_AREA_LIGHTS 8

// fragment slot 2, pushed once a frame
cbuffer lights_uniforms : register(b2, space3) {
	// how many of the lights are used
	uint light_count;
	uint area_light_count;
	uint2 pad3;
	punctual_light lights[MAX_LIGHTS];
	area_light area_lights[MAX_AREA_LIGHTS];
};

// fragment slot 3, pushed once a frame
cbuffer sky_uniforms : register(b3, space3) {
	// The irradiance of the sky, as spherical harmonics (see
	// pyxel::sky_map::irradiance), in RGB; π on average, and π everywhere
	// with no sky.
	float4 sky_irradiance[9];
	// the last mip level of sky_map, the one of the roughness of 1
	float sky_max_level;
	// the cosine and the sine of the turn of the sky (see
	// pyxel::lighting::sky_yaw)
	float sky_yaw_cos;
	float sky_yaw_sin;
	float pad4;
};

struct vertex_input {
	float3 position : TEXCOORD0;  // in the space of the model, in meters
	float3 normal : TEXCOORD1;
	// (0, 0) is the top left corner of an image
	float2 uv0 : TEXCOORD2;
	float2 uv1 : TEXCOORD3;
	// along +U of the normal texture, with the sign of the bitangent,
	// cross(normal, tangent) · w, in w; zero for a mesh with no tangents
	float4 tangent : TEXCOORD4;
};

struct fragment_input {
	float4 position : SV_Position;
	float3 normal : TEXCOORD0;  // in the world, not normalized
	float3 world_position : TEXCOORD1;
	float2 uv0 : TEXCOORD2;
	float2 uv1 : TEXCOORD3;
	// in the world, not normalized; w is the sign of the bitangent, turned
	// over by a mirroring node
	float4 tangent : TEXCOORD4;
};

#endif  // SCENE_HLSLI
