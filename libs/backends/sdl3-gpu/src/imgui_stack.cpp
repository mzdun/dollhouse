// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <pyxel/sdl3/gpu/imgui_stack.hpp>

namespace pyxel::sdl3::gpu {
	// GCOV_EXCL_START -- nothing in here runs without an SDL_GPUDevice, and the
	// tests have none: the CI runners have no GPU to make one with
	imgui_stack::imgui_stack(app::window_options const& options, app::driver_hints const& hints)
	    : window_{platform_.open_window(options)}
	    , device_{create_device(hints.preferred_api == app::gpu_api::vulkan)}
	    , renderer_{device_.get(), *window_}
	    , scene_{renderer_}
	    , ui_{{.scale = window_->content_scale(), .platform = &platform_}}
	    , widgets_{renderer_}
	    , overlay_{renderer_} {
		renderer_.add_pass(scene_);
		renderer_.add_pass(scene_.temporal_aa());
		renderer_.add_pass(scene_.tone_map());
		renderer_.add_pass(scene_.post_aa());
		renderer_.add_pass(scene_.highlight());
		renderer_.add_pass(widgets_);
		// the UI layer of an HDR output, over the screen
		renderer_.add_pass(overlay_);
		window_->show();
	}

	// the passes release their GPU objects; nothing may still use them
	imgui_stack::~imgui_stack() { renderer_.wait_idle(); }
	// GCOV_EXCL_STOP
}  // namespace pyxel::sdl3::gpu
