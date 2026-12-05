// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <functional>
#include <map>
#include <optional>
#include <plans/project.hpp>
#include <plans/values.hpp>
#include <pyxel/math/glm.hpp>
#include <string>
#include <string_view>
#include <vector>

#include "yaml.hpp"

// The readers of the values of a project, as lenient as read_settings()
// and the others promise: a value of another shape than the JSON Schema
// allows comes back as nothing.
namespace plans::read {
	using yaml::child;
	using yaml::items;

	bool is_number(ryml::ConstNodeRef const& node);
	std::optional<double> number(ryml::ConstNodeRef const& node);
	// a number in [min, max]
	std::optional<double> number_in(ryml::ConstNodeRef const& node, double min, double max);
	std::optional<double> positive(ryml::ConstNodeRef const& node);
	std::optional<double> not_negative(ryml::ConstNodeRef const& node);
	std::optional<bool> boolean(ryml::ConstNodeRef const& node);
	std::optional<std::string> text(ryml::ConstNodeRef const& node);
	// a `name` of the JSON Schema: a string, not empty
	std::optional<std::string> name(ryml::ConstNodeRef const& node);
	// a `nodeName`: a name without a `/`
	std::optional<std::string> node_name(ryml::ConstNodeRef const& node);
	// a list of names
	std::optional<std::vector<std::string>> names(ryml::ConstNodeRef const& node);

	// `[<x>, <y>]` of plain numbers, for the transforms
	std::optional<glm::dvec2> point(ryml::ConstNodeRef const& node);
	// `[<x>, <y>]` on the plan
	std::optional<point_2d> point_in_cm(ryml::ConstNodeRef const& node);
	// `[<width>, <height>]`, both larger than zero
	std::optional<size_2d> size_in_cm(ryml::ConstNodeRef const& node);
	std::optional<plans::color> color(ryml::ConstNodeRef const& node);
	// a `path`, against the directory of `file`
	std::optional<resource> path(source_file const& file, ryml::ConstNodeRef const& node);

	// a strip, without `none`, which comes back as nothing
	std::optional<strip> strip_of(ryml::ConstNodeRef const& node);
	// a strip, `none` or nothing given
	strip_override strip_override_of(ryml::ConstNodeRef const& node);
	face_materials face_materials_of(ryml::ConstNodeRef const& node);

	// a single value of the combined project
	std::optional<entry> find(std::map<std::string, entry, std::less<>> const& section, std::string_view key);
}  // namespace plans::read
