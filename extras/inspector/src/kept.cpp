// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include "kept.hpp"

#include <array>
#include <charconv>
#include <cmath>
#include <format>
#include <string>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace inspector {
	using namespace std::literals;
	namespace gfx_ia = pyxel::gfx::interactions;

	namespace {
		using offset_t = std::variant_alternative_t<5, gfx_ia::slot_value>;

		constexpr std::array tone_names{"none"sv, "neutral"sv, "aces"sv, "reinhard"sv};
		constexpr std::array type_names{"float"sv, "factor"sv, "boolean"sv, "angle"sv, "length"sv, "offset"sv};

		template <typename Number>
		std::optional<Number> number_of(std::string_view word) {
			Number result{};
			auto const [end, ec] = std::from_chars(word.data(), word.data() + word.size(), result);
			if (ec != std::errc{} || end != word.data() + word.size()) return std::nullopt;
			if constexpr (std::is_floating_point_v<Number>) {
				if (!std::isfinite(result)) return std::nullopt;
			}
			return result;
		}

		// the numbers of the line, if there are `count` of them
		template <typename Number>
		std::optional<std::vector<Number>> numbers_of(std::vector<std::string> const& words,
		                                              size_t first,
		                                              size_t count) {
			if (words.size() != first + count) return std::nullopt;
			std::vector<Number> result{};
			for (size_t index = first; index < words.size(); ++index) {
				auto const number = number_of<Number>(words[index]);
				if (!number) return std::nullopt;
				result.push_back(*number);
			}
			return result;
		}

		// yyyy-mm-dd
		std::optional<std::chrono::sys_days> day_of(std::vector<std::string> const& words) {
			if (words.size() != 1) return std::nullopt;
			auto const& word = words.front();
			if (word.size() != 10 || word[4] != '-' || word[7] != '-') return std::nullopt;

			auto const year = number_of<int>(std::string_view{word}.substr(0, 4));
			auto const month = number_of<unsigned>(std::string_view{word}.substr(5, 2));
			auto const day = number_of<unsigned>(std::string_view{word}.substr(8, 2));
			if (!year || !month || !day) return std::nullopt;

			std::chrono::year_month_day const date{std::chrono::year{*year}, std::chrono::month{*month},
			                                       std::chrono::day{*day}};
			if (!date.ok()) return std::nullopt;
			return std::chrono::sys_days{date};
		}

		std::optional<gfx_ia::slot_type> type_of(std::string_view name) {
			for (size_t index = 0; index < type_names.size(); ++index) {
				if (type_names[index] == name) return static_cast<gfx_ia::slot_type>(index);
			}
			return std::nullopt;
		}

		std::optional<gfx_ia::slot_value> value_of(gfx_ia::slot_type type, std::vector<std::string> const& words) {
			constexpr size_t first = 3;
			if (type == gfx_ia::slot_type::boolean) {
				if (words.size() != first + 1) return std::nullopt;
				if (words[first] == "true"sv) return true;
				if (words[first] == "false"sv) return false;
				return std::nullopt;
			}

			if (type == gfx_ia::slot_type::offset) {
				auto const xyz = numbers_of<double>(words, first, 3);
				if (!xyz) return std::nullopt;
				using length = decltype(offset_t::x);
				return offset_t{.x = length{(*xyz)[0]}, .y = length{(*xyz)[1]}, .z = length{(*xyz)[2]}};
			}

			auto const number = numbers_of<double>(words, first, 1);
			if (!number) return std::nullopt;
			auto const value = number->front();
			switch (type) {
				case gfx_ia::slot_type::floating:
					return gfx_ia::floating_t{value};
				case gfx_ia::slot_type::factor:
					return gfx_ia::factor_t{value};
				case gfx_ia::slot_type::angle:
					return std::variant_alternative_t<3, gfx_ia::slot_value>{value};
				case gfx_ia::slot_type::length:
					return std::variant_alternative_t<4, gfx_ia::slot_value>{value};
				default:
					return std::nullopt;
			}
		}

		// the words after the type; the angles in radians, the lengths in
		// meters
		std::string text_of(gfx_ia::slot_value const& value) {
			return std::visit(
			    []<typename Value>(Value const& v) -> std::string {
				    if constexpr (std::is_same_v<Value, bool>) {
					    return v ? "true"s : "false"s;
				    } else if constexpr (std::is_same_v<Value, gfx_ia::floating_t> ||
				                         std::is_same_v<Value, gfx_ia::factor_t>) {
					    return std::format("{}", v.value);
				    } else if constexpr (std::is_same_v<Value, offset_t>) {
					    return std::format("{} {} {}", v.x.count(), v.y.count(), v.z.count());
				    } else {
					    return std::format("{}", v.count());
				    }
			    },
			    value);
		}
	}  // namespace

	kept_model kept_model::read(pyxel::app::setting const& entry) {
		kept_model result{};
		for (auto const& line : entry.children) {
			auto const words = pyxel::app::split_words(line.value);

			if (line.key == "written"sv) {
				result.written = day_of(words);
			} else if (line.key == "camera"sv) {
				if (auto const numbers = numbers_of<float>(words, 0, 6)) {
					auto const& n = *numbers;
					result.camera = kept_camera{
					    .origin = {n[0], n[1], n[2]},
					    .distance = n[3],
					    .yaw = n[4],
					    .pitch = n[5],
					};
				}
			} else if (line.key == "sun"sv) {
				if (auto const numbers = numbers_of<float>(words, 0, 2)) {
					result.sun_yaw = (*numbers)[0];
					result.sun_pitch = (*numbers)[1];
				}
			} else if (line.key == "studio"sv) {
				if (auto const numbers = numbers_of<int>(words, 0, 1)) result.studio_yaw = numbers->front();
			} else if (line.key == "exposure"sv) {
				if (auto const numbers = numbers_of<float>(words, 0, 1)) result.exposure = numbers->front();
			} else if (line.key == "background"sv) {
				if (auto const numbers = numbers_of<float>(words, 0, 1)) result.background = numbers->front();
			} else if (line.key == "tone-map"sv) {
				for (size_t index = 0; index < tone_names.size(); ++index) {
					if (words.size() == 1 && words.front() == tone_names[index])
						result.tone = static_cast<pyxel::tone_map>(index);
				}
			} else if (line.key == "slot"sv) {
				if (words.size() < 4) continue;
				auto const type = type_of(words[2]);
				if (!type) continue;
				if (auto value = value_of(*type, words)) {
					result.slots.push_back(
					    {.object = words[0], .slot = words[1], .type = *type, .value = std::move(*value)});
				}
			}
		}
		return result;
	}

	std::vector<pyxel::app::setting> kept_model::lines() const {
		std::vector<pyxel::app::setting> result{};
		if (written) result.push_back({.key = "written"s, .value = std::format("{:%F}", *written)});
		if (camera) {
			auto const& c = *camera;
			result.push_back({.key = "camera"s,
			                  .value = std::format("{} {} {} {} {} {}", c.origin.x, c.origin.y, c.origin.z, c.distance,
			                                       c.yaw, c.pitch)});
		}
		if (sun_yaw && sun_pitch)
			result.push_back({.key = "sun"s, .value = std::format("{} {}", *sun_yaw, *sun_pitch)});
		if (studio_yaw) result.push_back({.key = "studio"s, .value = std::format("{}", *studio_yaw)});
		if (exposure) result.push_back({.key = "exposure"s, .value = std::format("{}", *exposure)});
		if (background) result.push_back({.key = "background"s, .value = std::format("{}", *background)});
		if (tone) {
			auto const index = static_cast<size_t>(*tone);
			if (index < tone_names.size())
				result.push_back({.key = "tone-map"s, .value = std::string{tone_names[index]}});
		}
		for (auto const& slot : slots) {
			auto const type = static_cast<size_t>(slot.type);
			if (type >= type_names.size()) continue;
			result.push_back(
			    {.key = "slot"s,
			     .value = std::format("{} {} {} {}", pyxel::app::quote(slot.object), pyxel::app::quote(slot.slot),
			                          type_names[type], text_of(slot.value))});
		}
		return result;
	}

	bool kept_model::expired(pyxel::app::setting const& entry, std::chrono::sys_days today) {
		auto const written = entry.get("written");
		if (!written) return true;
		auto const day = day_of(pyxel::app::split_words(*written));
		if (!day) return true;

		// six months before the 31st of August is the "31st" of February,
		// which is the last day of February
		std::chrono::year_month_day const now{today};
		auto oldest = now - kept_for;
		if (!oldest.ok()) oldest = oldest.year() / oldest.month() / std::chrono::last;
		return *day < std::chrono::sys_days{oldest};
	}

	std::chrono::sys_days kept_model::today() {
		return std::chrono::floor<std::chrono::days>(std::chrono::system_clock::now());
	}
}  // namespace inspector
