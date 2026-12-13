// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <pyxel/sdl3/gpu/imgui_pass.hpp>
#include <stdexcept>

namespace pyxel::sdl3::gpu {
	// GCOV_EXCL_START -- nothing in here runs without an SDL_GPUDevice, and the
	// tests have none: the CI runners have no GPU to make one with
	namespace {
		bool init(renderer const& target) {
			ImGui_ImplSDLGPU3_InitInfo info{};
			info.Device = target.device();
			// the SDR swapchain, or the UI layer of an HDR one, in the same
			// format
			info.ColorTargetFormat = target.ui_format();
			info.MSAASamples = SDL_GPU_SAMPLECOUNT_1;
			info.SwapchainComposition = target.composition();
			info.PresentMode = target.present_mode();
			return ImGui_ImplSDLGPU3_Init(&info);
		}

		bool drawable(ImDrawData const* draw_data) noexcept {
			return draw_data && draw_data->Valid && draw_data->DisplaySize.x > 0.0f && draw_data->DisplaySize.y > 0.0f;
		}
	}  // namespace

	imgui_pass::imgui_pass(renderer const& target) : renderer_{&target}, backend_{init(target)} {
		if (!backend_) throw std::runtime_error{"ImGui_ImplSDLGPU3_Init failed"};
		// its only job is to create the device objects, once
		ImGui_ImplSDLGPU3_NewFrame();
	}

	imgui_pass::~imgui_pass() = default;

	void imgui_pass::prepare(SDL_GPUCommandBuffer* commands) {
		draw_data_ = ImGui::GetDrawData();
		if (!drawable(draw_data_)) {
			draw_data_ = nullptr;
			return;
		}
		ImGui_ImplSDLGPU3_PrepareDrawData(draw_data_, commands);
	}

	pass_target imgui_pass::draws_into() const noexcept {
		return renderer_->current_output() == app::output_mode::sdr ? pass_target::screen : pass_target::ui;
	}

	void imgui_pass::record(SDL_GPUCommandBuffer* commands, SDL_GPURenderPass* target) {
		if (draw_data_) ImGui_ImplSDLGPU3_RenderDrawData(draw_data_, commands, target);
		draw_data_ = nullptr;
	}
	// GCOV_EXCL_STOP
}  // namespace pyxel::sdl3::gpu
