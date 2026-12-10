// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <plans/wall_shapes.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <optional>
#include <plans/wall_references.hpp>
#include <set>
#include <tuple>
#include <utility>
#include <variant>
#include <vector>

using namespace pyxel::math::literals;

namespace plans {
	namespace {
		inline length value_or(std::optional<length> const& width, length def_width) noexcept {
			return width.value_or(def_width);
		}
		inline length value_or(length width, length) noexcept { return width; }
		inline length width_of(auto const& tgt, length def_width) noexcept {
			return tgt.invisible ? length{} : value_or(tgt.width, def_width);
		}
		inline length height_of(wall const& tgt, length def_height) noexcept {
			return tgt.invisible ? length{} : tgt.height.value_or(def_height);
		}

		wall_shape shape_of(wall const& tgt,
		                    endpoint const& A,
		                    endpoint const& B,
		                    angle direction,
		                    dir_vec const& dir,
		                    length width,
		                    length def_height) {
			return wall_shape{
			    .name = tgt.name,
			    .A = A,
			    .B = B,
			    .direction = direction,
			    .dir = dir,
			    .width = width,
			    .height = height_of(tgt, def_height),
			    .invisible = tgt.invisible,
			    .openings = tgt.openings,
			};
		}

		inline angle normalized(angle angle) noexcept {
			while (angle < 0_deg) {
				angle += 360_deg;
			}
			while (angle > 180_deg) {
				angle -= 360_deg;
			}
			return angle;
		}

		inline bool eq_angle(angle lhs, angle rhs) {
			static constexpr auto epsilon = 0.0000001_rad;
			return abs(lhs - rhs) <= epsilon;
		}

		inline bool has_inv_sine(angle direction) {
			direction = normalized(direction);
			return !eq_angle(direction, 0_deg) && !eq_angle(direction, 180_deg) && !eq_angle(direction, -180_deg);
		}

		struct previous_shapes {
			std::vector<size_t> const& order;
			std::vector<wall_shape> const& walls;
			size_t range;

			struct iterator {
				previous_shapes const* parent;
				size_t order_index;

				bool operator==(iterator const&) const noexcept = default;
				iterator& operator++() noexcept {
					++order_index;
					return *this;
				}
				wall_shape const& operator*() const noexcept {
					auto const index = parent->order[order_index];
					return parent->walls[index];
				}
			};

			iterator begin() const noexcept { return {this, 0u}; }
			iterator end() const noexcept { return {this, range}; }

			void move_origins_of(endpoint& A, endpoint& B, dir_vec const& AB) const {
				auto const rev = -AB;
				// Coming out of one wall can put a face inside another one checked
				// before, so go round until nothing moves. Leaving a convex
				// footprint along a ray, the face never comes back into it, so
				// each round frees it from at least one more wall.
				for (bool moved = true; moved;) {
					moved = false;
					for (auto const& prev : *this) {
						moved |= A.move_origins(prev, AB);
						moved |= B.move_origins(prev, rev);
					}
				}
			}
		};

		struct child_placement {
			wall_shape const& self;
			wall const& tgt;
			previous_shapes placed_so_far;
			angle const next_direction;
			length offset;
			wall_side const side;
			measurement_line const anchor;
			length const def_width;
			length const def_height;

			// calculated

			length const next_width = width_of(tgt, def_width);
			angle const relative_direction = normalized(next_direction - self.direction);
			wall_side const perceived_side = relative_direction < 0_rad ? wall_side::left : wall_side::right;
			length next_length = tgt.length;

			point_2d find_anchor_base();
			std::tuple<endpoint, endpoint, dir_vec> find_AB(point_2d const& origin_on_edge);
			wall_shape place_child();
		};

		point_2d child_placement::find_anchor_base() {
			auto const side_origin = self.A.exposed_side(side);

			if (anchor != measurement_line::inner && has_inv_sine(relative_direction)) {
				auto const half_projection = next_width / (2.0 * sin(relative_direction));
				if (anchor == measurement_line::left) {
					offset -= half_projection;
				} else {
					offset += half_projection;
				}
			}

			return side_origin + offset * self.dir;
		}

		std::tuple<endpoint, endpoint, dir_vec> child_placement::find_AB(point_2d const& origin_on_edge) {
			std::tuple<endpoint, endpoint, dir_vec> result{};
			auto& [next_A, next_B, next_dir] = result;

			if (tgt.measurement != measurement_line::inner && has_inv_sine(relative_direction)) {
				// The measured face crosses the parent's face (w / 2) · cot α away
				// from the midline, forward for the left face and back for the
				// right one; the length starts at the cross-section through it.
				auto const shift = next_width * (cos(relative_direction) / (2.0 * sin(relative_direction)));
				next_length += tgt.measurement == measurement_line::left ? shift : -shift;
			}

			next_dir = dir_vec::from_angle(next_direction);
			next_A = endpoint{origin_on_edge, next_dir, next_width};
			next_B = endpoint{origin_on_edge + next_length * next_dir, next_dir, next_width};

			if (has_inv_sine(relative_direction)) {
				auto const sine = static_cast<float>(sin(relative_direction));
				auto const my_width = width_of(self, def_width);

				auto const to_midline = my_width / (2.0f * sine);
				auto const origin_change = (side == wall_side::right ? -to_midline : to_midline) * next_dir;

				// A wall crossing its parent keeps its start on the anchoring face:
				// pulled in to the midline, it would leave a step wherever the part
				// it loses sticks out of the parent, e.g. next to the parent's end.
				if (side == perceived_side) next_A.origin += origin_change;
				next_A.dir_from_parent = self.dir.normal_for(wall_side::right);
				next_A.width = next_width / sine;

				if (tgt.measurement == measurement_line::inner) {
					// measuring wall along the midline takes into consideration, that a child wall starts from
					// parent's midline
					next_B.origin += origin_change;
				}
			}

			next_A.reset_exposed_origins();
			next_B.reset_exposed_origins();
			placed_so_far.move_origins_of(next_A, next_B, next_dir);

			return result;
		}

		wall_shape child_placement::place_child() {
			auto const origin_on_edge = find_anchor_base();
			auto const& [next_A, next_B, next_dir] = find_AB(origin_on_edge);

			return shape_of(tgt, next_A, next_B, next_direction, next_dir, next_width, def_height);
		}

		wall_shape place_standalone(angle next_direction,
		                            wall const& tgt,
		                            length def_width,
		                            length def_height,
		                            previous_shapes const& prev) {
			auto const next_width = width_of(tgt, def_width);

			auto origin = std::get<point_2d>(tgt.origin);
			auto const next_dir = dir_vec::from_angle(next_direction);

			if (tgt.measurement != measurement_line::inner) {
				auto const across = next_dir.normal_for(tgt.measurement);
				origin -= next_width / 2 * across;
			}

			auto next_A = endpoint{origin, next_dir, next_width};
			auto next_B = next_A + tgt.length * next_dir;

			next_A.reset_exposed_origins();
			next_B.reset_exposed_origins();
			prev.move_origins_of(next_A, next_B, next_dir);

			return shape_of(tgt, next_A, next_B, next_direction, next_dir, next_width, def_height);
		}

		struct vec2d {
			double x{};
			double y{};

			friend vec2d operator-(vec2d const& lhs, vec2d const& rhs) noexcept {
				return {lhs.x - rhs.x, lhs.y - rhs.y};
			}
			friend double dot(vec2d const& lhs, vec2d const& rhs) noexcept { return lhs.x * rhs.x + lhs.y * rhs.y; }
		};

		vec2d as_vec(point_2d const& pt) noexcept { return {pt.x.count(), pt.y.count()}; }
		vec2d as_vec(dir_vec const& dir) noexcept { return {dir.x, dir.y}; }

		// in centimeters; the points are floats, so anything closer counts as touching
		constexpr double touch_epsilon = 1e-3;

		// How far along `ray` a face starting at `start` has to go to come out of
		// the (convex) footprint `quad`, or nullopt if `start` is not covered by it.
		// A start lying on the edge of the footprint is covered only if the ray
		// goes into it; a ray sliding along an edge stays in the open.
		std::optional<double> exit_distance(std::array<vec2d, 4> const& quad, vec2d start, vec2d ray) noexcept {
			auto const center = vec2d{
			    (quad[0].x + quad[1].x + quad[2].x + quad[3].x) / 4,
			    (quad[0].y + quad[1].y + quad[2].y + quad[3].y) / 4,
			};

			auto t_in = -std::numeric_limits<double>::infinity();
			auto t_out = std::numeric_limits<double>::infinity();

			for (size_t index = 0; index < quad.size(); ++index) {
				auto const& from = quad[index];
				auto const& to = quad[(index + 1) % quad.size()];
				auto const edge = to - from;
				auto const edge_length = std::hypot(edge.x, edge.y);
				if (edge_length < touch_epsilon) continue;  // the end of an invisible wall, or a needle-thin one

				// unit normal, pointing out of the footprint
				auto normal = vec2d{edge.y / edge_length, -edge.x / edge_length};
				if (dot(normal, center - from) > 0) normal = {-normal.x, -normal.y};

				auto const distance = dot(normal, start - from);  // > 0: outside this edge
				auto const approach = dot(normal, ray);           // < 0: going in through this edge

				if (std::abs(approach) < 1e-9) {
					if (distance > -touch_epsilon) return std::nullopt;  // outside, or sliding along the edge
					continue;
				}

				auto const t = -distance / approach;
				if (approach < 0) {
					t_in = std::max(t_in, t);
				} else {
					t_out = std::min(t_out, t);
				}
			}

			// the ray misses the footprint, touches it in a single point, or the
			// footprint lies ahead with a gap: the start is in the open
			if (t_in > t_out - touch_epsilon || t_in > touch_epsilon) return std::nullopt;
			// the start sits on the edge the ray leaves through (or the footprint
			// is behind it): nothing to come out of; this also keeps each move
			// longer than touch_epsilon, so move_origins_of() ends
			if (t_out <= touch_epsilon) return std::nullopt;
			return t_out;
		}
	}  // namespace

	bool endpoint::move_origins(wall_shape const& potentially_obscuring, dir_vec const& ray) {
		if (potentially_obscuring.width <= length{}) return false;

		auto const& other = potentially_obscuring;
		auto const footprint = std::array{
		    as_vec(other.A.to_side(wall_side::left)),
		    as_vec(other.B.to_side(wall_side::left)),
		    as_vec(other.B.to_side(wall_side::right)),
		    as_vec(other.A.to_side(wall_side::right)),
		};

		bool moved = false;
		for (auto* exposed : {&exposed_left, &exposed_right}) {
			auto const distance = exit_distance(footprint, as_vec(*exposed), as_vec(ray));
			if (!distance) continue;
			*exposed += as_cm(*distance) * ray;
			moved = true;
		}
		return moved;
	}

	std::vector<wall_shape> place_walls(blueprint const& blueprint) {
		length def_width = blueprint.settings.defaults.wall_width.value_or(1_cm);
		length def_height = blueprint.settings.defaults.wall_height.value_or(1_cm);
		std::vector<wall> const& walls = blueprint.floor_plan.walls;
		wall_references refs{resolve_wall_references(walls)};
		std::vector<wall_shape> shapes(walls.size());

		auto const end = walls.size();
		for (size_t range = 0; range < end; ++range) {
			auto const index = refs.order[range];
			auto const& link = refs.links[index];
			auto const& tgt = walls[index];
			auto const placed_so_far = previous_shapes{.order = refs.order, .walls = shapes, .range = range};

			if (!link.from) {
				shapes[index] = place_standalone(link.direction, tgt, def_width, def_height, placed_so_far);
				continue;
			}

			auto const& from = shapes[*link.from];
			auto const& ref = std::get<wall_reference>(tgt.origin);

			shapes[index] =
			    child_placement{
			        .self = from,
			        .tgt = tgt,
			        .placed_so_far = placed_so_far,
			        .next_direction = link.direction,
			        .offset = ref.offset,
			        .side = link.side.value_or(wall_side::left),
			        .anchor = ref.anchor,
			        .def_width = def_width,
			        .def_height = def_height,
			    }
			        .place_child();
		}

		return shapes;
	}
}  // namespace plans
