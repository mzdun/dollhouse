// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gtest/gtest.h>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "font_lookup.hpp"

namespace pyxel::sdl3::fonts::testing {
	using namespace std::literals;

	namespace {
		request font(std::string family, double points, int weight = 400, bool italic = false) {
			return {.family = std::move(family), .points = points, .weight = weight, .italic = italic};
		}

		// a font file with empty tables, but for `head` and `hhea`
		class sfnt_builder {
		public:
			std::uint16_t units_per_em{2048};
			std::int16_t ascent{1900};
			std::int16_t descent{-500};
			std::vector<std::string_view> tables{"cmap", "glyf", "head", "hhea", "hmtx", "loca"};
			std::uint32_t version{0x00010000};

			std::vector<std::uint8_t> build() const { return font_at(0); }

			// a collection of `count` copies of the font
			std::vector<std::uint8_t> collection(std::uint32_t count) const {
				std::vector<std::uint8_t> result{};
				put(result, 0x74746366u);  // "ttcf"
				put(result, 0x00010000u);
				put(result, count);
				auto const header = 12 + 4 * count;
				auto const one = font_at(0).size();
				for (std::uint32_t index = 0; index < count; ++index)
					put(result, static_cast<std::uint32_t>(header + index * one));
				for (std::uint32_t index = 0; index < count; ++index) {
					auto const next = font_at(result.size());
					result.insert(result.end(), next.begin(), next.end());
				}
				return result;
			}

		private:
			static void put(std::vector<std::uint8_t>& out, std::uint32_t value) {
				for (int shift = 24; shift >= 0; shift -= 8)
					out.push_back(static_cast<std::uint8_t>(value >> shift));
			}
			static void put16(std::vector<std::uint8_t>& out, std::uint16_t value) {
				out.push_back(static_cast<std::uint8_t>(value >> 8));
				out.push_back(static_cast<std::uint8_t>(value));
			}
			static void put_at(std::vector<std::uint8_t>& out, size_t offset, std::uint16_t value) {
				out[offset] = static_cast<std::uint8_t>(value >> 8);
				out[offset + 1] = static_cast<std::uint8_t>(value);
			}

			// the font, placed at `base` in the file
			std::vector<std::uint8_t> font_at(size_t base) const {
				std::vector<std::uint8_t> result{};
				put(result, version);
				put16(result, static_cast<std::uint16_t>(tables.size()));
				put16(result, 0);
				put16(result, 0);
				put16(result, 0);

				auto offset = base + 12 + 16 * tables.size();
				std::vector<std::uint8_t> data{};
				for (auto const name : tables) {
					size_t const length = name == "head" ? 54 : name == "hhea" ? 36 : 4;
					std::uint32_t tag{};
					for (auto const ch : name)
						tag = (tag << 8) | static_cast<std::uint8_t>(ch);
					put(result, tag);
					put(result, 0);
					put(result, static_cast<std::uint32_t>(offset + data.size()));
					put(result, static_cast<std::uint32_t>(length));

					auto const start = data.size();
					data.resize(start + length);
					if (name == "head") put_at(data, start + 18, units_per_em);
					if (name == "hhea") {
						put_at(data, start + 4, static_cast<std::uint16_t>(ascent));
						put_at(data, start + 6, static_cast<std::uint16_t>(descent));
					}
				}
				result.insert(result.end(), data.begin(), data.end());
				return result;
			}
		};
	}  // namespace

	TEST(font_lookup, pango) {
		EXPECT_EQ(font("Cantarell", 11), from_pango("Cantarell 11"));
		EXPECT_EQ(font("Ubuntu Sans", 11), from_pango("Ubuntu Sans 11"));
		EXPECT_EQ(font("DejaVu Sans", 12, 700, true), from_pango("DejaVu Sans Bold Italic 12"));
		EXPECT_EQ(font("Noto Sans", 10, 600), from_pango("  Noto Sans Semi-Bold Condensed 10 "));
		EXPECT_EQ(font("Inter", 12), from_pango("Inter 16px"));
		EXPECT_EQ(font("Inter", default_points, 300), from_pango("Inter Light"));
		EXPECT_EQ(font("Adwaita Sans", 11), from_pango("Adwaita Sans, Sans 11 @wght=400 #tnum=1"));
	}

	TEST(font_lookup, pango_without_a_family) {
		EXPECT_EQ(std::nullopt, from_pango(""));
		EXPECT_EQ(std::nullopt, from_pango("11"));
		EXPECT_EQ(std::nullopt, from_pango("Bold 11"));
	}

	TEST(font_lookup, qt) {
		// Qt 6
		EXPECT_EQ(font("Noto Sans", 10), from_qt("Noto Sans,10,-1,5,400,0,0,0,0,0,0,0,0,0,0,1"));
		EXPECT_EQ(font("Noto Sans", 10.5, 700, true), from_qt("Noto Sans,10.5,-1,5,700,1,0,0,0,0,0,0,0,0,0,1,Bold"));
		// Qt 5
		EXPECT_EQ(font("Oxygen", 9), from_qt("Oxygen,9,-1,5,50,0,0,0,0,0"));
		EXPECT_EQ(font("Oxygen", 9, 700, true), from_qt("Oxygen,9,-1,5,75,2,0,0,0,0,Bold Oblique"));
		// in pixels
		EXPECT_EQ(font("Hack", 12), from_qt("Hack,-1,16,5,50,0,0,0,0,0"));
		EXPECT_EQ(font("Hack", default_points), from_qt("Hack,"));
	}

	TEST(font_lookup, qt_without_a_family) {
		EXPECT_EQ(std::nullopt, from_qt(""));
		EXPECT_EQ(std::nullopt, from_qt("Noto Sans"));
		EXPECT_EQ(std::nullopt, from_qt(",10,-1,5,400,0"));
	}

	TEST(font_lookup, kdeglobals) {
		constexpr auto text =
		    "[ColorEffects:Disabled]\n"
		    "font=wrong group\n"
		    "\n"
		    "# a comment\n"
		    "[General]\r\n"
		    "ColorScheme=BreezeDark\r\n"
		    "font[$i] = Noto Sans,10,-1,5,400,0,0,0,0,0\r\n"
		    "fixed=Hack,10,-1,5,400,0,0,0,0,0\r\n"
		    "[KDE]\n"
		    "font=wrong group too\n"sv;
		EXPECT_EQ("Noto Sans,10,-1,5,400,0,0,0,0,0"s, ini_value(text, "General", "font"));
		EXPECT_EQ("BreezeDark"s, ini_value(text, "General", "ColorScheme"));
		EXPECT_EQ(std::nullopt, ini_value(text, "General", "menuFont"));
		EXPECT_EQ(std::nullopt, ini_value(text, "Missing", "font"));
	}

	TEST(font_lookup, metrics) {
		sfnt_builder const builder{};
		auto const data = builder.build();
		EXPECT_EQ((metrics{.units_per_em = 2048, .ascent = 1900, .descent = -500}), read_metrics(data, 0));
		EXPECT_EQ(std::nullopt, read_metrics(data, 1));
	}

	TEST(font_lookup, metrics_of_cff) {
		sfnt_builder builder{};
		builder.version = 0x4F54544F;  // "OTTO"
		builder.tables = {"CFF ", "cmap", "head", "hhea", "hmtx"};
		EXPECT_TRUE(read_metrics(builder.build(), 0));

		// no stb_truetype for CFF2
		builder.tables = {"CFF2", "cmap", "head", "hhea", "hmtx"};
		EXPECT_EQ(std::nullopt, read_metrics(builder.build(), 0));
	}

	TEST(font_lookup, metrics_of_a_collection) {
		sfnt_builder builder{};
		builder.ascent = 800;
		builder.descent = -200;
		builder.units_per_em = 1000;
		auto const data = builder.collection(3);
		EXPECT_EQ((metrics{.units_per_em = 1000, .ascent = 800, .descent = -200}), read_metrics(data, 2));
		EXPECT_EQ(std::nullopt, read_metrics(data, 3));
	}

	TEST(font_lookup, broken_files) {
		EXPECT_EQ(std::nullopt, read_metrics({}, 0));

		auto data = sfnt_builder{}.build();
		data.resize(data.size() - 1);
		EXPECT_EQ(std::nullopt, read_metrics(data, 0));

		sfnt_builder missing{};
		missing.tables = {"cmap", "glyf", "head", "hhea", "loca"};
		EXPECT_EQ(std::nullopt, read_metrics(missing.build(), 0));

		sfnt_builder no_units{};
		no_units.units_per_em = 0;
		EXPECT_EQ(std::nullopt, read_metrics(no_units.build(), 0));

		std::vector<std::uint8_t> const text{'w', 'O', 'F', '2', 0, 0, 0, 0, 0, 0, 0, 0};
		EXPECT_EQ(std::nullopt, read_metrics(text, 0));
	}

	TEST(font_lookup, imgui_size) {
		// 12 points is 16 px for an em; the line is 1.25 em
		metrics const font{.units_per_em = 1000, .ascent = 1000, .descent = -250};
		EXPECT_FLOAT_EQ(20.0f, imgui_size(font, 12));
		EXPECT_FLOAT_EQ(25.0f, imgui_size(font, 12, 1.25));
	}
}  // namespace pyxel::sdl3::fonts::testing
