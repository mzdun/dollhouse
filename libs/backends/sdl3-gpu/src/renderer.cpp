// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <algorithm>
#include <format>
#include <initializer_list>
#include <pyxel/sdl3/gpu/renderer.hpp>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

using namespace std::literals;

namespace pyxel::sdl3::gpu {
	// GCOV_EXCL_START -- nothing in here runs without an SDL_GPUDevice, and the
	// tests have none: the CI runners have no GPU to make one with
	namespace {
		// the fastest present mode without the VSync; VSYNC itself, if the
		// window has none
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

		SDL_GPUTextureFormat best_scene_format(SDL_GPUDevice* device) {
			for (auto const format :
			     {SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT, SDL_GPU_TEXTUREFORMAT_R32G32B32A32_FLOAT}) {
				if (SDL_GPUTextureSupportsFormat(device, format, SDL_GPU_TEXTURETYPE_2D,
				                                 SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER))
					return format;
			}
			throw std::runtime_error{"the GPU cannot draw into a floating-point texture"};
		}

		texture_ptr create_target(SDL_GPUDevice* device,
		                          SDL_GPUTextureFormat format,
		                          SDL_GPUTextureUsageFlags usage,
		                          Uint32 width,
		                          Uint32 height) {
			SDL_GPUTextureCreateInfo info{};
			info.type = SDL_GPU_TEXTURETYPE_2D;
			info.format = format;
			info.usage = usage;
			info.width = width;
			info.height = height;
			info.layer_count_or_depth = 1;
			info.num_levels = 1;
			info.sample_count = SDL_GPU_SAMPLECOUNT_1;

			texture_ptr result{device, SDL_CreateGPUTexture(device, &info)};
			if (!result) throw_error("SDL_CreateGPUTexture");
			return result;
		}

		std::string driver_name(char const* driver) {
			auto const name = driver ? driver : "unknown"sv;
			if (name == "vulkan"sv) return "Vulkan"s;
			if (name == "direct3d12"sv) return "Direct3D 12"s;
			if (name == "metal"sv) return "Metal"s;
			return std::string{name};
		}

		SDL_GPUSwapchainComposition composition_of(app::output_mode mode) noexcept {
			switch (mode) {
				case app::output_mode::hdr_linear:
					return SDL_GPU_SWAPCHAINCOMPOSITION_HDR_EXTENDED_LINEAR;
				case app::output_mode::hdr10:
					return SDL_GPU_SWAPCHAINCOMPOSITION_HDR10_ST2084;
				default:
					break;
			}
			return SDL_GPU_SWAPCHAINCOMPOSITION_SDR;
		}

		std::vector<app::output_mode> supported_outputs(SDL_GPUDevice* device, SDL_Window* window) {
			std::vector<app::output_mode> result{app::output_mode::sdr};
			for (auto const mode : {app::output_mode::hdr_linear, app::output_mode::hdr10}) {
				if (SDL_WindowSupportsGPUSwapchainComposition(device, window, composition_of(mode)))
					result.push_back(mode);
			}
			return result;
		}

		std::string output_name(app::output_mode mode) {
			switch (mode) {
				case app::output_mode::sdr:
					return "SDR"s;
				case app::output_mode::hdr_linear:
					return "HDR (scRGB)"s;
				case app::output_mode::hdr10:
					return "HDR10"s;
			}
			return "unknown"s;
		}

		// scRGB: 1 is 80 nits
		constexpr float scrgb_nits = 80.0f;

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

	renderer::renderer(SDL_GPUDevice* device, sdl3::window const& window)
	    : claim_{device, window.native()}
	    , no_vsync_mode_{best_present_mode(device, window.native())}
	    , outputs_{supported_outputs(device, window.native())}
	    , depth_format_{best_depth_format(device)}
	    , depth_readable_{SDL_GPUTextureSupportsFormat(
	          device,
	          depth_format_,
	          SDL_GPU_TEXTURETYPE_2D,
	          SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER)}
	    , scene_format_{best_scene_format(device)} {
		if (!SDL_SetGPUSwapchainParameters(device, window.native(), composition(), present_mode_))
			throw_error("SDL_SetGPUSwapchainParameters");
		ui_format_ = swapchain_format();
	}

	renderer::~renderer() = default;

	SDL_GPUTextureFormat renderer::swapchain_format() const noexcept {
		return SDL_GetGPUSwapchainTextureFormat(claim_.device(), claim_.window());
	}

	SDL_GPUSwapchainComposition renderer::composition() const noexcept { return composition_of(output_); }

	void renderer::set_output(app::output_mode mode) {
		wanted_output_ = std::ranges::find(outputs_, mode) == outputs_.end() ? app::output_mode::sdr : mode;
	}

	app::hdr_levels renderer::display_levels() const noexcept {
		auto const properties = SDL_GetWindowProperties(claim_.window());
		// in scRGB; 1 and 1, when the display has no HDR, or SDL cannot tell
		auto const white = SDL_GetFloatProperty(properties, SDL_PROP_WINDOW_SDR_WHITE_LEVEL_FLOAT, 1.0f);
		auto const headroom = SDL_GetFloatProperty(properties, SDL_PROP_WINDOW_HDR_HEADROOM_FLOAT, 1.0f);
		auto const paper_white = std::max(white, 0.01f) * scrgb_nits;
		return {.paper_white = paper_white, .peak = paper_white * std::max(headroom, 1.0f)};
	}

	app::hdr_levels renderer::levels() const noexcept {
		auto result = levels_ ? *levels_ : display_levels();
		result.paper_white = std::max(result.paper_white, 1.0f);
		result.peak = std::max(result.peak, result.paper_white);
		return result;
	}

	void renderer::apply_swapchain() {
		if (wanted_mode_ == present_mode_ && wanted_output_ == output_) return;
		// not with a swapchain texture acquired, so before the command
		// buffer of the frame
		if (!SDL_SetGPUSwapchainParameters(device(), claim_.window(), composition_of(wanted_output_), wanted_mode_))
			throw_error("SDL_SetGPUSwapchainParameters");
		present_mode_ = wanted_mode_;
		if (output_ != wanted_output_) {
			output_ = wanted_output_;
			// in the format of the old swapchain; released once the GPU is
			// done with it
			display_.reset();
		}
		++revision_;
	}

	void renderer::set_frames_in_flight(unsigned count) {
		wanted_frames_ = std::clamp(count, min_frames_in_flight, max_frames_in_flight);
	}

	void renderer::apply_frames_in_flight() {
		if (wanted_frames_ == frames_in_flight_) return;
		if (!SDL_SetGPUAllowedFramesInFlight(device(), wanted_frames_)) throw_error("SDL_SetGPUAllowedFramesInFlight");
		frames_in_flight_ = wanted_frames_;
	}

	void renderer::render() {
		apply_swapchain();
		apply_frames_in_flight();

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

		// the size first, so prepare() knows it; the targets after it, as
		// prepare() may change where the passes draw into
		resize_targets(width, height);
		for (auto* next : passes_)
			next->prepare(commands);

		auto const uses = [this](pass_target target) {
			return std::ranges::any_of(passes_, [target](pass const* next) { return next->draws_into() == target; });
		};
		auto const uses_scene = uses(pass_target::scene);
		auto const uses_display = uses(pass_target::display);
		auto const uses_ui = uses(pass_target::ui);
		make_targets(uses_scene, uses_display, uses_ui);
		scene_texture_ = uses_scene ? scene_.get() : nullptr;
		depth_texture_ = uses_scene && depth_readable_ ? depth_.get() : nullptr;
		display_texture_ = uses_display ? display_.get() : nullptr;
		ui_texture_ = uses_ui ? ui_.get() : nullptr;

		SDL_GPUColorTargetInfo screen{};
		screen.texture = swapchain;
		// the clear color is in sRGB, which an HDR output does not take as
		// it is; black is black in every one of them
		screen.clear_color = output_ == app::output_mode::sdr ? clear_color : SDL_FColor{0.0f, 0.0f, 0.0f, 1.0f};
		screen.load_op = SDL_GPU_LOADOP_CLEAR;
		screen.store_op = SDL_GPU_STOREOP_STORE;

		SDL_GPUColorTargetInfo scene{};
		scene.texture = scene_.get();
		// nothing drawn yet, and all of the background showing
		scene.clear_color = {0.0f, 0.0f, 0.0f, 1.0f};
		scene.load_op = SDL_GPU_LOADOP_CLEAR;
		scene.store_op = SDL_GPU_STOREOP_STORE;

		SDL_GPUDepthStencilTargetInfo depth{};
		depth.texture = depth_.get();
		depth.clear_depth = 1.0f;
		depth.load_op = SDL_GPU_LOADOP_CLEAR;
		depth.store_op = SDL_GPU_STOREOP_STORE;
		depth.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
		depth.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;

		SDL_GPUColorTargetInfo display{};
		display.texture = display_.get();
		// the passes drawing here write no alpha, so it stays opaque
		display.clear_color = {0.0f, 0.0f, 0.0f, 1.0f};
		display.load_op = SDL_GPU_LOADOP_CLEAR;
		display.store_op = SDL_GPU_STOREOP_STORE;

		SDL_GPUColorTargetInfo ui{};
		ui.texture = ui_.get();
		// nothing over the screen, where the UI draws nothing
		ui.clear_color = {0.0f, 0.0f, 0.0f, 0.0f};
		ui.load_op = SDL_GPU_LOADOP_CLEAR;
		ui.store_op = SDL_GPU_STOREOP_STORE;

		// the last frame's targets are not needed, so SDL may hand out other
		// textures instead of waiting for the GPU to be done with these
		scene.cycle = true;
		depth.cycle = true;
		display.cycle = true;
		ui.cycle = true;

		// one render pass for each run of passes agreeing on draws_into();
		// with no passes, one empty pass still clears the swapchain
		size_t index = 0;
		do {
			auto const into = index < passes_.size() ? passes_[index]->draws_into() : pass_target::screen;
			auto end = index;
			while (end < passes_.size() && passes_[end]->draws_into() == into)
				++end;

			if (into == pass_target::own) {
				for (; index < end; ++index)
					passes_[index]->record_passes(commands);
				continue;
			}

			auto const to_scene = into == pass_target::scene;
			auto& color = to_scene                       ? scene
			              : into == pass_target::display ? display
			              : into == pass_target::ui      ? ui
			                                             : screen;
			SDL_GPURenderPass* render_pass = SDL_BeginGPURenderPass(commands, &color, 1, to_scene ? &depth : nullptr);
			if (!render_pass) {
				SDL_CancelGPUCommandBuffer(commands);
				throw_error("SDL_BeginGPURenderPass");
			}
			for (; index < end; ++index)
				passes_[index]->record(commands, render_pass);
			SDL_EndGPURenderPass(render_pass);

			// the next render passes draw over this one
			color.load_op = SDL_GPU_LOADOP_LOAD;
			color.cycle = false;
			if (to_scene) {
				depth.load_op = SDL_GPU_LOADOP_LOAD;
				depth.cycle = false;
			}
		} while (index < passes_.size());

		scene_texture_ = nullptr;
		depth_texture_ = nullptr;
		display_texture_ = nullptr;
		ui_texture_ = nullptr;
		if (!SDL_SubmitGPUCommandBuffer(commands)) throw_error("SDL_SubmitGPUCommandBuffer");
	}

	void renderer::resize_targets(Uint32 width, Uint32 height) {
		if (targets_width_ == width && targets_height_ == height) return;
		// the old ones are released once the GPU is done with them
		scene_.reset();
		depth_.reset();
		display_.reset();
		ui_.reset();
		targets_width_ = width;
		targets_height_ = height;
	}

	void renderer::make_targets(bool scene, bool display, bool ui) {
		auto const width = targets_width_;
		auto const height = targets_height_;
		if (scene && !scene_) {
			scene_ = create_target(device(), scene_format_,
			                       SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER, width, height);
			auto const depth_usage = depth_readable_
			                             ? SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER
			                             : SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET;
			depth_ = create_target(device(), depth_format_, depth_usage, width, height);
		}

		if (display && !display_) {
			display_ = create_target(device(), swapchain_format(),
			                         SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER, width, height);
		}

		if (ui && !ui_) {
			ui_ = create_target(device(), ui_format_, SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER,
			                    width, height);
		}
	}

	void renderer::wait_idle() { SDL_WaitForGPUIdle(claim_.device()); }

	void renderer::describe(std::vector<app::info_line>& lines) const {
		lines.push_back({.source = "SDL", .label = "Driver", .value = driver_name(SDL_GetGPUDeviceDriver(device()))});
		lines.push_back({.source = "SDL", .label = "VSync", .value = vsync_name(present_mode_)});
		lines.push_back({.source = "SDL", .label = "Output", .value = output_name(output_)});
		if (output_ != app::output_mode::sdr) {
			auto const [paper_white, peak] = levels();
			lines.push_back(
			    {.source = "SDL", .label = "Levels", .value = std::format("{:.0f} / {:.0f} nits", paper_white, peak)});
		}
	}
	// GCOV_EXCL_STOP
}  // namespace pyxel::sdl3::gpu
