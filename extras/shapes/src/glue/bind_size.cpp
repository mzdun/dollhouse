// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <pybind11/operators.h>
#include <pybind11/stl.h>
#include <format>
#include <optional>
#include <pyxel/gfx.hpp>
#include <shapes/glue/glue.hpp>
#include "finite.hpp"
#include "length.hpp"

namespace shapes::glue {
	using pyxel::gfx::axis;
	using pyxel::gfx::length;
	using pyxel::gfx::offset;
	using pyxel::gfx::size;

	void bind_size(py::module_& m) {
		auto cls =
		    py::class_<size>(m, "size",  // GCOV_EXCL_LINE
		                     "Dimensions of a box; `width` runs along the x axis, `height` along y and "
		                     "`depth` along z.")
		        .def(py::init([](length width, length height, length depth) { return size{width, height, depth}; }),
		             "width"_a = length{}, "height"_a = length{}, "depth"_a = length{})
		        .def_readwrite("width", &size::width)
		        .def_readwrite("height", &size::height)
		        .def_readwrite("depth", &size::depth)

		        .def_static("cube", &size::cube, "edge"_a, "Box with all three dimensions equal to `edge`.")
		        .def_static("from_corners", &size::from_corners, "min"_a, "max"_a,
		                    "Box spanned between two corners; negative, if `max` lies below `min`.")

		        .def(
		            "replace",
		            [](size const& self, std::optional<length> width, std::optional<length> height,  // GCOV_EXCL_LINE
		               std::optional<length> depth) {
			            return self.replace({.width = width, .height = height, .depth = depth});
		            },
		            py::kw_only(), "width"_a = py::none(), "height"_a = py::none(), "depth"_a = py::none(),
		            "Copy of this size, with the given dimensions replaced.")
		        .def(
		            "scaled",
		            [](size const& self, std::optional<double> x, std::optional<double> y,  // GCOV_EXCL_LINE
		               std::optional<double> z) {
			            return checked(self.scaled({.x = finite(x, "size.scaled: x"),
			                                        .y = finite(y, "size.scaled: y"),
			                                        .z = finite(z, "size.scaled: z")}),
			                           "size");
		            },
		            py::kw_only(), "x"_a = py::none(), "y"_a = py::none(), "z"_a = py::none(),
		            "Copy of this size, scaled along the given axes; the missing factors are 1.")
		        .def(
		            "inflate",
		            [](size const& self, std::optional<length> dx, std::optional<length> dy,  // GCOV_EXCL_LINE
		               std::optional<length> dz) {
			            // separate def from calls
			            return self.inflate({.x = dx, .y = dy, .z = dz});
		            },
		            py::kw_only(), "dx"_a = py::none(), "dy"_a = py::none(), "dz"_a = py::none(),
		            "Copy of this size, with `dx` added to the width, `dy` to the height and `dz` to the depth; the "
		            "missing ones are zero, the negative ones shrink.")
		        .def("volume", &size::volume, "Volume of the box.")
		        .def("footprint", &size::footprint, "Area covered on the ground (width by depth).")
		        .def("center", &size::center, "Middle of a box with its minimal corner at origin.")
		        .def("to_offset", &size::to_offset,
		             "Offset to the opposite corner of a box with its minimal corner at origin.")

		        .def("__getitem__",
		             [](size const& self, axis a) {  // GCOV_EXCL_LINE
			             return self[a];
		             })
		        .def("__setitem__",
		             [](size& self, axis a, length value) {  // GCOV_EXCL_LINE
			             self[a] = value;
		             })  // GCOV_EXCL_LINE

		        .def(py::self == py::self)

		        .def("__repr__",
		             [](size const& self) {  // GCOV_EXCL_LINE
			             return std::format("size(width={}, height={}, depth={})", length_repr(self.width),
			                                length_repr(self.height), length_repr(self.depth));
		             })
		        .def("__str__", [](size const& self) {  // GCOV_EXCL_LINE
			        return std::format("{}", dyn(self));
		        });
		def_checked_sums<size>(cls, "size", true);
		def_checked_scaling<size>(cls, "size", true);
		// the opposite corner of a box placed at the offset
		cls.def(
		       "__add__",
		       [](size const& self, offset const& at) {  // GCOV_EXCL_LINE
			       return checked(self + at, "offset");
		       },
		       py::is_operator())  // GCOV_EXCL_LINE
		    .def(
		        "__radd__",
		        [](size const& self, offset const& at) {  // GCOV_EXCL_LINE
			        return checked(at + self, "offset");
		        },
		        py::is_operator());  // GCOV_EXCL_LINE
	}
}  // namespace shapes::glue
