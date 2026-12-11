// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <plans/wall_faces.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <optional>
#include <plans/geometry.hpp>
#include <print>
#include <utility>
#include <vector>

namespace plans {
	namespace {
		template <typename T>
		struct reversed {
			T& ref;
			reversed(T& ref) : ref{ref} {}

			auto begin() const noexcept { return ref.rbegin(); }
			auto end() const noexcept { return ref.rend(); }
		};
		template <typename T>
		reversed(T&) -> reversed<T>;

		// a face as A + t · dir, for t from 0 to length
		struct line {
			vec2d A;
			vec2d dir;
			double length;

			explicit line(wall_face const& face) noexcept : A{as_vec(face.A)} {
				auto const AB = as_vec(face.B) - A;
				length = std::hypot(AB.x, AB.y);
				dir = length < touch_epsilon ? vec2d{} : (1.0 / length) * AB;
			}

			bool degenerate() const noexcept { return length < touch_epsilon; }
			// centimeters from A, along the face
			double along(vec2d const& pt) const noexcept { return dot(pt - A, dir); }
			// centimeters to the left of the line (or right, as Y grows downwards), signed
			double off(vec2d const& pt) const noexcept { return cross(dir, pt - A); }
			bool inside(double distance) const noexcept {
				return distance > touch_epsilon && distance < length - touch_epsilon;
			}
		};

		// a point, where a face is to be split, and how far from its A it lies
		struct cut {
			double distance;
			point_2d point;
		};

		// an end of one face touching the other face somewhere between its ends
		void cut_at_end(line const& face, std::vector<cut>& cuts, point_2d const& end) {
			auto const pt = as_vec(end);
			if (std::abs(face.off(pt)) > touch_epsilon) return;
			auto const distance = face.along(pt);
			if (face.inside(distance)) cuts.push_back({distance, end});
		}

		void find_cuts(wall_face const& lhs_face,
		               wall_face const& rhs_face,
		               std::vector<cut>& lhs_cuts,
		               std::vector<cut>& rhs_cuts) {
			line const lhs{lhs_face};
			line const rhs{rhs_face};
			if (lhs.degenerate() || rhs.degenerate()) return;

			auto const sine = cross(lhs.dir, rhs.dir);
			if (std::abs(sine) < 1e-9) {
				// parallel: when on the same line, each is cut by the ends of the other
				// lying inside it; the ends are shared as they are, without rounding
				if (std::abs(lhs.off(rhs.A)) > touch_epsilon) return;
				cut_at_end(lhs, lhs_cuts, rhs_face.A);
				cut_at_end(lhs, lhs_cuts, rhs_face.B);
				cut_at_end(rhs, rhs_cuts, lhs_face.A);
				cut_at_end(rhs, rhs_cuts, lhs_face.B);
				return;
			}

			auto const AA = rhs.A - lhs.A;
			auto const lhs_distance = cross(AA, rhs.dir) / sine;
			auto const rhs_distance = cross(AA, lhs.dir) / sine;
			auto const within = [](line const& face, double distance) {
				return distance >= -touch_epsilon && distance <= face.length + touch_epsilon;
			};
			if (!within(lhs, lhs_distance) || !within(rhs, rhs_distance)) return;

			auto const lhs_inside = lhs.inside(lhs_distance);
			auto const rhs_inside = rhs.inside(rhs_distance);
			if (lhs_inside && rhs_inside) {
				// a proper crossing: both faces are cut at the same point
				auto const point = as_point(lhs.A + lhs_distance * lhs.dir);
				lhs_cuts.push_back({lhs_distance, point});
				rhs_cuts.push_back({rhs_distance, point});
			} else if (lhs_inside) {
				// an end of rhs lies on lhs
				lhs_cuts.push_back({lhs_distance, rhs_distance < rhs.length / 2 ? rhs_face.A : rhs_face.B});
			} else if (rhs_inside) {
				// an end of lhs lies on rhs
				rhs_cuts.push_back({rhs_distance, lhs_distance < lhs.length / 2 ? lhs_face.A : lhs_face.B});
			}
			// otherwise, the faces meet at their ends, or do not meet at all
		}

		std::vector<wall_face> faces_from(std::span<wall_shape const> const& placed_walls) {
			auto const size = placed_walls.size();
			size_t count = 0;

			for (size_t index = 0; index < size; ++index) {
				auto const& src = placed_walls[index];
				count += src.invisible ? 2 : 4;
			}

			std::vector<wall_face> result{};
			result.reserve(count);

			for (size_t index = 0; index < size; ++index) {
				auto const& src = placed_walls[index];
				if (src.invisible) {
					result.push_back(wall_face{.A = src.A.origin, .B = src.B.origin, .parent = index, .strong = true});
					result.push_back(wall_face{.A = src.B.origin, .B = src.A.origin, .parent = index, .strong = true});
				} else {
					auto const A_left = src.A.to_side(wall_side::left);
					auto const A_right = src.A.to_side(wall_side::right);
					auto const B_left = src.B.to_side(wall_side::left);
					auto const B_right = src.B.to_side(wall_side::right);
					// clockwise winding
					result.push_back(wall_face{.A = A_left, .B = B_left, .parent = index, .strong = true});
					result.push_back(wall_face{.A = B_left, .B = B_right, .parent = index, .strong = false});
					result.push_back(wall_face{.A = B_right, .B = A_right, .parent = index, .strong = true});
					result.push_back(wall_face{.A = A_right, .B = A_left, .parent = index, .strong = false});
				}
			}

			return result;
		}

		// true, if the point lies inside the footprint of the wall, farther than
		// touch_epsilon from each of its edges; the corners go clockwise, as
		// faces_from() lists them, so the inside is where the cross product is positive
		bool strictly_inside(wall_shape const& wall, vec2d const& pt) {
			if (wall.invisible || wall.width <= length{}) return false;

			auto const footprint = std::array{
			    as_vec(wall.A.to_side(wall_side::left)),
			    as_vec(wall.B.to_side(wall_side::left)),
			    as_vec(wall.B.to_side(wall_side::right)),
			    as_vec(wall.A.to_side(wall_side::right)),
			};

			for (size_t index = 0; index < footprint.size(); ++index) {
				auto const& from = footprint[index];
				auto const edge = footprint[(index + 1) % footprint.size()] - from;
				auto const edge_length = std::hypot(edge.x, edge.y);
				if (edge_length < touch_epsilon) continue;
				if (cross(edge, pt - from) / edge_length <= touch_epsilon) return false;
			}
			return true;
		}

		// how much of a face the walls around it hide
		struct burial {
			// a wall at least as tall as the face's own wall hides all of it
			bool whole{};
			// the tallest of the lower walls, which hide the face up to their height
			std::optional<length> below{};
		};

		// After split_crossing_faces(), no face crosses an edge of a wall between
		// its ends, so it lies wholly inside a wall, wholly outside it, or along
		// its edge, and its midpoint tells which. Checking the ends alone would
		// miss a face running across a wall from one of its faces to the other.
		// A wall lower than the face's own one, like an installation frame sunk
		// into a full wall, hides the face only up to its height.
		burial buried_in(wall_face const& face, std::span<wall_shape const> const& placed_walls) {
			burial result{};
			auto const& own = placed_walls[face.parent];
			auto const middle = 0.5 * (as_vec(face.A) + as_vec(face.B));
			for (size_t index = 0; index < placed_walls.size(); ++index) {
				if (index == face.parent) continue;
				auto const& wall = placed_walls[index];
				if (!strictly_inside(wall, middle)) continue;
				if (own.invisible || wall.height.count() >= own.height.count() - touch_epsilon) {
					result.whole = true;
					break;
				}
				if (!result.below || result.below->count() < wall.height.count()) result.below = wall.height;
			}

			return result;
		}

		// Splits every face where another one crosses it, ends on it or runs along
		// it, so that faces meet only at their ends. The pieces keep the direction,
		// the parent and the strength of the face, and take its place in the list.
		std::vector<wall_face> split_crossing_faces(std::vector<wall_face> const& faces) {
			std::vector<std::vector<cut>> cuts(faces.size());
			for (size_t lhs = 0; lhs < faces.size(); ++lhs) {
				for (size_t rhs = lhs + 1; rhs < faces.size(); ++rhs) {
					find_cuts(faces[lhs], faces[rhs], cuts[lhs], cuts[rhs]);
				}
			}

			std::vector<wall_face> result{};
			result.reserve([&cuts] {
				size_t size = 0;
				for (auto const& face : cuts) {
					size += face.size() + 1;
				}
				return size;
			}());
			for (size_t index = 0; index < faces.size(); ++index) {
				auto const& face = faces[index];
				auto& face_cuts = cuts[index];
				std::ranges::sort(face_cuts, {}, &cut::distance);

				auto start = face.A;
				auto start_distance = 0.0;
				for (auto const& [distance, point] : face_cuts) {
					// several faces crossing at one point
					if (distance - start_distance <= touch_epsilon) continue;
					auto piece = face;
					piece.A = start;
					piece.B = point;
					result.push_back(std::move(piece));
					start = point;
					start_distance = distance;
				}

				auto piece = face;
				piece.A = start;
				result.push_back(std::move(piece));
			}

			return result;
		}
		bool same_point(point_2d const& lhs, point_2d const& rhs) {
			auto const diff = as_vec(lhs) - as_vec(rhs);
			return std::hypot(diff.x, diff.y) <= touch_epsilon;
		}

		bool same_line(wall_face const& lhs, wall_face const& rhs) {
			return same_point(lhs.A, rhs.A) && same_point(lhs.B, rhs.B);
		}

		// the same line, walked the other way
		bool back_to_back(wall_face const& lhs, wall_face const& rhs) {
			return same_point(lhs.A, rhs.B) && same_point(lhs.B, rhs.A);
		}

		void drop_hidden_faces(std::vector<wall_face>& faces, std::span<wall_shape const> const& placed_walls) {
			std::vector<std::optional<length>> buried_below{};
			{
				std::vector<wall_face> visible{};
				visible.reserve(faces.size());
				buried_below.reserve(faces.size());
				for (auto& face : faces) {
					auto const burial = buried_in(face, placed_walls);
					if (burial.whole) continue;
					visible.push_back(std::move(face));
					buried_below.push_back(burial.below);
				}
				faces = std::move(visible);
			}

			// Two faces on the same line, walked in opposite directions, stand
			// back to back, e.g. the end of a wall and the face of the wall it
			// touches, so neither can be seen. A face of an invisible wall stays,
			// as it still splits the plan, and so do the two faces of the
			// invisible wall itself.
			std::vector<bool> dropped(faces.size());
			std::vector<bool> conflicts(faces.size());
			auto hidden_below = std::move(buried_below);

			// Of two faces back to back, the face of a lower wall is gone, but
			// the face of a taller one still shows above the lower wall.
			auto const hide_behind = [&](size_t face, size_t other) {
				auto const& wall = placed_walls[faces[face].parent];
				if (wall.invisible) return;

				auto const& front = placed_walls[faces[other].parent];
				if (front.invisible || front.height.count() >= wall.height.count() - touch_epsilon) {
					dropped[face] = true;
					return;
				}

				auto& height = hidden_below[face];
				if (!height || height->count() < front.height.count()) height = front.height;
			};

			for (size_t lhs = 0; lhs < faces.size(); ++lhs) {
				for (size_t rhs = lhs + 1; rhs < faces.size(); ++rhs) {
					auto const& lhs_face = faces[lhs];
					auto const& rhs_face = faces[rhs];

					if (back_to_back(lhs_face, rhs_face)) {
						hide_behind(lhs, rhs);
						hide_behind(rhs, lhs);
					} else if (same_line(lhs_face, rhs_face)) {
						if (lhs_face.strong != rhs_face.strong) {
							dropped[lhs_face.strong ? rhs : lhs] = true;
						} else {
							if (placed_walls[lhs_face.parent].name.empty()) {
								dropped[lhs] = true;
							} else if (placed_walls[rhs_face.parent].name.empty()) {
								dropped[rhs] = true;
							} else {
								conflicts[lhs] = conflicts[rhs] = true;
							}
						}
					}
				}
			}

			// a conflict is only marked here, with an empty value, so it survives
			// the sorting below; link_conflicting_chains() fills it in
			std::vector<wall_face> result{};
			result.reserve(faces.size());
			for (size_t index = 0; index < faces.size(); ++index) {
				if (dropped[index]) continue;
				auto& face = result.emplace_back(std::move(faces[index]));
				face.conflicts_with.reset();
				if (conflicts[index]) face.conflicts_with.emplace();
				face.hidden_below = hidden_below[index];
			}

			std::sort(result.begin(), result.end(), [](wall_face const& lhs, wall_face const& rhs) {
				if (auto const comp = lhs.A.x <=> rhs.A.x; comp != 0) return comp < 0;
				if (auto const comp = lhs.A.y <=> rhs.A.y; comp != 0) return comp < 0;
				if (auto const comp = lhs.B.x <=> rhs.B.x; comp != 0) return comp < 0;
				if (auto const comp = lhs.B.y <=> rhs.B.y; comp != 0) return comp < 0;
				return false;
			});
			faces = std::move(result);
		}

		// how far the walk turns from one face to the next: negative to the left
		// (counter-clockwise on the screen), positive to the right; going back the
		// same way is the last resort, so it always counts as the full right turn
		double turn(wall_face const& from, wall_face const& to) {
			auto const in = as_vec(from.B) - as_vec(from.A);
			auto const out = as_vec(to.B) - as_vec(to.A);
			auto const angle = std::atan2(cross(in, out), dot(in, out));
			return angle <= -std::numbers::pi + 1e-9 ? std::numbers::pi : angle;
		}

		// the face to follow, from the ones not walked yet and starting where the
		// current one ends; the left-most one, if there is more than one
		std::optional<size_t> next_face(std::vector<wall_face> const& faces,
		                                std::vector<bool> const& used,
		                                wall_face const& current) {
			std::optional<size_t> result{};
			auto best = 0.0;
			for (size_t index = 0; index < faces.size(); ++index) {
				if (used[index] || !same_point(faces[index].A, current.B)) continue;
				auto const angle = turn(current, faces[index]);
				if (!result || angle < best) {
					result = index;
					best = angle;
				}
			}
			return result;
		}

		// Puts every face partly hidden behind a lower wall into the cycle
		// walking around that wall: right after the face ending where the hidden
		// one starts, in a cycle which also has a face starting where the hidden
		// one ends. A face with no such cycle makes a cycle of its own.
		void attach_hidden_faces(std::vector<std::vector<wall_face>>& cycles,
		                         std::vector<wall_face>& faces,
		                         std::vector<size_t> pending) {
			auto const attach = [&cycles](wall_face& face) {
				for (auto& cycle : cycles) {
					auto const goes_on = [&face](wall_face const& other) { return same_point(other.A, face.B); };
					if (std::ranges::none_of(cycle, goes_on)) continue;

					for (size_t index = 0; index < cycle.size(); ++index) {
						if (!same_point(cycle[index].B, face.A)) continue;
						// after the faces in conflict with the one found, too
						auto pos = index + 1;
						while (pos < cycle.size() && cycle[pos].conflicts_with && cycle[index].conflicts_with &&
						       same_line(cycle[pos], cycle[index])) {
							++pos;
						}
						cycle.insert(cycle.begin() + static_cast<std::ptrdiff_t>(pos), std::move(face));
						return true;
					}
				}
				return false;
			};

			// a hidden face may follow another hidden face, so each round
			// attaches what it can, until nothing more can be attached
			auto progress = true;
			while (progress && !pending.empty()) {
				progress = false;
				std::erase_if(pending, [&](size_t index) {
					auto const attached = attach(faces[index]);
					progress = progress || attached;
					return attached;
				});
			}

			for (auto const index : pending) {
				cycles.push_back({std::move(faces[index])});
			}
		}

		// Walks the faces end to start, into closed outlines. When the walk comes
		// back to a point it has already passed, the faces since then make one
		// cycle and the walk goes on from that point. A walk ending nowhere, with
		// no face to follow, leaves an open chain as its own cycle. Each walk
		// starts from the first face not walked yet, in the order of the list.
		//
		// Faces lying on each other, still in conflict, are walked as one: they
		// go to the same cycle, one right after another, as the choice between
		// them waits for the rooms and their overrides.
		std::vector<std::vector<wall_face>> split_into_cycles(std::vector<wall_face>&& faces) {
			std::vector<std::vector<wall_face>> result{};
			std::vector<bool> used(faces.size());
			std::vector<size_t> path{};

			// the faces partly hidden behind a lower wall wait for the cycles
			std::vector<size_t> hidden{};
			for (size_t index = 0; index < faces.size(); ++index) {
				if (!faces[index].hidden_below) continue;
				used[index] = true;
				hidden.push_back(index);
			}

			auto const walk = [&](size_t index) {
				used[index] = true;
				path.push_back(index);
				auto const& face = faces[index];
				if (!face.conflicts_with) return;
				for (size_t other = 0; other < faces.size(); ++other) {
					if (used[other] || !faces[other].conflicts_with || !same_line(face, faces[other])) continue;
					used[other] = true;
					path.push_back(other);
				}
			};

			auto const close = [&](size_t from) {
				auto& cycle = result.emplace_back();
				cycle.reserve(path.size() - from);
				for (auto index = from; index < path.size(); ++index) {
					cycle.push_back(std::move(faces[path[index]]));
				}
				path.resize(from);
			};

			for (size_t start = 0; start < faces.size(); ++start) {
				if (used[start]) continue;
				walk(start);

				while (!path.empty()) {
					auto const& current = faces[path.back()];
					auto const loop =
					    std::ranges::find_if(path, [&](size_t index) { return same_point(faces[index].A, current.B); });
					if (loop != path.end()) {
						close(static_cast<size_t>(loop - path.begin()));
						if (path.empty()) break;
					}

					auto const next = next_face(faces, used, faces[path.back()]);
					if (!next) {
						close(0);
						break;
					}
					walk(*next);
				}
			}

			attach_hidden_faces(result, faces, hidden);
			return result;
		}

		// Links the faces marked by drop_hidden_faces(), which lie on each other
		// and which neither the strength nor the names could settle, into rings:
		// each one points to the next face on the same line, possibly in another
		// cycle, the last one back to the first. A face, whose every rival was
		// dropped for another reason, has nothing to conflict with anymore and
		// loses its mark.
		void link_conflicting_chains(std::vector<std::vector<wall_face>>& cycles) {
			using position = wall_face::conflict;
			std::vector<position> marked{};
			for (size_t cycle = 0; cycle < cycles.size(); ++cycle) {
				for (size_t index = 0; index < cycles[cycle].size(); ++index) {
					if (cycles[cycle][index].conflicts_with) marked.push_back({.cycle = cycle, .index = index});
				}
			}

			auto const at = [&cycles](position const& pos) -> wall_face& { return cycles[pos.cycle][pos.index]; };

			std::vector<bool> linked(marked.size());
			std::vector<position> chain{};
			for (size_t first = 0; first < marked.size(); ++first) {
				if (linked[first]) continue;

				chain.clear();
				chain.push_back(marked[first]);
				for (size_t next = first + 1; next < marked.size(); ++next) {
					if (linked[next] || !same_line(at(marked[first]), at(marked[next]))) continue;
					linked[next] = true;
					chain.push_back(marked[next]);
				}

				if (chain.size() < 2) {
					at(marked[first]).conflicts_with.reset();
					continue;
				}

				for (size_t pos = 0; pos < chain.size(); ++pos) {
					at(chain[pos]).conflicts_with = chain[(pos + 1) % chain.size()];
				}
			}
		}
	}  // namespace

	std::vector<std::vector<wall_face>> outlines(std::span<wall_shape const> const& placed_walls) {
		auto faces = faces_from(placed_walls);
		faces = split_crossing_faces(faces);
		drop_hidden_faces(faces, placed_walls);
		auto cycles = split_into_cycles(std::move(faces));
		link_conflicting_chains(cycles);
		return cycles;
	}
}  // namespace plans
