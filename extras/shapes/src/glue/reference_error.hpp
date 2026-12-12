// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <format>
#include <optional>
#include <string>
#include <string_view>

// The message of the ReferenceError raised in place of pybind11's ValueError
// about a disowned instance; free of Python, so the C++ tests can check it.
namespace shapes::glue {
	namespace gone {
		constexpr std::string_view missing_value = "Missing value for wrapped C++ type `";
		constexpr std::string_view disowned = "`: Python instance was disowned.";

		struct message {
			std::string_view cpp_type;
			std::string_view text;
		};

		constexpr message messages[] = {
		    {"pyxel::gfx::group", "this `group` is gone: the groups of a model live until its model function returns"},
		    {"pyxel::gfx::sink", "this `sink` is gone: a sink lives until the `output` call it was given to returns"},
		    {"pyxel::gfx::sized",
		     "this object is gone: it was added to a group, and the groups of a model live until the model is built"},
		    {"pyxel::gfx::object",
		     "this object is gone: it was added to a group, and the groups of a model live until the model is built"},
		};
	}  // namespace gone

	// The message for the ValueError of pybind11 saying `what`, if it is about
	// a disowned instance; nothing for any other ValueError. A type without a
	// message of its own is named as pybind11 names it.
	inline std::optional<std::string> reference_error_message(std::string_view what) {
		if (what.size() < gone::missing_value.size() + gone::disowned.size() ||
		    !what.starts_with(gone::missing_value) || !what.ends_with(gone::disowned)) {
			return std::nullopt;
		}

		auto const cpp_type =
		    what.substr(gone::missing_value.size(), what.size() - gone::missing_value.size() - gone::disowned.size());
		for (auto const& [type, text] : gone::messages) {
			if (type == cpp_type) return std::string{text};
		}
		return std::format("this `{}` is gone", cpp_type);
	}
}  // namespace shapes::glue
