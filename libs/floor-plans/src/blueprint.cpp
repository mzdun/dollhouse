// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <plans/blueprint.hpp>

#include <plans/file_system.hpp>
#include <plans/project.hpp>
#include <plans/verify.hpp>
#include <string>
#include <utility>

using namespace std::literals;

namespace plans {
	verification_error::verification_error(std::string const& message,
	                                       source_files sources,
	                                       plans::diagnostics diagnostics)
	    : std::runtime_error(message), state_{std::make_shared<state>(std::move(sources), std::move(diagnostics))} {}

	verification_error::state::state(source_files sources, plans::diagnostics diagnostics)
	    : sources{std::move(sources)}, diagnostics{std::move(diagnostics)} {}

	blueprint read_blueprint(std::filesystem::path const& root_file) {
		disk_file_system disk{};
		pyxel::io::file_list files{};

		auto project = read_project(plans::recording_file_system{disk, files}, root_file);
		verify_project(project);

		if (project.has_errors()) {
			throw verification_error{"floor plan verification failed"s, std::move(files).take(),
			                         std::move(project.diagnostics)};
		}

		auto materials = plans::read_materials(project);
		auto result = blueprint{
		    .settings = plans::read_settings(project, materials),
		    .diagnostics = std::move(project.diagnostics),
		    .sources = std::move(files).take(),
		};
		result.floor_plan = plans::read_floor_plan(project, std::move(materials));

		return result;
	}
}  // namespace plans
