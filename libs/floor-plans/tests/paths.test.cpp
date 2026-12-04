// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gtest/gtest.h>
#include <plans/diagnostics.hpp>
#include <plans/paths.hpp>
#include <string>
#include <string_view>

namespace plans::testing {
	namespace {
		std::string path_of(std::string_view text) {
			auto const result = project_path(text);
			if (!result) return "error: " + result.error();
			return generic_utf8(*result);
		}
	}  // namespace

	TEST(paths, relative) {
		EXPECT_EQ("walls.yaml", path_of("walls.yaml"));
		EXPECT_EQ("models/door.glb", path_of("models/door.glb"));
		EXPECT_EQ("../shared/x.yaml", path_of("../shared/x.yaml"));
		EXPECT_EQ("./x.yaml", path_of("./x.yaml"));
	}

	TEST(paths, both_separators) {
		EXPECT_EQ("models/door.glb", path_of("models\\door.glb"));
		EXPECT_EQ("a/b/c", path_of("a\\b/c"));
		EXPECT_EQ("a/b", path_of("a//b\\\\"));
	}

	TEST(paths, utf8) { EXPECT_EQ("łazienka/płytki.yaml", path_of("łazienka/płytki.yaml")); }

	TEST(paths, refused) {
		EXPECT_EQ("error: the path is empty", path_of(""));
		EXPECT_EQ("error: the path is absolute; paths are relative to the file naming them", path_of("/x"));
		EXPECT_EQ("error: the path is absolute; paths are relative to the file naming them", path_of("\\x"));
		EXPECT_EQ("error: the path is absolute; paths are relative to the file naming them", path_of("\\\\server\\x"));
		EXPECT_EQ("error: the path starts with a drive; paths are relative to the file naming them", path_of("C:\\x"));
		EXPECT_EQ("error: the path starts with a drive; paths are relative to the file naming them", path_of("C:x"));
		EXPECT_EQ("error: the path starts with a drive; paths are relative to the file naming them", path_of("c:/x"));
		EXPECT_EQ("error: the path is a URL; only files are allowed", path_of("https://example.com/x.yaml"));
		EXPECT_EQ("error: the path is a URL; only files are allowed", path_of("file:x.yaml"));
	}

	TEST(paths, colons_later_on) {
		// not a scheme: a dot cannot start one, and a slash ends it
		EXPECT_EQ("a/b:c", path_of("a/b:c"));
		EXPECT_EQ("1x:y", path_of("1x:y"));
	}

	TEST(diagnostics, to_string) {
		EXPECT_EQ("error: oops", to_string(diagnostic{.message = "oops"}));
		EXPECT_EQ("a/b.yaml: warning: twice",
		          to_string(diagnostic{.level = severity::warning, .where = {.file = "a/b.yaml"}, .message = "twice"}));
		EXPECT_EQ("a.yaml:3: error: x", to_string(diagnostic{.where = {.file = "a.yaml", .line = 3}, .message = "x"}));
		EXPECT_EQ("a.yaml:3:7: error: x",
		          to_string(diagnostic{.where = {.file = "a.yaml", .line = 3, .column = 7}, .message = "x"}));
	}
}  // namespace plans::testing
