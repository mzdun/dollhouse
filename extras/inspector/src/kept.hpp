// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <chrono>
#include <optional>
#include <pyxel/app/settings.hpp>
#include <pyxel/gfx/interactions.hpp>
#include <pyxel/math/glm.hpp>
#include <pyxel/scene.hpp>
#include <string>
#include <string_view>
#include <vector>

namespace inspector {
	// where the orbit was (see pyxel::orbit::look())
	struct kept_camera {
		glm::vec3 origin{};
		float distance{};
		float yaw{};
		float pitch{};
	};

	// the value of a slot of an active object, by their names
	struct kept_slot {
		std::string object{};
		std::string slot{};
		pyxel::gfx::interactions::slot_type type{};
		pyxel::gfx::interactions::slot_value value{};
	};

	// What Inspector keeps of a model between runs, under its path in
	// `[models]`:
	//
	//     E:\models\lamp.glb
	//         written = <yyyy-mm-dd>
	//         camera = <origin x y z> <distance> <yaw> <pitch>
	//         sun = <yaw> <pitch>
	//         studio = <yaw>
	//         exposure = <stops>
	//         background = <stops>
	//         tone-map = none|neutral|aces|reinhard
	//         slot = <object> <slot> <type> <value...>
	//
	// The angles of the camera are in radians, of the sun and the studio in
	// degrees. A
	// line, which cannot be read, is left out. `written` is the day of the
	// last write of the entry, in UTC; an entry not written for `kept_for`
	// is dropped (see expired()).
	struct kept_model {
		static constexpr std::chrono::months kept_for{6};

		std::optional<std::chrono::sys_days> written{};
		std::optional<kept_camera> camera{};
		std::optional<float> sun_yaw{};
		std::optional<float> sun_pitch{};
		std::optional<int> studio_yaw{};
		std::optional<float> exposure{};
		std::optional<float> background{};
		std::optional<pyxel::tone_map> tone{};
		std::vector<kept_slot> slots{};

		static kept_model read(pyxel::app::setting const& entry);
		// the lines under the path
		std::vector<pyxel::app::setting> lines() const;

		// the entry was last written more than `kept_for` before today,
		// or it does not tell when
		static bool expired(pyxel::app::setting const& entry, std::chrono::sys_days today);
		// in UTC
		static std::chrono::sys_days today();
	};

	inline constexpr std::string_view models_section = "models";
	inline constexpr std::string_view options_section = "options";
}  // namespace inspector
