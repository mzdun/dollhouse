// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gtest/gtest.h>
#include <__main__/yaml.hpp>
#include <ostream>
#include <string>
#include <string_view>

// The scalars of the listing of `python -m shapes`: plain, when YAML reads
// them back as the same string, double-quoted and escaped otherwise.

namespace shapes::__main__::testing {
	struct scalar_case {
		std::string_view text;
		std::string_view expected;

		friend std::ostream& operator<<(std::ostream& out, scalar_case const& item) {
			return out << '`' << item.text << "` -> `" << item.expected << '`';
		}
	};

	class model_name : public ::testing::TestWithParam<scalar_case> {};
	class file_path : public ::testing::TestWithParam<scalar_case> {};

	TEST_P(model_name, reads_back) {
		auto const& [text, expected] = GetParam();
		EXPECT_EQ(yaml_scalar(text, shown_name), expected);
	}

	TEST_P(file_path, reads_back) {
		auto const& [text, expected] = GetParam();
		EXPECT_EQ(yaml_scalar(text, as_is), expected);
	}

	// underscores read as spaces, slashes, either way, as ": "
	INSTANTIATE_TEST_SUITE_P(shapes,
	                         model_name,
	                         ::testing::Values(scalar_case{"plain_name", "plain name"},
	                                           scalar_case{"doors/left_ajar", R"("doors: left ajar")"},
	                                           scalar_case{R"(doors\left)", R"("doors: left")"},
	                                           scalar_case{"&anchor", R"("&anchor")"},
	                                           scalar_case{"true", R"("true")"},
	                                           scalar_case{"No", R"("No")"},
	                                           scalar_case{"1_door", R"("1 door")"},
	                                           scalar_case{"x_#tag", R"("x #tag")"},
	                                           scalar_case{"x#tag", "x#tag"},
	                                           scalar_case{"_lead", R"(" lead")"},
	                                           scalar_case{"tail_", R"("tail ")"},
	                                           scalar_case{"ratio:", R"("ratio:")"},
	                                           scalar_case{"a:b", "a:b"},
	                                           scalar_case{"", R"("")"},
	                                           scalar_case{R"(say_"hi")", R"("say \"hi\"")"},
	                                           scalar_case{"tab\there", R"("tab\x09here")"},
	                                           scalar_case{"del\x7f", R"("del\x7F")"}));

	// the paths come as they are; a backslash is escaped, not shown as ": "
	INSTANTIATE_TEST_SUITE_P(shapes,
	                         file_path,
	                         ::testing::Values(scalar_case{"doors/left_ajar.glb", "doors/left_ajar.glb"},
	                                           scalar_case{"1_door.glb", R"("1_door.glb")"},
	                                           scalar_case{R"(doors\left.glb)", R"("doors\\left.glb")"},
	                                           scalar_case{R"("quoted".glb)", R"("\"quoted\".glb")"},
	                                           scalar_case{"new\nline.glb", R"("new\x0Aline.glb")"}));
}  // namespace shapes::__main__::testing
