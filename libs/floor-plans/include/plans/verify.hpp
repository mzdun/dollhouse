// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <plans/project.hpp>

namespace plans {
	// Checks a project read by read_project() for the errors of the
	// Summary of error handling in plans-schema.md found from the project
	// files alone:
	//
	// - every file against schemas/house.schema.json, read once even if
	//   included more than once,
	// - `version`, `wall-width` and `wall-height` given by no file,
	// - two nodes or openings with the same name,
	// - a missing wall in `from`, `touches`, `avoids` or `faces`, a
	//   missing room in a top-level node or a camera, a missing model in a
	//   node or an opening, and a missing node in a wiring,
	// - walls starting from one another in a cycle,
	// - `measurement` or `side` of a wall parallel to the wall it starts
	//   from.
	//
	// The checks needing the walls placed on the plan come with the
	// placement. A room without a name gives a warning. Everything found
	// is added to the diagnostics of the project.
	void verify_project(project& project);
}  // namespace plans
