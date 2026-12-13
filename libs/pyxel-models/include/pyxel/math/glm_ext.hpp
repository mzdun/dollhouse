// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <pyxel/math/glm.hpp>

// The extensions of GLM the project uses, behind the same silenced warnings
// as <pyxel/math/glm.hpp>: inlined at -O2 and up, their code trips the flow
// analysis of GCC. Include GLM through these two headers, never directly.
#ifdef __GNUC__
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wnull-dereference"
#pragma GCC diagnostic ignored "-Wmaybe-uninitialized"
#endif
#include <glm/gtc/epsilon.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/packing.hpp>
#include <glm/gtc/quaternion.hpp>
#ifdef __GNUC__
#pragma GCC diagnostic pop
#endif
