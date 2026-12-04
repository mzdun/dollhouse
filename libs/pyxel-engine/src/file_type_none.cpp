// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <pyxel/app/file_type.hpp>

// No registry on this system: the desktop environment learns the file types
// from the files an installer puts in place.
namespace pyxel::app {
	file_type_result register_file_type(file_type const&, std::string_view) { return {}; }

	file_type_removal_result unregister_file_type(file_type const&, std::string_view) { return {}; }
}  // namespace pyxel::app
