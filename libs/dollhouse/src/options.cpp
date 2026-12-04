// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include "options.hpp"

#include <args/sys.hpp>
#include <format>
#include <plans/root_file.hpp>
#include <pyxel/base/str.hpp>
#include <pyxel/dialogs.hpp>
#include <pyxel/version.hpp>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

ENUM_TRAITS_BEGIN(pyxel::app::gpu_api)
ENUM_TRAITS_NAME(vulkan)
ENUM_TRAITS_NAME(native)
ENUM_TRAITS_END(pyxel::app::gpu_api)

template <>
struct args::converter<std::filesystem::path> {
	static std::filesystem::path value(args::parser&, std::string const& arg, std::string const&) {
		// std::string c-tor uses OS code page, u8string_view c-tor uses UTF-8 characters
		return std::filesystem::path{pyxel::as_u8v(arg)};
	}
};

namespace house {
	options parse_options(::args::args_view const& args, std::string_view app) {
		options result{};

		// the help and the errors below reach the user even without a
		// console (see pyxel/dialogs.hpp)
		pyxel::dialogs::args_hooks hooks{std::string{app}};

		args::null_translator tr{};
		args::parser parser{"Your house, your furniture, in one place", args, &tr};
		parser
		    .custom(
		        [app] {
			        pyxel::dialogs::show_info(app, std::format("dollhouse {}", pyxel::version::ui));
			        args::exit(0);
		        },
		        "version")
		    .help("show the version and exit")
		    .opt();
		parser.custom([&] { ++result.verbose; }, "v", "verbose")
		    .help("show more information: what the backends report and where the camera is, in the GPU Perf panel")
		    .multi()
		    .opt();
		parser.set<std::true_type>(result.register_file_type, "register")
		    .help(
		        "make the .house files open with this executable, unless they are registered already, for this user or "
		        "for all of them (Windows only)")
		    .opt();
		parser.set<std::true_type>(result.unregister_file_type, "unregister")
		    .help("undo --register for this user; a registration for all users stays (Windows only)")
		    .opt();
		parser.arg(result.driver.preferred_api, "driver")
		    .meta("vulkan|native")
		    .help("selects GPU driver preference")
		    .opt();
		parser.arg(result.project_path)
		    .meta("<project>")
		    .help(
		        "open the project from the path: its root file, or the directory of it, with the only .house file, "
		        "or an index.house, index.yaml, index.yml or index.json");

		parser.use_answer_file();
		parser.parse();

		if (result.register_file_type && result.unregister_file_type)
			parser.error("--register and --unregister cannot be used together");

		if (auto& path = result.project_path) {
			auto root = plans::root_file(*path);
			if (!root) parser.error(std::format("{}: {}", pyxel::as_str(path->u8string()), root.error()));
			path = std::move(*root);
		}

		return result;
	}
}  // namespace house
