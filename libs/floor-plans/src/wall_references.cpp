// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <plans/wall_references.hpp>

#include <algorithm>
#include <cmath>
#include <format>
#include <functional>
#include <map>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

using namespace std::literals;

namespace plans {
	namespace {
		// (-180, 180], as Inferring direction and side in plans-schema.md
		// normalizes the difference of two directions
		double normalized(double degrees) {
			degrees = std::fmod(degrees, 360.0);
			if (degrees <= -180.0) degrees += 360.0;
			if (degrees > 180.0) degrees -= 360.0;
			return degrees;
		}

		constexpr double angle_epsilon = 1e-9;

		std::string name_of(wall const& wall, size_t index) {
			if (wall.name.empty()) return std::format("#{}", index + 1);
			return std::format("`{}`", wall.name);
		}

		class resolver {
		public:
			explicit resolver(std::vector<wall> const& walls) : walls_{walls} {
				result_.links.resize(walls.size());
				result_.order.reserve(walls.size());
			}

			wall_references run() {
				link_names();
				std::vector<mark> marks(walls_.size(), mark::unseen);
				for (size_t start = 0; start < walls_.size(); ++start)
					follow(start, marks);
				return std::move(result_);
			}

		private:
			enum class mark { unseen, on_the_way, done };

			void link_names() {
				std::map<std::string_view, size_t, std::less<>> by_name{};
				for (size_t index = 0; index < walls_.size(); ++index) {
					if (!walls_[index].name.empty()) by_name.emplace(walls_[index].name, index);
				}

				for (size_t index = 0; index < walls_.size(); ++index) {
					auto const* reference = std::get_if<wall_reference>(&walls_[index].origin);
					if (!reference) continue;
					auto const it = by_name.find(reference->from);
					if (it == by_name.end()) {
						throw wall_reference_error{std::format("the wall {} starts from `{}`, which is not a wall",
						                                       name_of(walls_[index], index), reference->from),
						                           {index}};
					}
					result_.links[index].from = it->second;
				}
			}

			// Every wall starts from one wall at most, so following the
			// walls from each one either ends on a wall already resolved,
			// or comes back to a wall seen on the way. The walls on the
			// way are then resolved backwards, each after its `from`.
			void follow(size_t start, std::vector<mark>& marks) {
				std::vector<size_t> path{};
				std::optional<size_t> current = start;
				while (current && marks[*current] == mark::unseen) {
					marks[*current] = mark::on_the_way;
					path.push_back(*current);
					current = result_.links[*current].from;
				}

				if (current && marks[*current] == mark::on_the_way)
					throw_cycle(std::vector<size_t>{std::ranges::find(path, *current), path.end()});

				for (auto const index : path | std::views::reverse) {
					resolve(index);
					marks[index] = mark::done;
					result_.order.push_back(index);
				}
			}

			[[noreturn]] void throw_cycle(std::vector<size_t> cycle) const {
				// from the wall declared first
				std::ranges::rotate(cycle, std::ranges::min_element(cycle));

				std::string chain{};
				for (auto const index : cycle)
					chain += std::format("{} -> ", name_of(walls_[index], index));
				chain += name_of(walls_[cycle.front()], cycle.front());

				throw wall_cycle_error{
				    std::format("the walls start from one another in a cycle: {}", chain),  // GCOV_EXCL_LINE
				    std::move(cycle),
				};
			}

			// the `from` of the wall, if any, is resolved already
			void resolve(size_t index) {
				auto const& wall = walls_[index];
				auto& link = result_.links[index];

				if (auto const* degrees = std::get_if<angle>(&wall.direction)) {
					link.direction = *degrees;
				} else if (link.from) {
					auto const turn = std::get<wall_side>(wall.direction) == wall_side::left ? -90.0_deg : 90.0_deg;
					link.direction = result_.links[*link.from].direction + turn;
				} else {
					throw wall_reference_error{
					    std::format("the wall {} turns `{}` without a `from` to turn from", name_of(wall, index),
					                std::get<wall_side>(wall.direction) == wall_side::left ? "left"sv : "right"sv),
					    {index}};
				}

				if (!link.from) return;

				auto const difference = normalized((link.direction - result_.links[*link.from].direction).count());
				link.collinear = std::abs(difference) <= angle_epsilon || std::abs(difference - 180.0) <= angle_epsilon;
				if (link.collinear) return;

				auto const& reference = std::get<wall_reference>(wall.origin);
				link.side = reference.side.value_or(difference < 0 ? wall_side::left : wall_side::right);
			}

			std::vector<wall> const& walls_;
			wall_references result_{};
		};
	}  // namespace

	wall_references resolve_wall_references(std::vector<wall> const& walls) { return resolver{walls}.run(); }
}  // namespace plans
