// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

// One triangle covering the whole screen, with no vertex buffer: the
// vertices 0, 1 and 2 go to (-1, -1), (3, -1) and (-1, 3), and the screen
// is the part of it inside [-1, 1].
float4 main(uint vertex : SV_VertexID) : SV_Position {
	float2 corner = float2((vertex << 1) & 2, vertex & 2);
	return float4(corner * 2.0f - 1.0f, 0.0f, 1.0f);
}
