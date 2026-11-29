// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include "font_lookup.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace pyxel::sdl3::fonts {
	namespace {
		// points to pixels, at 96 DPI
		constexpr double pixels_per_point = 96.0 / 72.0;

		constexpr bool is_space(char ch) noexcept {
			return ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n' || ch == '\f' || ch == '\v';
		}

		constexpr std::string_view trim(std::string_view text) noexcept {
			while (!text.empty() && is_space(text.front()))
				text.remove_prefix(1);
			while (!text.empty() && is_space(text.back()))
				text.remove_suffix(1);
			return text;
		}

		std::vector<std::string_view> split(std::string_view text, char separator) {
			std::vector<std::string_view> result{};
			while (true) {
				auto const pos = text.find(separator);
				result.push_back(text.substr(0, pos));
				if (pos == std::string_view::npos) break;
				text.remove_prefix(pos + 1);
			}
			return result;
		}

		std::vector<std::string_view> words(std::string_view text) {
			std::vector<std::string_view> result{};
			while (true) {
				text = trim(text);
				if (text.empty()) break;
				auto const end = std::ranges::find_if(text, is_space);
				auto const length = static_cast<size_t>(end - text.begin());
				result.push_back(text.substr(0, length));
				text.remove_prefix(length);
			}
			return result;
		}

		template <typename Number>
		std::optional<Number> number(std::string_view text) {
			text = trim(text);
			Number result{};
			auto const [end, error] = std::from_chars(text.data(), text.data() + text.size(), result);
			if (error != std::errc{} || end != text.data() + text.size()) return std::nullopt;
			return result;
		}

		// lower case, no hyphens: "Semi-Bold" and "SemiBold" both
		// become "semibold"
		std::string style_key(std::string_view word) {
			std::string result{};
			result.reserve(word.size());
			for (auto ch : word) {
				if (ch == '-') continue;
				if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
				result.push_back(ch);
			}
			return result;
		}

		struct pango_weight {
			std::string_view word;
			int weight;
		};

		constexpr std::array pango_weights{
		    pango_weight{"thin", 100},      pango_weight{"ultralight", 200},  pango_weight{"extralight", 200},
		    pango_weight{"light", 300},     pango_weight{"semilight", 350},   pango_weight{"demilight", 350},
		    pango_weight{"book", 380},      pango_weight{"regular", 400},     pango_weight{"medium", 500},
		    pango_weight{"semibold", 600},  pango_weight{"demibold", 600},    pango_weight{"bold", 700},
		    pango_weight{"ultrabold", 800}, pango_weight{"extrabold", 800},   pango_weight{"heavy", 900},
		    pango_weight{"black", 900},     pango_weight{"ultraheavy", 1000},
		};

		// the style options of Pango, which do not change the weight or the
		// slant
		constexpr std::array<std::string_view, 25> pango_ignored{
		    "normal",        "roman",         "smallcaps",    "allsmallcaps",   "petitecaps",
		    "allpetitecaps", "unicase",       "titlecaps",    "ultracondensed", "extracondensed",
		    "condensed",     "semicondensed", "semiexpanded", "expanded",       "extraexpanded",
		    "ultraexpanded", "notrotated",    "south",        "upsidedown",     "north",
		    "rotatedleft",   "east",          "rotatedright", "west",           "rotated",
		};

		// a style option, read into `result`; false for a word of the family
		bool pango_style(std::string_view word, request& result) {
			auto const key = style_key(word);
			if (key == "italic" || key == "oblique") {
				result.italic = true;
				return true;
			}
			for (auto const& [name, weight] : pango_weights) {
				if (key == name) {
					result.weight = weight;
					return true;
				}
			}
			return std::ranges::find(pango_ignored, key) != pango_ignored.end();
		}

		// the size of Pango: points, or pixels with "px"
		std::optional<double> pango_size(std::string_view word) {
			auto const pixels = word.ends_with("px");
			if (pixels) word.remove_suffix(2);
			auto const size = number<double>(word);
			if (!size || *size <= 0) return std::nullopt;
			return pixels ? *size / pixels_per_point : *size;
		}

		// the weights of Qt 5 and the OpenType ones they stand for
		struct qt5_weight {
			int qt;
			int open_type;
		};
		constexpr std::array qt5_weights{
		    qt5_weight{0, 100},  qt5_weight{12, 200}, qt5_weight{25, 300}, qt5_weight{50, 400}, qt5_weight{57, 500},
		    qt5_weight{63, 600}, qt5_weight{75, 700}, qt5_weight{81, 800}, qt5_weight{87, 900},
		};

		int from_qt5_weight(int weight) {
			auto const nearest = std::ranges::min_element(
			    qt5_weights, {}, [weight](qt5_weight const& known) { return std::abs(known.qt - weight); });
			return nearest->open_type;
		}

		// the big-endian numbers of a font file, checked against its size
		class reader {
		public:
			explicit reader(std::span<std::uint8_t const> data) : data_{data} {}

			bool has(size_t offset, size_t length) const noexcept {
				return offset <= data_.size() && length <= data_.size() - offset;
			}

			std::optional<std::uint32_t> u32(size_t offset) const noexcept {
				if (!has(offset, 4)) return std::nullopt;
				return (std::uint32_t{data_[offset]} << 24) | (std::uint32_t{data_[offset + 1]} << 16) |
				       (std::uint32_t{data_[offset + 2]} << 8) | std::uint32_t{data_[offset + 3]};
			}

			std::optional<std::uint16_t> u16(size_t offset) const noexcept {
				if (!has(offset, 2)) return std::nullopt;
				return static_cast<std::uint16_t>((data_[offset] << 8) | data_[offset + 1]);
			}

			std::optional<std::int16_t> i16(size_t offset) const noexcept {
				auto const value = u16(offset);
				if (!value) return std::nullopt;
				return static_cast<std::int16_t>(*value);
			}

		private:
			std::span<std::uint8_t const> data_;
		};

		constexpr std::uint32_t tag(char const (&name)[5]) noexcept {
			return (static_cast<std::uint32_t>(static_cast<unsigned char>(name[0])) << 24) |
			       (static_cast<std::uint32_t>(static_cast<unsigned char>(name[1])) << 16) |
			       (static_cast<std::uint32_t>(static_cast<unsigned char>(name[2])) << 8) |
			       static_cast<std::uint32_t>(static_cast<unsigned char>(name[3]));
		}

		struct table {
			size_t offset{};
			size_t length{};
		};
	}  // namespace

	std::optional<request> from_pango(std::string_view description) {
		auto list = words(description);
		// the variations ("@wght=200") and the features ("#tnum=1") of the
		// newer versions of Pango come last
		while (!list.empty() && (list.back().starts_with('@') || list.back().starts_with('#')))
			list.pop_back();

		request result{.points = default_points};
		if (!list.empty()) {
			if (auto const size = pango_size(list.back())) {
				result.points = *size;
				list.pop_back();
			}
		}
		while (!list.empty() && pango_style(list.back(), result))
			list.pop_back();

		if (list.empty()) return std::nullopt;
		// the words left are the family list, separated by commas
		auto const first = list.front().data();
		auto const last = list.back().data() + list.back().size();
		auto families = std::string_view{first, static_cast<size_t>(last - first)};
		auto const family = trim(families.substr(0, families.find(',')));
		if (family.empty()) return std::nullopt;

		result.family.assign(family);
		return result;
	}

	std::optional<request> from_qt(std::string_view description) {
		auto const fields = split(trim(description), ',');
		if (fields.size() < 2) return std::nullopt;

		request result{.family = std::string{trim(fields[0])}, .points = default_points};
		if (result.family.empty()) return std::nullopt;

		if (auto const points = number<double>(fields[1]); points && *points > 0) {
			result.points = *points;
		} else if (fields.size() > 2) {
			if (auto const pixels = number<int>(fields[2]); pixels && *pixels > 0)
				result.points = *pixels / pixels_per_point;
		}

		if (fields.size() > 4) {
			if (auto const weight = number<int>(fields[4]); weight && *weight >= 0) {
				// no weight of Qt 5 is above 99, nor of OpenType below 100
				result.weight = *weight > 99 ? std::min(*weight, 1000) : from_qt5_weight(*weight);
			}
		}
		if (fields.size() > 5) {
			// 1 is italic, 2 is oblique
			if (auto const style = number<int>(fields[5])) result.italic = *style == 1 || *style == 2;
		}
		return result;
	}

	std::optional<std::string> ini_value(std::string_view text, std::string_view group, std::string_view key) {
		std::optional<std::string> result{};
		std::string_view current{};
		for (auto line : split(text, '\n')) {
			line = trim(line);
			if (line.empty() || line.starts_with('#') || line.starts_with(';')) continue;
			if (line.starts_with('[') && line.ends_with(']')) {
				current = line.substr(1, line.size() - 2);
				continue;
			}
			if (current != group) continue;

			auto const equals = line.find('=');
			if (equals == std::string_view::npos) continue;
			auto name = line.substr(0, equals);
			// "font[$i]=" is an immutable "font"
			name = trim(name.substr(0, name.find("[$")));
			if (name == key) result.emplace(trim(line.substr(equals + 1)));
		}
		return result;
	}

	std::optional<metrics> read_metrics(std::span<std::uint8_t const> data, std::uint32_t index) {
		reader const file{data};

		size_t start = 0;
		auto const header = file.u32(0);
		if (!header) return std::nullopt;
		if (*header == tag("ttcf")) {
			auto const count = file.u32(8);
			if (!count || index >= *count) return std::nullopt;
			auto const offset = file.u32(12 + size_t{index} * 4);
			if (!offset) return std::nullopt;
			start = *offset;
		} else if (index != 0) {
			return std::nullopt;
		}

		auto const version = file.u32(start);
		if (!version || (*version != 0x00010000 && *version != tag("OTTO") && *version != tag("true")))
			return std::nullopt;

		auto const count = file.u16(start + 4);
		if (!count) return std::nullopt;

		std::optional<table> cmap{}, head{}, hhea{}, hmtx{}, glyf{}, loca{}, cff{};
		for (size_t record = start + 12, end = record + size_t{*count} * 16; record < end; record += 16) {
			auto const name = file.u32(record);
			auto const offset = file.u32(record + 8);
			auto const length = file.u32(record + 12);
			if (!name || !offset || !length) return std::nullopt;
			if (!file.has(*offset, *length)) return std::nullopt;

			table const found{.offset = *offset, .length = *length};
			if (*name == tag("cmap")) cmap = found;
			if (*name == tag("head")) head = found;
			if (*name == tag("hhea")) hhea = found;
			if (*name == tag("hmtx")) hmtx = found;
			if (*name == tag("glyf")) glyf = found;
			if (*name == tag("loca")) loca = found;
			if (*name == tag("CFF ")) cff = found;
		}

		if (!cmap || !head || !hhea || !hmtx) return std::nullopt;
		if (!(glyf && loca) && !cff) return std::nullopt;
		if (head->length < 54 || hhea->length < 36) return std::nullopt;

		metrics result{};
		auto const units = file.u16(head->offset + 18);
		auto const ascent = file.i16(hhea->offset + 4);
		auto const descent = file.i16(hhea->offset + 6);
		if (!units || !ascent || !descent || *units == 0 || *ascent <= *descent) return std::nullopt;
		result.units_per_em = *units;
		result.ascent = *ascent;
		result.descent = *descent;
		return result;
	}

	float imgui_size(metrics const& font, double points, double scale) {
		auto const em = points * pixels_per_point * scale;
		auto const height = static_cast<double>(font.ascent - font.descent);
		return static_cast<float>(em * height / font.units_per_em);
	}
}  // namespace pyxel::sdl3::fonts
