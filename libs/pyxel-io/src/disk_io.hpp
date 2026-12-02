// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <assimp/DefaultIOSystem.h>
#include <filesystem>
#include <pyxel/base/str.hpp>
#include <system_error>

namespace pyxel::io {
	// The default file system of Assimp, with a working Exists(): the one
	// of Assimp 5.4.3 reads the result of a failed stat() on POSIX, so a
	// missing file may "exist". Use it wherever Assimp would use its own.
	class disk_io_system final : public Assimp::DefaultIOSystem {
	public:
		bool Exists(char const* file) const override {
			if (!file || !*file) return false;
			std::error_code ec{};
			return std::filesystem::is_regular_file(std::filesystem::path{as_u8v(file)}, ec);
		}
	};
}  // namespace pyxel::io
