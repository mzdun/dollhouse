// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <SDL3/SDL_gpu.h>
#include <utility>

namespace pyxel::sdl3::gpu {
	// A GPU resource, released through its device (SDL_ReleaseGPU*(device,
	// ptr)), so the handle keeps the device next to the pointer (see
	// Handles in docs/ui-framework-analysis.md). SDL defers the release
	// until the GPU is done with the resource, so a handle may be dropped
	// while a command buffer using it is still in flight; the device has to
	// outlive the handle.
	template <typename T, auto Release>
	class gpu_ptr {
	public:
		gpu_ptr() = default;
		gpu_ptr(SDL_GPUDevice* device, T* ptr) noexcept : device_{device}, ptr_{ptr} {}
		~gpu_ptr() { reset(); }

		gpu_ptr(gpu_ptr&& other) noexcept
		    : device_{std::exchange(other.device_, nullptr)}, ptr_{std::exchange(other.ptr_, nullptr)} {}
		gpu_ptr& operator=(gpu_ptr&& other) noexcept {
			if (this != &other) {
				reset();
				device_ = std::exchange(other.device_, nullptr);
				ptr_ = std::exchange(other.ptr_, nullptr);
			}
			return *this;
		}
		gpu_ptr(gpu_ptr const&) = delete;
		gpu_ptr& operator=(gpu_ptr const&) = delete;

		T* get() const noexcept { return ptr_; }
		SDL_GPUDevice* device() const noexcept { return device_; }
		explicit operator bool() const noexcept { return ptr_ != nullptr; }

		void reset() noexcept {
			if (auto* ptr = std::exchange(ptr_, nullptr)) Release(device_, ptr);
			device_ = nullptr;
		}

	private:
		SDL_GPUDevice* device_{nullptr};
		T* ptr_{nullptr};
	};

	// GCOV_EXCL_START -- the releases of SDL need a device, which the tests do
	// not have; gpu_ptr itself is tested with a release of their own
	using buffer_ptr = gpu_ptr<SDL_GPUBuffer, SDL_ReleaseGPUBuffer>;
	using transfer_buffer_ptr = gpu_ptr<SDL_GPUTransferBuffer, SDL_ReleaseGPUTransferBuffer>;
	using texture_ptr = gpu_ptr<SDL_GPUTexture, SDL_ReleaseGPUTexture>;
	using sampler_ptr = gpu_ptr<SDL_GPUSampler, SDL_ReleaseGPUSampler>;
	using shader_ptr = gpu_ptr<SDL_GPUShader, SDL_ReleaseGPUShader>;
	using graphics_pipeline_ptr = gpu_ptr<SDL_GPUGraphicsPipeline, SDL_ReleaseGPUGraphicsPipeline>;
	// GCOV_EXCL_STOP
}  // namespace pyxel::sdl3::gpu
