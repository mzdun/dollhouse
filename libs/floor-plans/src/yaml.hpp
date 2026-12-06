// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <optional>
#include <ryml.hpp>
// the definitions of c4::to_csubstr() and c4::to_substr() for std::string;
// ryml.hpp declares them only
#include <ryml_std.hpp>
#include <string>
#include <string_view>
#include <vector>

namespace plans::yaml {
	// what the error callbacks of rapidyaml throw, as nothing may return
	// from them
	struct failure {
		std::string message{};
		ryml::Location where{};
	};

	// callbacks throwing failure
	ryml::Callbacks callbacks();

	inline std::string_view view(ryml::csubstr text) noexcept { return {text.str, text.len}; }

	// The type of a value, as JSON sees it. A plain scalar of YAML is
	// typed by the core schema of YAML 1.2 (`~`, `null`, `true`, `1`,
	// `1.5e3`, `0x1f`, `.inf`, ...), and a quoted or block scalar is
	// always a string. A number with no fraction is an integer, as JSON
	// Schema counts it.
	enum class kind { null, boolean, integer, number, string, object, array };

	kind kind_of(ryml::ConstNodeRef const& node);

	// the value of a scalar typed as integer or number
	std::optional<double> number(ryml::ConstNodeRef const& node);

	// the value of a scalar typed as boolean
	std::optional<bool> boolean(ryml::ConstNodeRef const& node);

	// the text of a scalar, or nothing for a null, a mapping or a list
	std::optional<std::string> scalar(ryml::ConstNodeRef const& node);

	// the value of `key` in a mapping; invalid for a missing key or
	// another shape
	ryml::ConstNodeRef child(ryml::ConstNodeRef const& node, std::string_view key);

	// the items of a list, or nothing for another shape
	std::vector<ryml::ConstNodeRef> items(ryml::ConstNodeRef const& node);
}  // namespace plans::yaml
