// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <cstddef>
#include <pyxel/gfx/loaded_model.hpp>
#include <pyxel/gfx/materials.hpp>
#include <pyxel/math/glm.hpp>
#include <pyxel/sun.hpp>
#include <span>
#include <vector>

// What a scene pass draws, as data with no GPU calls: the meshes of a model
// placed by their nodes, and the light they are lit with.
namespace pyxel {
	// one mesh of a node of the model, placed in the world
	struct draw_item {
		// into loaded_model::meshes
		size_t mesh{};
		glm::mat4 world_from_model{1.0f};
		// inverse transpose of world_from_model, in the upper 3x3, for the
		// normals; the rest is the identity
		glm::mat4 normal_from_model{1.0f};

		bool operator==(draw_item const&) const = default;
	};

	// Every mesh of every node, in the order of the nodes and then of their
	// meshes, placed by loaded_model::world_matrices(moves). Meshes not in
	// the model are left out.
	std::vector<draw_item> draw_list(gfx::loaded_model const& model, std::span<glm::mat4 const> moves = {});

	// the inverse transpose of the upper 3x3 of `world`, as a 4x4; the
	// matrix itself, when it has no inverse (a scale of zero)
	glm::mat4 normal_matrix(glm::mat4 const& world) noexcept;

	// The light of the scene, in the units the scene shaders take: linear
	// RGB times lux.
	struct lighting {
		// towards the sun, in the world; normalized
		glm::vec3 towards_sun{0.0f, 1.0f, 0.0f};
		// on a surface facing the sun
		glm::vec3 sun_illuminance{1.0f};
		// on every surface, from every direction at once
		glm::vec3 ambient_illuminance{};
		// multiplies the luminance before it is written out
		float exposure{1.0f};

		bool operator==(lighting const&) const = default;
	};

	// the sRGB color, as linear RGB; the alpha is not used
	glm::vec3 linear_rgb(gfx::color const& color) noexcept;

	// the sun's color times its intensity, with sun::ambient of it coming
	// from every direction
	lighting lighting_of(sun const& source, float exposure = 1.0f) noexcept;
}  // namespace pyxel
