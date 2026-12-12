// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gtest/gtest.h>
#include <format>
#include <glue/reference_error.hpp>
#include <string>
#include <string_view>

// The ReferenceError raised in place of pybind11's ValueError about a
// disowned instance; tests/python/test_ownership.py sees the known types
// from Python.

namespace shapes::glue::testing {
	namespace {
		std::string disowned(std::string_view cpp_type) {
			return std::format("Missing value for wrapped C++ type `{}`: Python instance was disowned.", cpp_type);
		}
	}  // namespace

	TEST(reference_error_message, names_the_known_types) {
		EXPECT_EQ(reference_error_message(disowned("pyxel::gfx::group")),
		          "this `group` is gone: the groups of a model live until its model function returns");
		EXPECT_EQ(reference_error_message(disowned("pyxel::gfx::sink")),
		          "this `sink` is gone: a sink lives until the `output` call it was given to returns");
		EXPECT_EQ(
		    reference_error_message(disowned("pyxel::gfx::sized")),
		    "this object is gone: it was added to a group, and the groups of a model live until the model is built");
		EXPECT_EQ(
		    reference_error_message(disowned("pyxel::gfx::object")),
		    "this object is gone: it was added to a group, and the groups of a model live until the model is built");
	}

	TEST(reference_error_message, names_any_other_type_as_it_is) {
		EXPECT_EQ(reference_error_message(disowned("pyxel::gfx::light")), "this `pyxel::gfx::light` is gone");
		// a name, which only starts like a known one
		EXPECT_EQ(reference_error_message(disowned("pyxel::gfx::groups")), "this `pyxel::gfx::groups` is gone");
		EXPECT_EQ(reference_error_message(disowned("")), "this `` is gone");
	}

	TEST(reference_error_message, leaves_other_value_errors_alone) {
		EXPECT_FALSE(reference_error_message(""));
		EXPECT_FALSE(reference_error_message("Missing value for wrapped C++ type `"));
		EXPECT_FALSE(reference_error_message("Missing value for wrapped C++ type `pyxel::gfx::group`"));
		EXPECT_FALSE(reference_error_message("`pyxel::gfx::group`: Python instance was disowned."));
		EXPECT_FALSE(reference_error_message("could not convert string to float: 'abc'"));
	}
}  // namespace shapes::glue::testing
