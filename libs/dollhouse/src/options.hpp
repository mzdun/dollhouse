// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <args/parser.hpp>
#include <filesystem>
#include <optional>
#include <pyxel/app/driver.hpp>
#include <string_view>

namespace house {
	struct options {
		// the root file of the project (see plans::root_file()): absolute
		// and normalized
		std::optional<std::filesystem::path> project_path{};
		pyxel::app::driver_hints driver{};
		unsigned verbose{0};
		// --register: make the shell open the .house files with this
		// executable, unless an installer or an earlier run did
		bool register_file_type{false};
		// --unregister: undo --register for this user; an installer's
		// registration for all users stays
		bool unregister_file_type{false};
	};

	// Reads the command line. Ends the process on --help, on --version and
	// on an error, such as a project path, which has no root file; on
	// Windows, says so in a dialog box, titled with the name of the app.
	options parse_options(::args::args_view const& args, std::string_view app);
}  // namespace house
