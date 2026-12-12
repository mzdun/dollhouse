// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gtest/gtest.h>
#include <__main__/config.hpp>
#include <chrono>
#include <filesystem>
#include <format>
#include <fstream>
#include <iostream>
#include <pyxel/base/str.hpp>
#include <pyxel/io/export.hpp>
#include <pyxel/version.hpp>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

// The command line of `python -m shapes`, without the interpreter: what
// config::from() finds, and what it prints, when it ends the run early.

namespace shapes::__main__::testing {
	namespace fs = std::filesystem;

	namespace {
		// std::cout and std::cerr, written into strings for as long as it lives
		class captured {
		public:
			captured() : out_{std::cout.rdbuf(out_text_.rdbuf())}, err_{std::cerr.rdbuf(err_text_.rdbuf())} {}
			~captured() {
				std::cout.rdbuf(out_);
				std::cerr.rdbuf(err_);
			}

			captured(captured const&) = delete;
			captured& operator=(captured const&) = delete;

			std::string out() const { return out_text_.str(); }
			std::string err() const { return err_text_.str(); }

		private:
			std::ostringstream out_text_{};
			std::ostringstream err_text_{};
			std::streambuf* out_;
			std::streambuf* err_;
		};

		std::string text(fs::path const& path) { return pyxel::as_str(path.u8string()); }
	}  // namespace

	class config_from : public ::testing::Test {
	protected:
		void SetUp() override {
			auto const* info = ::testing::UnitTest::GetInstance()->current_test_info();
			auto const stamp = std::chrono::steady_clock::now().time_since_epoch().count();
			dir_ = fs::weakly_canonical(fs::temp_directory_path()) /
			       std::format("shapes-config-{}-{}", info->name(), stamp);
			fs::create_directories(dir_ / "scripts");
			std::ofstream{dir_ / "scripts" / "chair.model.py"} << "pass\n";
			std::ofstream{dir_ / "file.txt"} << "not a directory\n";
		}

		void TearDown() override {
			std::error_code ec{};
			fs::remove_all(dir_, ec);
		}

		// the arguments after `python -m shapes`, with the scripts in `input`
		config run(std::vector<std::string> args, fs::path const& input) {
			args.insert(args.begin(), {"shapes/__init__.so", "-d", text(input)});
			auto const result = config::from(args);
			out_ = output.out();
			err_ = output.err();
			return result;
		}

		config run(std::vector<std::string> args) { return run(std::move(args), dir_ / "scripts"); }

		fs::path dir_{};
		captured output{};
		std::string out_{};
		std::string err_{};
	};

	TEST_F(config_from, finds_the_scripts) {
		auto const cfg = run({});
		EXPECT_EQ(cfg.return_code, -1) << err_;
		ASSERT_EQ(cfg.scripts.size(), 1u);
		EXPECT_EQ(cfg.scripts.front().name, "chair");
		EXPECT_EQ(cfg.scripts.front().path, dir_ / "scripts" / "chair.model.py");
		EXPECT_TRUE(cfg.exporter_id.empty());
		EXPECT_TRUE(cfg.outdir.empty());
		EXPECT_EQ(out_, "");
		EXPECT_EQ(err_, "");
	}

	TEST_F(config_from, prints_the_version) {
		auto const cfg = run({"--version"});
		EXPECT_EQ(cfg.return_code, 0);
		EXPECT_EQ(out_, std::format("shapes {}\n", pyxel::version::ui));
		EXPECT_EQ(err_, "");
	}

	TEST_F(config_from, keeps_a_known_format) {
		auto const& formats = pyxel::io::export_formats();
		ASSERT_FALSE(formats.empty());
		auto const& id = formats.back().id;
		auto const cfg = run({"-f", id});
		EXPECT_EQ(cfg.return_code, -1) << err_;
		EXPECT_EQ(cfg.exporter_id, id);
		EXPECT_EQ(err_, "");
	}

	TEST_F(config_from, stops_at_an_unknown_format) {
		auto const cfg = run({"--format", "no-such-format"});
		EXPECT_EQ(cfg.return_code, 2);
		EXPECT_EQ(out_, "");
		EXPECT_TRUE(err_.starts_with("usage: python -m shapes")) << err_;
		EXPECT_NE(
		    err_.find("python -m shapes: error: unknown format `no-such-format`; see --formats for the known ones\n"),
		    std::string::npos)
		    << err_;
	}

	TEST_F(config_from, lists_the_formats) {
		auto const cfg = run({"--formats"});
		EXPECT_EQ(cfg.return_code, 0);
		EXPECT_EQ(err_, "");

		std::istringstream lines{out_};
		std::string line{};
		ASSERT_TRUE(std::getline(lines, line));
		EXPECT_EQ(line, "known formats:");

		// a row per format, in the same order: the id, then the extension
		// in a column of its own, then the description, if any
		std::vector<std::string> rows{};
		while (std::getline(lines, line))
			rows.push_back(line);
		auto const& formats = pyxel::io::export_formats();
		ASSERT_EQ(rows.size(), formats.size());
		size_t ext_column = 0;
		for (size_t index = 0; index < formats.size(); ++index) {
			auto const& format = formats[index];
			auto const& row = rows[index];
			EXPECT_TRUE(row.starts_with(std::format("  {} ", format.id))) << row;
			auto const ext = row.find(" ." + format.extension);
			ASSERT_NE(ext, std::string::npos) << row;
			if (index == 0) ext_column = ext;
			EXPECT_EQ(ext, ext_column) << row;
			if (!format.description.empty()) {
				EXPECT_TRUE(row.ends_with("  " + format.description)) << row;
			}
			EXPECT_FALSE(row.ends_with(" ")) << row;
		}
	}

	TEST_F(config_from, missing_output_directory_is_made_later) {
		auto const outdir = dir_ / "out" / "models";
		auto const cfg = run({"-o", text(outdir)});
		EXPECT_EQ(cfg.return_code, -1) << err_;
		EXPECT_EQ(cfg.outdir, outdir);
	}

	TEST_F(config_from, output_path_has_to_be_a_directory) {
		auto const cfg = run({"-o", text(dir_ / "file.txt")});
		EXPECT_EQ(cfg.return_code, 2);
		EXPECT_NE(err_.find(std::format("python -m shapes: error: output path `{}` is not a directory\n",
		                                text(dir_ / "file.txt"))),
		          std::string::npos)
		    << err_;
	}

	TEST_F(config_from, input_path_has_to_be_a_directory) {
		auto const cfg = run({}, dir_ / "file.txt");
		EXPECT_EQ(cfg.return_code, 2);
		EXPECT_NE(err_.find(std::format("python -m shapes: error: input directory `{}` is not a directory\n",
		                                text(dir_ / "file.txt"))),
		          std::string::npos)
		    << err_;
	}

	TEST_F(config_from, input_directory_has_to_exist) {
		auto const cfg = run({}, dir_ / "missing");
		EXPECT_EQ(cfg.return_code, 2);
		EXPECT_NE(err_.find(std::format("python -m shapes: error: input directory `{}` does not exist\n",
		                                text(dir_ / "missing"))),
		          std::string::npos)
		    << err_;
	}
}  // namespace shapes::__main__::testing
