// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include "controls.hpp"

namespace house {
	void add_menu_mappings(pyxel::input::bindings& input) {
		using namespace pyxel::input;

		input.add_cmd_mappings(cmd::open_project, modifier::ctrl + key::o);
		input.add_cmd_mappings(cmd::reload, key::f5);
	}
}  // namespace house
