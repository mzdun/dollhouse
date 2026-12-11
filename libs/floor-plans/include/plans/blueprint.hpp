// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <memory>
#include <plans/diagnostics.hpp>
#include <plans/floor_plan.hpp>
#include <plans/settings.hpp>
#include <pyxel/io/source_file.hpp>
#include <stdexcept>
#include <string>
#include <vector>

namespace plans {
	// Thrown by read_blueprint() for a project with errors. It carries
	// everything the project was read from, so the caller can show the
	// errors and watch the files to try again once they change.
	class verification_error : public std::runtime_error {
	public:
		using source_files = std::vector<pyxel::io::source_file>;

		verification_error(std::string const& message, source_files sources, plans::diagnostics diagnostics);

		// every file the project read, or looked for and did not find
		source_files const& sources() const noexcept { return state_->sources; }
		// the errors, with any warnings found alongside them
		plans::diagnostics const& diagnostics() const noexcept { return state_->diagnostics; }

	private:
		// shared, so a copy of the exception does not throw
		struct state {
			source_files sources{};
			plans::diagnostics diagnostics{};

			state(source_files sources, plans::diagnostics diagnostics);
		};
		std::shared_ptr<state const> state_{};
	};

	// A project as its files describe it, read and verified, before any
	// wall is placed on the plan: walls are still lines, rooms are still
	// selections of areas and faces name their materials. Building the
	// house from it (cutting the walls and splitting the plan into rooms)
	// is the next step.
	struct blueprint {
		// the title, `north`, `defaults`, sky box and cameras; shares the
		// materials with floor_plan
		plans::settings settings{};
		// the walls, rooms, models and nodes
		loaded_floor_plan floor_plan{};
		// the warnings; a blueprint is never made from a project with
		// errors
		plans::diagnostics diagnostics{};
		// every file the project read, or looked for and did not find, for
		// a watcher to read the project again when one of them changes
		std::vector<pyxel::io::source_file> sources{};
	};

	// Reads the project starting at root_file from the disk, verifies it
	// with verify_project() and reads its materials, settings and floor
	// plan. Throws verification_error when the project has errors; the
	// warnings stay in blueprint::diagnostics.
	blueprint read_blueprint(std::filesystem::path const& root_file);
}  // namespace plans
