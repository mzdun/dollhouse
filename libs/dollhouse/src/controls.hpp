// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <pyxel/input/bindings.hpp>

namespace house {
	namespace cmd {
		using pyxel::input::action_command;

		inline constexpr action_command open_project{"open-project"};
		inline constexpr action_command reload{"reload"};
	}  // namespace cmd

	// the shortcuts of the menu: Ctrl+O to open a project, F5 to reload it
	void add_menu_mappings(pyxel::input::bindings& input);
}  // namespace house
