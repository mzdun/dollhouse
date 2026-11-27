// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <initializer_list>
#include <pyxel/sdl3/gpu/renderer.hpp>
#include <string>
#include <string_view>
#include <vector>

using namespace std::literals;

namespace pyxel::sdl3::gpu {
	namespace {
		SDL_GPUPresentMode best_present_mode(SDL_GPUDevice* device, SDL_Window* window) {
			for (auto const mode : {SDL_GPU_PRESENTMODE_MAILBOX, SDL_GPU_PRESENTMODE_IMMEDIATE}) {
				if (SDL_WindowSupportsGPUPresentMode(device, window, mode)) return mode;
			}
			return SDL_GPU_PRESENTMODE_VSYNC;
		}

		SDL_GPUTextureFormat best_depth_format(SDL_GPUDevice* device) {
			for (auto const format : {SDL_GPU_TEXTUREFORMAT_D32_FLOAT, SDL_GPU_TEXTUREFORMAT_D24_UNORM}) {
				if (SDL_GPUTextureSupportsFormat(device, format, SDL_GPU_TEXTURETYPE_2D,
				                                 SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET))
					return format;
			}
			// every device has it
			return SDL_GPU_TEXTUREFORMAT_D16_UNORM;
		}

		std::string driver_name(char const* driver) {
			auto const name = driver ? driver : "unknown"sv;
			if (name == "vulkan"sv) return "Vulkan"s;
			if (name == "direct3d12"sv) return "Direct3D 12"s;
			if (name == "metal"sv) return "Metal"s;
			return std::string{name};
		}

		std::string vsync_name(SDL_GPUPresentMode mode) {
			switch (mode) {
				case SDL_GPU_PRESENTMODE_VSYNC:
					return "on"s;
				case SDL_GPU_PRESENTMODE_IMMEDIATE:
					return "off"s;
				case SDL_GPU_PRESENTMODE_MAILBOX:
					return "mailbox"s;
			}
			return "unknown"s;
		}
	}  // namespace

	pass::~pass() = default;

	renderer::renderer(SDL_GPUDevice* device, sdl3::window const& window, bool vsync)
	    : claim_{device, window.native()}, depth_format_{best_depth_format(device)} {
		present_mode_ = vsync ? SDL_GPU_PRESENTMODE_VSYNC : best_present_mode(device, window.native());
		if (!SDL_SetGPUSwapchainParameters(device, window.native(), composition(), present_mode_))
			throw_error("SDL_SetGPUSwapchainParameters");
	}

	renderer::~renderer() = default;

	SDL_GPUTextureFormat renderer::swapchain_format() const noexcept {
		return SDL_GetGPUSwapchainTextureFormat(claim_.device(), claim_.window());
	}

	void renderer::render() {
		SDL_GPUCommandBuffer* commands = SDL_AcquireGPUCommandBuffer(claim_.device());
		if (!commands) throw_error("SDL_AcquireGPUCommandBuffer");

		SDL_GPUTexture* swapchain = nullptr;
		Uint32 width{};
		Uint32 height{};
		if (!SDL_WaitAndAcquireGPUSwapchainTexture(commands, claim_.window(), &swapchain, &width, &height)) {
			SDL_CancelGPUCommandBuffer(commands);
			throw_error("SDL_WaitAndAcquireGPUSwapchainTexture");
		}

		if (!swapchain) {
			// no image this frame (e.g. the window is being minimized)
			SDL_SubmitGPUCommandBuffer(commands);
			return;
		}

		for (auto* next : passes_)
			next->prepare(commands);

		SDL_GPUColorTargetInfo target{};
		target.texture = swapchain;
		target.clear_color = clear_color;
		target.load_op = SDL_GPU_LOADOP_CLEAR;
		target.store_op = SDL_GPU_STOREOP_STORE;

		SDL_GPUDepthStencilTargetInfo depth{};
		depth.clear_depth = 1.0f;
		depth.load_op = SDL_GPU_LOADOP_CLEAR;
		depth.store_op = SDL_GPU_STOREOP_STORE;
		depth.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
		depth.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
		// the last frame's depth is not needed, so SDL may hand out another
		// texture instead of waiting for the GPU to be done with this one
		depth.cycle = true;

		// one render pass for each run of passes agreeing on uses_depth();
		// with no passes, one empty pass still clears the swapchain
		size_t index = 0;
		do {
			auto const with_depth = index < passes_.size() && passes_[index]->uses_depth();
			auto end = index;
			while (end < passes_.size() && passes_[end]->uses_depth() == with_depth)
				++end;

			SDL_GPUDepthStencilTargetInfo const* depth_info = nullptr;
			if (with_depth) {
				depth.texture = depth_target(width, height);
				depth_info = &depth;
			}

			SDL_GPURenderPass* render_pass = SDL_BeginGPURenderPass(commands, &target, 1, depth_info);
			if (!render_pass) {
				SDL_CancelGPUCommandBuffer(commands);
				throw_error("SDL_BeginGPURenderPass");
			}
			for (; index < end; ++index)
				passes_[index]->record(commands, render_pass);
			SDL_EndGPURenderPass(render_pass);

			// the next render passes draw over this one
			target.load_op = SDL_GPU_LOADOP_LOAD;
			if (with_depth) {
				depth.load_op = SDL_GPU_LOADOP_LOAD;
				depth.cycle = false;
			}
		} while (index < passes_.size());

		if (!SDL_SubmitGPUCommandBuffer(commands)) throw_error("SDL_SubmitGPUCommandBuffer");
	}

	SDL_GPUTexture* renderer::depth_target(Uint32 width, Uint32 height) {
		if (depth_ && depth_width_ == width && depth_height_ == height) return depth_.get();

		SDL_GPUTextureCreateInfo info{};
		info.type = SDL_GPU_TEXTURETYPE_2D;
		info.format = depth_format_;
		info.usage = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET;
		info.width = width;
		info.height = height;
		info.layer_count_or_depth = 1;
		info.num_levels = 1;
		info.sample_count = SDL_GPU_SAMPLECOUNT_1;

		// the old one is released once the GPU is done with it
		depth_ = texture_ptr{device(), SDL_CreateGPUTexture(device(), &info)};
		if (!depth_) throw_error("SDL_CreateGPUTexture");
		depth_width_ = width;
		depth_height_ = height;
		return depth_.get();
	}

	void renderer::wait_idle() { SDL_WaitForGPUIdle(claim_.device()); }

	void renderer::describe(std::vector<app::info_line>& lines) const {
		lines.push_back({.source = "SDL", .label = "Driver", .value = driver_name(SDL_GetGPUDeviceDriver(device()))});
		lines.push_back({.source = "SDL", .label = "VSync", .value = vsync_name(present_mode_)});
	}
}  // namespace pyxel::sdl3::gpu
