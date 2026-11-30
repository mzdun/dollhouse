// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <cstdint>
#include <pyxel/app/backends.hpp>
#include <pyxel/sdl3/gpu/device.hpp>
#include <pyxel/sdl3/gpu/resource.hpp>
#include <pyxel/sdl3/window.hpp>
#include <vector>

namespace pyxel::sdl3::gpu {
	// what a pass draws into
	enum class pass_target {
		// The scene target of the renderer: a floating-point texture, in
		// linear light, with the depth buffer. Its alpha is how much of the
		// background still shows through, cleared to 1.
		scene,
		// The display target of the renderer: the finished image, in sRGB,
		// in the format of the swapchain, with no depth buffer, for a pass
		// drawing on the screen to read (see antialias_pass).
		display,
		// the swapchain, with no depth buffer
		screen,
		// no target the renderer knows of: the pass begins and ends render
		// passes of its own, in record_passes()
		own,
	};

	// one part of a frame; prepare() runs for every pass before the render
	// passes begin (uploads, copy passes), record() inside one of them, or
	// record_passes() between them, for a pass drawing into pass_target::own
	struct pass {
		virtual ~pass();
		virtual void prepare(SDL_GPUCommandBuffer*) {}
		virtual void record(SDL_GPUCommandBuffer* commands, SDL_GPURenderPass* target) = 0;
		virtual void record_passes(SDL_GPUCommandBuffer*) {}
		// the target of the render pass record() runs in; its pipelines are
		// made for renderer::scene_format() and renderer::depth_format(), or
		// for renderer::swapchain_format() (the display target and the
		// screen); it may change from one frame to the next
		virtual pass_target draws_into() const noexcept { return pass_target::screen; }
	};

	// Claims the window for the device and draws the passes into their
	// targets, in the order added. The passes next to each other, which
	// agree on draws_into(), share a render pass. The scene target, the
	// depth buffer and the display target are the size of the swapchain,
	// made when a pass first draws into them; the first render pass of a
	// frame using them clears the color to (0, 0, 0, 1) and the depth to 1
	// (the far plane), and the first one using the swapchain clears it to
	// clear_color. A pass drawing on the screen, or on the display target,
	// brings the scene there (see tone_map_pass).
	class renderer : public app::renderer {
	public:
		// with the VSync on
		renderer(SDL_GPUDevice* device, sdl3::window const& window);  // throws
		~renderer() override;

		void render() override;
		void wait_idle() override;
		// [SDL] Backend: <driver>, [SDL] VSync: on|off|mailbox
		void describe(std::vector<app::info_line>& lines) const override;
		std::uint64_t revision() const noexcept override { return revision_; }

		// on: SDL_GPU_PRESENTMODE_VSYNC; off: MAILBOX, or IMMEDIATE, if the
		// window has no MAILBOX; the swapchain changes before the next
		// frame
		bool vsync() const noexcept override { return wanted_mode_ == SDL_GPU_PRESENTMODE_VSYNC; }
		bool can_turn_vsync_off() const noexcept override { return no_vsync_mode_ != SDL_GPU_PRESENTMODE_VSYNC; }
		void set_vsync(bool on) override { wanted_mode_ = on ? SDL_GPU_PRESENTMODE_VSYNC : no_vsync_mode_; }

		// SDL_SetGPUAllowedFramesInFlight(), which waits for the GPU to be
		// idle, before the next frame
		unsigned frames_in_flight() const noexcept override { return wanted_frames_; }
		void set_frames_in_flight(unsigned count) override;

		// drawn in the order added; the renderer does not own the pass, and
		// no frame may be rendered after the pass is gone
		void add_pass(pass& next) { passes_.push_back(&next); }

		SDL_GPUDevice* device() const noexcept { return claim_.device(); }
		SDL_GPUTextureFormat swapchain_format() const noexcept;
		SDL_GPUSwapchainComposition composition() const noexcept { return SDL_GPU_SWAPCHAINCOMPOSITION_SDR; }
		// of the swapchain, as it is now
		SDL_GPUPresentMode present_mode() const noexcept { return present_mode_; }
		// D32_FLOAT, or the best the device has: D24_UNORM, D16_UNORM
		SDL_GPUTextureFormat depth_format() const noexcept { return depth_format_; }
		// the depth buffer can be read by a shader, after the scene is drawn
		// (see depth_texture())
		bool depth_readable() const noexcept { return depth_readable_; }
		// R16G16B16A16_FLOAT, or R32G32B32A32_FLOAT if the device cannot
		// draw into the first one
		SDL_GPUTextureFormat scene_format() const noexcept { return scene_format_; }
		// The scene target of the frame being rendered, for the passes
		// drawing on the screen to read; null between frames, and in a frame
		// with no pass drawing into it.
		SDL_GPUTexture* scene_texture() const noexcept { return scene_texture_; }
		// The display target of the frame being rendered, for the passes
		// drawing on the screen to read; null between frames, and in a
		// frame with no pass drawing into it.
		SDL_GPUTexture* display_texture() const noexcept { return display_texture_; }
		// The depth buffer of the scene target, for a pass after it to read;
		// null between frames, in a frame with no scene target, and when
		// !depth_readable().
		SDL_GPUTexture* depth_texture() const noexcept { return depth_texture_; }
		// The size of the swapchain image of the frame being rendered, and of
		// its targets, known from prepare() on; of the last frame between
		// frames.
		Uint32 frame_width() const noexcept { return targets_width_; }
		Uint32 frame_height() const noexcept { return targets_height_; }

		// the background, in sRGB, as the screen shows it
		SDL_FColor clear_color{0.12f, 0.13f, 0.15f, 1.0f};

	private:
		// drops the targets, when the size of the frame changes
		void resize_targets(Uint32 width, Uint32 height);
		// the targets asked for, of the size of the frame, if not made yet
		void make_targets(bool scene, bool display);
		// hands wanted_mode_ over to the swapchain, if it has another one
		void apply_present_mode();
		// hands wanted_frames_ over to the device, if it has another count
		void apply_frames_in_flight();

		window_claim claim_;
		// SDL's default
		unsigned frames_in_flight_{2};
		unsigned wanted_frames_{2};
		SDL_GPUPresentMode present_mode_{SDL_GPU_PRESENTMODE_VSYNC};
		SDL_GPUPresentMode wanted_mode_{SDL_GPU_PRESENTMODE_VSYNC};
		// VSYNC, when the window has neither MAILBOX nor IMMEDIATE
		SDL_GPUPresentMode no_vsync_mode_{SDL_GPU_PRESENTMODE_VSYNC};
		std::uint64_t revision_{};
		SDL_GPUTextureFormat depth_format_{SDL_GPU_TEXTUREFORMAT_D16_UNORM};
		bool depth_readable_{false};
		SDL_GPUTextureFormat scene_format_{SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT};
		texture_ptr scene_{};
		texture_ptr depth_{};
		texture_ptr display_{};
		Uint32 targets_width_{};
		Uint32 targets_height_{};
		SDL_GPUTexture* scene_texture_{};
		SDL_GPUTexture* display_texture_{};
		SDL_GPUTexture* depth_texture_{};
		std::vector<pass*> passes_{};
	};
}  // namespace pyxel::sdl3::gpu
