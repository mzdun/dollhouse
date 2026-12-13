// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gtest/gtest.h>

#include <cstdint>
#include <pyxel/sdl3/gpu/resource.hpp>
#include <utility>
#include <vector>

namespace pyxel::sdl3::gpu::testing {
	namespace {
		struct resource {
			int id{};
		};

		struct release_call {
			SDL_GPUDevice* device{};
			resource* ptr{};

			bool operator==(release_call const&) const noexcept = default;
		};

		std::vector<release_call> released{};

		void release(SDL_GPUDevice* device, resource* ptr) { released.push_back({device, ptr}); }

		using resource_ptr = gpu_ptr<resource, release>;

		// never dereferenced, only passed back to release()
		SDL_GPUDevice* fake_device(std::uintptr_t value) { return reinterpret_cast<SDL_GPUDevice*>(value); }

		class gpu_ptr_test : public ::testing::Test {
		protected:
			void SetUp() override { released.clear(); }
			void TearDown() override { released.clear(); }

			resource first{1};
			resource second{2};
			SDL_GPUDevice* device{fake_device(0x1000)};
			SDL_GPUDevice* other_device{fake_device(0x2000)};
		};
	}  // namespace

	TEST_F(gpu_ptr_test, empty) {
		{
			resource_ptr const ptr;
			EXPECT_FALSE(ptr);
			EXPECT_EQ(ptr.get(), nullptr);
			EXPECT_EQ(ptr.device(), nullptr);
		}
		EXPECT_TRUE(released.empty());
	}

	TEST_F(gpu_ptr_test, released_through_its_device) {
		{
			resource_ptr const ptr{device, &first};
			EXPECT_TRUE(ptr);
			EXPECT_EQ(ptr.get(), &first);
			EXPECT_EQ(ptr.device(), device);
			EXPECT_TRUE(released.empty());
		}
		EXPECT_EQ(released, (std::vector<release_call>{{device, &first}}));
	}

	TEST_F(gpu_ptr_test, reset_releases_once) {
		resource_ptr ptr{device, &first};
		ptr.reset();
		EXPECT_FALSE(ptr);
		EXPECT_EQ(ptr.device(), nullptr);
		ptr.reset();
		EXPECT_EQ(released, (std::vector<release_call>{{device, &first}}));
	}

	TEST_F(gpu_ptr_test, a_device_without_a_resource_is_not_released) {
		{
			resource_ptr const ptr{device, nullptr};
			EXPECT_FALSE(ptr);
		}
		EXPECT_TRUE(released.empty());
	}

	TEST_F(gpu_ptr_test, move_constructed) {
		resource_ptr source{device, &first};
		resource_ptr const target{std::move(source)};
		EXPECT_FALSE(source);  // NOLINT(bugprone-use-after-move)
		EXPECT_EQ(source.device(), nullptr);
		EXPECT_EQ(target.get(), &first);
		EXPECT_EQ(target.device(), device);
		EXPECT_TRUE(released.empty());
	}

	TEST_F(gpu_ptr_test, move_assigned_releases_the_old_one) {
		resource_ptr target{device, &first};
		resource_ptr source{other_device, &second};
		target = std::move(source);
		EXPECT_EQ(released, (std::vector<release_call>{{device, &first}}));
		EXPECT_FALSE(source);  // NOLINT(bugprone-use-after-move)
		EXPECT_EQ(target.get(), &second);
		EXPECT_EQ(target.device(), other_device);

		target.reset();
		EXPECT_EQ(released, (std::vector<release_call>{{device, &first}, {other_device, &second}}));
	}

	TEST_F(gpu_ptr_test, move_assigned_to_itself) {
		resource_ptr ptr{device, &first};
		auto& same = ptr;
		ptr = std::move(same);
		EXPECT_EQ(ptr.get(), &first);
		EXPECT_EQ(ptr.device(), device);
		EXPECT_TRUE(released.empty());
	}
}  // namespace pyxel::sdl3::gpu::testing
