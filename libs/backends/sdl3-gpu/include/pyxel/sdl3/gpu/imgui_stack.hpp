// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <memory>
#include <pyxel/app/driver.hpp>
#include <pyxel/sdl3/gpu/device.hpp>
#include <pyxel/sdl3/gpu/imgui_pass.hpp>
#include <pyxel/sdl3/gpu/renderer.hpp>
#include <pyxel/sdl3/gpu/scene_pass.hpp>
#include <pyxel/sdl3/gpu/ui_overlay_pass.hpp>
#include <pyxel/sdl3/platform.hpp>
#include <pyxel/ui/context.hpp>

namespace pyxel::sdl3::gpu {
	// GCOV_EXCL_START -- nothing in here runs without an SDL_GPUDevice, and the
	// tests have none: the CI runners have no GPU to make one with
	// SDL3 window and SDL GPU renderer drawing a scene, with a Dear ImGui UI
	// over it, fed from the engine events; the stack of Inspector and
	// Dollhouse
	class imgui_stack final : public app::stack {
	public:
		imgui_stack(app::window_options const& options, app::driver_hints const& hints);
		~imgui_stack() override;

		app::platform& platform() noexcept override { return platform_; }
		app::window& window() noexcept override { return *window_; }
		app::renderer& renderer() noexcept override { return renderer_; }
		app::ui* ui() noexcept override { return &ui_; }

		gpu::renderer& gpu() noexcept { return renderer_; }
		// drawn first, then tone mapped onto the screen, under the UI;
		// alive as long as the stack
		gpu::scene_pass& scene() noexcept { return scene_; }

	private:
		// destroyed bottom-up: the overlay, the widgets, the ImGui context, the scene, the
		// window claim, the device, the window and SDL itself last
		sdl3::platform platform_;
		std::unique_ptr<sdl3::window> window_;
		device_ptr device_;
		gpu::renderer renderer_;
		scene_pass scene_;
		pyxel::ui::context ui_;
		imgui_pass widgets_;
		ui_overlay_pass overlay_;
	};
	// GCOV_EXCL_STOP
}  // namespace pyxel::sdl3::gpu
