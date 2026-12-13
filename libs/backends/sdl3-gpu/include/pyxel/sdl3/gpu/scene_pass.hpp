// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <memory>
#include <optional>
#include <pyxel/gfx/loaded_model.hpp>
#include <pyxel/math/glm.hpp>
#include <pyxel/scene.hpp>
#include <pyxel/sdl3/gpu/antialias_pass.hpp>
#include <pyxel/sdl3/gpu/renderer.hpp>
#include <pyxel/sdl3/gpu/temporal_pass.hpp>
#include <pyxel/sdl3/gpu/tone_map_pass.hpp>
#include <pyxel/sky.hpp>
#include <span>
#include <vector>

namespace pyxel::sdl3::gpu {
	// GCOV_EXCL_START -- nothing in here runs without an SDL_GPUDevice, and the
	// tests have none: the CI runners have no GPU to make one with
	// Draws the meshes of a model with the scene shaders (the metallic/
	// roughness materials of glTF 2, lit by the sun, the lights of the model
	// and the ambient light, with no shadows),
	// into the renderer's scene target, in linear light, after the exposure,
	// and into its depth buffer, with the back faces culled; the
	// front faces are counter-clockwise, as in glTF 2. The meshes with an
	// alpha under 1 are drawn after the opaque ones, from the farthest to
	// the nearest (by the middle of each mesh), blended over what is behind
	// them; they do not write the depth, and only their front faces are
	// drawn. Meshes crossing each other may come out in the wrong order, as
	// nothing is sorted within a mesh.
	//
	// The tone map of the lighting is applied by tone_map(), a pass of its
	// own, drawing the scene target on the screen. Add the passes after this
	// one in the order of temporal_aa(), tone_map() and post_aa(); the
	// antialiasing set decides, which of them draw (see set_antialiasing()).
	//
	// Everything is called on the render thread. Create it after the
	// renderer and destroy it before, with the GPU idle.
	class scene_pass : public pass {
	public:
		explicit scene_pass(renderer const& target);  // throws
		~scene_pass() override;

		scene_pass(scene_pass const&) = delete;
		scene_pass& operator=(scene_pass const&) = delete;

		// The meshes and materials of the model, uploaded before the next
		// frame, as the only one, with the id of 0: every other model is
		// dropped. The draw list is emptied, as it pointed into the old
		// models.
		void set_model(gfx::loaded_model const& model);
		// The same, for one more model next to the ones set before, under
		// `id`, which draw_item::model names; a model with the same id is
		// replaced. Only that model is uploaded. The draw list is emptied,
		// too.
		void add_model(size_t id, gfx::loaded_model const& model);
		// what to draw; the meshes are indices into the models set, by
		// draw_item::model, and the ones they do not have are skipped
		void set_draws(std::vector<draw_item> draws);
		// the camera's projection times its view, and where the camera is,
		// in the world, which the reflections are seen from
		void set_camera(glm::mat4 const& clip_from_world, glm::vec3 const& eye) noexcept;
		void set_lighting(lighting const& light) noexcept;
		// the lights of the model, in the world; the first 32 of them shine,
		// the rest are left out
		void set_lights(std::vector<punctual_light> const& lights);
		// the area lights of the model, in the world; the first 8 of them
		// shine, the rest are left out
		void set_area_lights(std::vector<area_light> const& lights);
		// The sky around the scene, which lights it in place of the even
		// ambient light, scaled by the ambient illuminance, and is shown
		// behind it, from its sharpest level, as bright as
		// lighting::background_stops asks. Its texels are copied, and uploaded
		// before the next frame. With none, the ambient light is even again,
		// and the clear color of the renderer is behind the scene.
		void set_sky(std::optional<sky_map> const& sky);

		void prepare(SDL_GPUCommandBuffer* commands) override;
		void record(SDL_GPUCommandBuffer* commands, SDL_GPURenderPass* target) override;
		pass_target draws_into() const noexcept override { return pass_target::scene; }

		// How the edges are smoothed; off at the start, and for a mode the
		// device cannot do (see antialiasing_modes()). With taa, the scene is
		// drawn with a jitter of the camera, and temporal_aa() blends the
		// frames before the tone map. With fxaa, the tone map draws into the
		// display target, and post_aa() brings it to the screen.
		void set_antialiasing(pyxel::antialiasing mode) noexcept;
		// as set, or off, when the device cannot do it
		pyxel::antialiasing antialiasing() const noexcept { return antialiasing_; }
		// the modes the device can do, off first; known from the start
		std::span<pyxel::antialiasing const> antialiasing_modes() const noexcept { return modes_; }

		// The most texels a material texture is read with along the
		// direction it is squeezed in on the screen, for the surfaces seen
		// at a grazing angle: 1 (off), 2, 4, 8 or 16; others are rounded down
		// to one of them. Only the textures filtered linearly, with mipmaps,
		// are read so. The samplers are made again before the next frame.
		void set_anisotropy(unsigned max) noexcept;
		unsigned anisotropy() const noexcept;

		// blends the jittered frames, between this pass and the tone map
		pass& temporal_aa() noexcept { return temporal_; }
		// brings the scene to the screen, with the tone map of the lighting
		pass& tone_map() noexcept { return tone_map_; }
		// smooths the edges of the tone-mapped scene on its way to the screen
		pass& post_aa() noexcept { return antialias_; }

		// The meshes outlined over the screen, as set_draws() takes them,
		// usually some of the draws; none, for no outline. The outline goes
		// around the whole of them, the parts other meshes hide included.
		void set_highlight(std::vector<draw_item> draws);
		// The color of the outline, in sRGB, with straight alpha, as the UI
		// has its colors, and its width, in pixels, up to 8.
		void set_highlight_style(glm::vec4 const& color, float width) noexcept;
		// draws the outline on the screen; add it after post_aa(), before
		// the UI
		pass& highlight() noexcept;

	private:
		struct state;
		renderer const* renderer_;
		std::unique_ptr<state> state_;
		temporal_pass temporal_;
		tone_map_pass tone_map_;
		antialias_pass antialias_;
		std::vector<pyxel::antialiasing> modes_{};
		pyxel::antialiasing antialiasing_{pyxel::antialiasing::off};
	};
	// GCOV_EXCL_STOP
}  // namespace pyxel::sdl3::gpu
