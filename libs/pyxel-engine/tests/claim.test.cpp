// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gtest/gtest.h>
#include <filesystem>
#include <format>
#include <fstream>
#include <pyxel/app/claim.hpp>
#include <random>
#include <string>
#include <utility>

#include "claim.hpp"

namespace pyxel::app::testing {
	namespace {
		// the claims are seen by the whole session, so every run of the
		// tests claims under a name of its own
		std::string unique_app() {
			static std::string const run = std::format("pyxel-test-{:08x}", std::random_device{}());
			static int counter{};
			return std::format("{}-{}", run, ++counter);
		}

		std::filesystem::path const document = std::filesystem::temp_directory_path() / "pyxel-claim" / "model.glb";
	}  // namespace

	TEST(claim_name, depends_on_the_key) {
		using detail::claim_name;
		EXPECT_EQ(claim_name("inspector", "a"), claim_name("inspector", "a"));
		EXPECT_NE(claim_name("inspector", "a"), claim_name("inspector", "b"));
		EXPECT_NE(claim_name("inspector", "a"), claim_name("dollhouse", "a"));
		EXPECT_EQ(claim_name("inspector", "a"), std::format("inspector.{:016x}", detail::fnv1a("a")));
	}

	TEST(claim_name, keeps_the_app_simple) {
		using detail::claim_name;
		EXPECT_TRUE(claim_name("in/spec tor\\", "a").starts_with("in_spec_tor_."));
		EXPECT_TRUE(claim_name(std::string(40, 'x'), "a").starts_with(std::string(32, 'x') + "."));
	}

	TEST(fnv1a, known_values) {
		EXPECT_EQ(detail::fnv1a(""), 0xcbf2'9ce4'8422'2325u);
		EXPECT_EQ(detail::fnv1a("a"), 0xaf63'dc4c'8601'ec8cu);
	}

	TEST(activation_line, round_trip) {
		EXPECT_EQ(detail::activation_line({}), "activate \n");
		EXPECT_EQ(detail::activation_line({.token = "abc_123"}), "activate abc_123\n");
		EXPECT_EQ(detail::parse_activation("activate abc_123"), activation{.token = "abc_123"});
		EXPECT_EQ(detail::parse_activation("activate "), activation{});
		EXPECT_EQ(detail::parse_activation("activate"), activation{});
	}

	TEST(activation_line, leaves_out_odd_tokens) {
		EXPECT_EQ(detail::activation_line({.token = "a\nb"}), "activate \n");
		EXPECT_EQ(detail::activation_line({.token = std::string(detail::max_line, 'a')}), "activate \n");
	}

	TEST(activation_line, rejects_other_lines) {
		EXPECT_FALSE(detail::parse_activation("activated"));
		EXPECT_FALSE(detail::parse_activation("hello"));
		EXPECT_FALSE(detail::parse_activation("activate a\tb"));
		EXPECT_FALSE(detail::parse_activation(""));
	}

	TEST(document_key, ignores_the_spelling_of_the_path) {
		auto const dir = std::filesystem::temp_directory_path() / std::format("{}-key", unique_app());
		std::filesystem::create_directories(dir);
		std::ofstream{dir / "Model.glb"} << "glTF";

		EXPECT_EQ(detail::document_key(dir / "Model.glb"), detail::document_key(dir / "." / "Model.glb"));
		EXPECT_EQ(detail::document_key(dir / "Model.glb"), detail::document_key(dir / "sub" / ".." / "Model.glb"));
		EXPECT_NE(detail::document_key(dir / "Model.glb"), detail::document_key(dir / "Other.glb"));
#ifdef _WIN32
		EXPECT_EQ(detail::document_key(dir / "Model.glb"), detail::document_key(dir / "MODEL.GLB"));
#endif

		std::error_code ec{};
		std::filesystem::remove_all(dir, ec);
	}

#if defined(_WIN32) || defined(__linux__)
	TEST(document_claim, the_first_run_owns_the_document) {
		auto const app = unique_app();
		auto const first = document_claim::claim(app, document);
		EXPECT_EQ(first.status(), claim_status::owned);
	}

	TEST(document_claim, the_second_run_activates_the_first) {
		auto const app = unique_app();
		auto first = document_claim::claim(app, document);
		ASSERT_EQ(first.status(), claim_status::owned);
		EXPECT_FALSE(first.take_activation());

		auto const second = document_claim::claim(app, document);
		EXPECT_EQ(second.status(), claim_status::activated);
		// the holder takes the request before it answers
		EXPECT_EQ(first.take_activation(), detail::own_activation());
		EXPECT_FALSE(first.take_activation());

		// and again, as the holder goes on listening
		EXPECT_EQ(document_claim::claim(app, document).status(), claim_status::activated);
		EXPECT_TRUE(first.take_activation());
	}

	TEST(document_claim, ends_with_the_object) {
		auto const app = unique_app();
		{
			auto const first = document_claim::claim(app, document);
			ASSERT_EQ(first.status(), claim_status::owned);
		}
		EXPECT_EQ(document_claim::claim(app, document).status(), claim_status::owned);
	}

	TEST(document_claim, moves_with_the_object) {
		auto const app = unique_app();
		document_claim kept{};
		{
			auto first = document_claim::claim(app, document);
			ASSERT_EQ(first.status(), claim_status::owned);
			kept = std::move(first);
		}
		EXPECT_EQ(document_claim::claim(app, document).status(), claim_status::activated);
		EXPECT_TRUE(kept.take_activation());
	}

	TEST(document_claim, other_documents_are_owned_apart) {
		auto const app = unique_app();
		auto const first = document_claim::claim(app, document);
		auto const second = document_claim::claim(app, document.parent_path() / "other.glb");
		auto const other_app = document_claim::claim(unique_app(), document);
		EXPECT_EQ(first.status(), claim_status::owned);
		EXPECT_EQ(second.status(), claim_status::owned);
		EXPECT_EQ(other_app.status(), claim_status::owned);
	}
#endif

	TEST(document_claim, unclaimed_takes_nothing) {
		document_claim claim{};
		EXPECT_EQ(claim.status(), claim_status::unclaimed);
		EXPECT_FALSE(claim.take_activation());
	}
}  // namespace pyxel::app::testing
