// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <pybind11/pybind11.h>
#include <pyxel/version.hpp>
#include <shapes/glue/glue.hpp>
#include <string>
#include "glue/lifetime.hpp"

namespace py = pybind11;

namespace {
	// The description of the build of the module (see
	// .flow/cmake/variant.cmake), from the file next to the binary, the way
	// CMake, the packages and `flow dyn-install` put it there:
	// `__init__.variant.json` in the package directory, or
	// `shapes.variant.json` next to a module installed as a single file.
	// None, if there is no such file, or it does not read.
	py::object variant_of(py::module_ const& m) {
		// set by the import system before the module runs (multi-phase
		// initialization), but not by every embedding of the interpreter
		if (!py::hasattr(m, "__file__")) return py::none();
		try {
			auto const binary = py::module_::import("pathlib").attr("Path")(m.attr("__file__"));
			auto const package = binary.attr("name").cast<std::string>().starts_with("__init__.");
			auto const path =
			    binary.attr("parent").attr("__truediv__")(package ? "__init__.variant.json" : "shapes.variant.json");
			if (!path.attr("is_file")().cast<bool>()) return py::none();
			return py::module_::import("json").attr("loads")(path.attr("read_text")(py::arg("encoding") = "UTF-8"));
		} catch (py::error_already_set const&) {
			return py::none();
		}
	}
}  // namespace

// The module keeps global state (the libraries, the scopes of the sinks)
// without locks, and relies on the GIL to serialize the calls; a free-threaded
// interpreter turns the GIL on, when importing it, unless the build opts in
// with DOLLHOUSE_FREE_THREADED (see extras/shapes/CMakeLists.txt).
PYBIND11_MODULE(shapes, m, py::mod_gil_not_used(SHAPES_FREE_THREADED != 0)) {
	m.doc() = "Python bindings for building 3D models from scripts";
	m.attr("__version__") = pyxel::version::ui;
	m.attr("__variant__") = variant_of(m);

	shapes::glue::bind_lifetime(m);

	shapes::glue::bind_rng(m);
	shapes::glue::bind_length(m);
	shapes::glue::bind_area(m);
	shapes::glue::bind_volume(m);
	shapes::glue::bind_angle(m);
	shapes::glue::bind_axis(m);
	shapes::glue::bind_dmat4(m);
	shapes::glue::bind_offset(m);
	shapes::glue::bind_dmat4_ops(m);
	shapes::glue::bind_size(m);
	shapes::glue::bind_color(m);
	shapes::glue::bind_light(m);
	shapes::glue::bind_solid(m);
	shapes::glue::bind_sink(m);
	shapes::glue::bind_object(m);
	shapes::glue::bind_interactions(m);
	shapes::glue::bind_group(m);
	shapes::glue::bind_library(m);
	shapes::glue::bind_main(m);
}
