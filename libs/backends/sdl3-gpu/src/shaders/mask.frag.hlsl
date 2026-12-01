// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

// Every pixel a highlighted mesh covers is 1 in the mask, which is cleared
// to 0.
float4 main(float4 position : SV_Position) : SV_Target0 { return float4(1.0f, 0.0f, 0.0f, 1.0f); }
