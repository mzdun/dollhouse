// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace pyxel::app {
	// A kind of documents the shell of the system opens with an
	// application, by the extension of their files.
	struct file_type {
		// the ProgID: a UUID in braces, which no other application takes
		std::string prog_id{};
		// with the dot, e.g. ".house"
		std::string extension{};
		// what the shell calls the files, e.g. "Dollhouse project"
		std::string description{};
		// empty: the executable running now
		std::filesystem::path executable{};
		// an .ico file; empty: an icon of the executable, see icon_id
		std::filesystem::path icon{};
		// the resource ID of the icon in the executable, used when `icon` is
		// empty; none: the first icon of the executable
		std::optional<int> icon_id{};
	};

	enum class file_type_status {
		// the system has no registry
		unsupported,
		// the ProgID was there already, for every user (an installer)
		machine,
		// the ProgID was there already, for the user running it
		user,
		// it was nowhere, and now it is there for the user running it
		added,
		// it was nowhere, and could not be added
		failed,
	};

	struct file_type_result {
		file_type_status status{file_type_status::unsupported};
		// for `added`: the executable the files open with now
		std::filesystem::path executable{};
		// for `failed`: why
		std::string message{};
	};

	// the key of the classes under HKEY_LOCAL_MACHINE and HKEY_CURRENT_USER
	inline constexpr std::string_view default_classes_key = "Software\\Classes";

	// On Windows: when neither HKEY_LOCAL_MACHINE nor HKEY_CURRENT_USER has
	// the ProgID under `classes`, adds it to HKEY_CURRENT_USER, with the
	// icon and the command opening a file ("<executable>" "%1"), and makes
	// it the one opening the extension, unless the user chose another one
	// in the shell. Elsewhere: unsupported. A test names another `classes`,
	// which the shell is not told about.
	file_type_result register_file_type(file_type const& type, std::string_view classes = default_classes_key);

	enum class file_type_removal {
		// the system has no registry
		unsupported,
		// HKEY_CURRENT_USER had the ProgID, and has it no more
		removed,
		// HKEY_CURRENT_USER had no ProgID to remove
		missing,
		// it could not be removed, or not all of it
		failed,
	};

	struct file_type_removal_result {
		file_type_removal status{file_type_removal::unsupported};
		// HKEY_LOCAL_MACHINE has the ProgID, which an installer put there
		// and which is left alone, so the files still open for every user
		bool machine{false};
		// for `failed`: why
		std::string message{};
	};

	// On Windows: undoes register_file_type() for the user running it,
	// whichever executable it named: removes the ProgID from
	// HKEY_CURRENT_USER, takes it off the "Open with" list of the extension,
	// and off the default of the extension, if it still is the default, then
	// the keys of the extension left empty. HKEY_LOCAL_MACHINE is never
	// changed. Elsewhere: unsupported.
	file_type_removal_result unregister_file_type(file_type const& type,
	                                              std::string_view classes = default_classes_key);
}  // namespace pyxel::app
