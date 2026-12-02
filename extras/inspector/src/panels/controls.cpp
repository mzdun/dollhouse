// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include "panels/controls.hpp"

#include <imgui.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <format>
#include <optional>
#include <pyxel/gfx/loaded_model.hpp>
#include <string>
#include <utility>
#include <variant>

#include "application.hpp"

namespace inspector::panels {
	namespace {
		namespace gfx_ia = pyxel::gfx::interactions;
		using gfx_ia::direction;

		using edit = std::optional<gfx_ia::slot_value>;

		// %g drops the trailing zeros, but it rounds to 6 significant
		// digits, not to a number of decimals, so an edited length or angle
		// is rounded by length_of() or angle_of()
		constexpr auto number_format = "%g";
		// the lengths are shown in centimeters, edited 1 mm per pixel
		constexpr auto length_format = "%g cm";
		constexpr auto angle_format = "%g\xC2\xB0";

		float centimeters_of(pyxel::gfx::length length) noexcept { return static_cast<float>(length.count() * 100); }
		// rounded to millimeters
		pyxel::gfx::length length_of(float centimeters) noexcept {
			return pyxel::gfx::length{std::round(static_cast<double>(centimeters) * 10) / 1000};
		}
		float degrees_of(pyxel::gfx::angle angle) noexcept {
			return static_cast<float>(pyxel::math::degrees{angle}.count());
		}
		// rounded to thousandths of a degree
		pyxel::gfx::angle angle_of(float degrees) noexcept {
			return pyxel::gfx::deg(std::round(static_cast<double>(degrees) * 1000) / 1000);
		}

		// the control of a slot, for each type of its value; returns the
		// value as the user changed it in this frame
		struct slot_widget {
			char const* label{};

			edit operator()(bool check) const {
				if (ImGui::Checkbox(label, &check)) return check;
				return std::nullopt;
			}
			edit operator()(gfx_ia::floating_t floating) const {
				auto value = static_cast<float>(floating.value);
				if (ImGui::DragFloat(label, &value)) return gfx_ia::floating_t{static_cast<double>(value)};
				return std::nullopt;
			}
			edit operator()(gfx_ia::factor_t factor) const {
				auto value = static_cast<float>(factor.value);
				if (ImGui::SliderFloat(label, &value, 0.0f, 1.0f, number_format, ImGuiSliderFlags_AlwaysClamp))
					return gfx_ia::factor_t{static_cast<double>(value)};
				return std::nullopt;
			}
			edit operator()(pyxel::gfx::angle angle) const {
				auto value = degrees_of(angle);
				while (value < 0)
					value += 360.0f;
				if (value > 180) value -= 360.0f;
				if (ImGui::SliderFloat(label, &value, -180.0f, 180.0f, angle_format)) return angle_of(value);
				return std::nullopt;
			}
			edit operator()(pyxel::gfx::length length) const {
				auto value = centimeters_of(length);
				if (ImGui::DragFloat(label, &value, 0.1f, 0.0f, 0.0f, length_format)) return length_of(value);
				return std::nullopt;
			}
			edit operator()(pyxel::gfx::offset const& offset) const {
				auto value = std::array{centimeters_of(offset.x), centimeters_of(offset.y), centimeters_of(offset.z)};
				if (ImGui::DragFloat3(label, value.data(), 0.1f, 0.0f, 0.0f, length_format)) {
					return pyxel::gfx::offset{
					    .x = length_of(value[0]),
					    .y = length_of(value[1]),
					    .z = length_of(value[2]),
					};
				}
				return std::nullopt;
			}
		};

		// the slots of one direction, under a separator; nothing at all, if
		// the object has none. The widget being edited shows the edited
		// value, which becomes the next value of the slot once the edit ends;
		// a checkbox has nothing in between, so its click goes at once
		void draw_slots(application& app,
		                size_t object_index,
		                direction which,
		                char const* title,
		                std::optional<edited_slot>& edited) {
			auto const& object = app.model().objects[object_index].object;
			auto const& storage = app.storage()[object_index];
			if (std::ranges::find(object.slots, which, &gfx_ia::slot::direction) == object.slots.end()) return;

			ImGui::SeparatorText(title);
			for (size_t index = 0; index < object.slots.size() && index < storage.slots.size(); ++index) {
				auto const& slot = object.slots[index];
				if (slot.direction != which) continue;

				auto const& current = storage.slots[index];
				auto const is_edited = edited && edited->object == object_index && edited->slot == index &&
				                       edited->value.index() == current.index();
				auto const shown = is_edited ? edited->value : current;

				if (auto next = std::visit(slot_widget{.label = slot.name.c_str()}, shown)) {
					if (std::holds_alternative<bool>(*next)) {
						app.next_slot_value(object_index, index, *next);
						continue;
					}
					edited = edited_slot{.object = object_index, .slot = index, .value = std::move(*next)};
				}

				if (!edited || edited->object != object_index || edited->slot != index) continue;
				if (ImGui::IsItemDeactivated()) {
					if (ImGui::IsItemDeactivatedAfterEdit()) app.next_slot_value(object_index, index, edited->value);
					edited.reset();
				} else if (!ImGui::IsItemActive()) {
					// the edit ended while the widget was hidden, as with
					// its tree node closed
					edited.reset();
				}
			}
		}

		void draw_actions(application& app, size_t object_index) {
			auto const& object = app.model().objects[object_index].object;
			auto const& storage = app.storage()[object_index];
			if (!storage.state) {
				ImGui::TextDisabled("no current state");
				return;
			}

			auto const& stg_state = object.states[*storage.state];

			ImGui::SeparatorText(std::format("State: {}", stg_state.name).c_str());
			bool first = true;
			for (auto const& [action_id, target_state] : stg_state.machine) {
				bool is_default_action = action_id == gfx_ia::default_interaction;
				if (!is_default_action && (action_id < 0 || static_cast<size_t>(action_id) >= object.actions.size())) {
					continue;
				}

				if (first)
					first = false;
				else
					ImGui::SameLine();

				ImGui::BeginDisabled(target_state >= object.states.size());
				if (action_id == gfx_ia::default_interaction) {
					static constexpr auto hue = 6.0f / 7.0f;
					ImGui::PushStyleColor(ImGuiCol_Button, static_cast<ImVec4>(ImColor::HSV(hue, 0.6f, 0.6f)));
					ImGui::PushStyleColor(ImGuiCol_ButtonHovered, static_cast<ImVec4>(ImColor::HSV(hue, 0.7f, 0.7f)));
					ImGui::PushStyleColor(ImGuiCol_ButtonActive, static_cast<ImVec4>(ImColor::HSV(hue, 0.8f, 0.8f)));
					if (ImGui::Button("[ Click ]")) {
						app.next_object_state(object_index, target_state);
					}
					ImGui::PopStyleColor(3);
				} else {
					if (ImGui::Button(object.actions[static_cast<size_t>(action_id)].c_str())) {
						app.next_object_state(object_index, target_state);
					}
				}
				ImGui::EndDisabled();
			}
		}

		// the value of a group channel, as it is now, in the units of the
		// slots; the caller disables the widgets, as the channels follow the
		// states alone. A rotation is not wrapped to (-180°, 180°], as its
		// angle tells which way the group turns
		struct channel_widget {
			std::string label;

			void operator()(gfx_ia::translate_axis const& item) const {
				auto value = centimeters_of(item.by);
				ImGui::DragFloat(label.c_str(), &value, 0.1f, 0.0f, 0.0f, length_format);
			}
			void operator()(gfx_ia::translate_all const& item) const {
				auto value =
				    std::array{centimeters_of(item.by.x), centimeters_of(item.by.y), centimeters_of(item.by.z)};
				ImGui::DragFloat3(label.c_str(), value.data(), 0.1f, 0.0f, 0.0f, length_format);
			}
			void operator()(gfx_ia::rotate_axis const& item) const {
				auto value = degrees_of(item.by);
				ImGui::DragFloat(label.c_str(), &value, 1.0f, 0.0f, 0.0f, angle_format);
			}
			void operator()(gfx_ia::rotate_all const& item) const {
				auto value = std::array{degrees_of(item.x), degrees_of(item.y), degrees_of(item.z)};
				ImGui::DragFloat3(label.c_str(), value.data(), 1.0f, 0.0f, 0.0f, angle_format);
			}
			void operator()(gfx_ia::scale_axis const& item) const {
				auto value = static_cast<float>(item.by);
				ImGui::DragFloat(label.c_str(), &value, 1.0f, 0.0f, 0.0f, number_format);
			}
			void operator()(gfx_ia::scale_all const& item) const {
				auto value =
				    std::array{static_cast<float>(item.x), static_cast<float>(item.y), static_cast<float>(item.z)};
				ImGui::DragFloat3(label.c_str(), value.data(), 1.0f, 0.0f, 0.0f, number_format);
			}
		};

		// the values the transition of the object has reached: the channels
		// of every group, under its name, and the intensity factor of a
		// light source; the slot channels are the slots above
		void draw_channels(application& app, size_t object_index) {
			auto const& object = app.model().objects[object_index].object;
			auto const& storage = app.storage()[object_index];
			auto const& groups = storage.channels.groups;
			auto const any_group = std::ranges::any_of(groups, [](auto const& values) { return !values.empty(); });
			if (!any_group && !storage.light) return;

			ImGui::SeparatorText("Channels");
			if (storage.light) {
				auto value = static_cast<float>(*storage.light);
				ImGui::SliderFloat("light", &value, 0.0f, 1.0f, number_format);
			}
			for (size_t group = 0; group < groups.size() && group < object.groups.size(); ++group) {
				if (groups[group].empty()) continue;
				ImGui::PushID(static_cast<int>(group));
				ImGui::TextUnformatted(object.groups[group].group.c_str());
				ImGui::Indent();
				for (size_t index = 0; index < groups[group].size(); ++index) {
					auto const& value = groups[group][index];
					ImGui::PushID(static_cast<int>(index));
					std::visit(channel_widget{.label = std::string{gfx_ia::name_of(gfx_ia::channel_of(value))}}, value);
					ImGui::PopID();
				}
				ImGui::Unindent();
				ImGui::PopID();
			}
		}

		// the groups glowing with the light source, the ones the model does
		// not have greyed out
		void draw_glows(pyxel::gfx::loaded_model::active_object const& loaded) {
			ImGui::SeparatorText("Glows");
			auto const found = [](auto const& node) { return node.has_value(); };
			if (std::ranges::none_of(loaded.glowing, found)) ImGui::TextDisabled("nothing glows");

			for (size_t index = 0; index < loaded.object.glows.size(); ++index) {
				auto const& name = loaded.object.glows[index];
				if (index < loaded.glowing.size() && loaded.glowing[index]) {
					ImGui::BulletText("%s", name.c_str());
				} else {
					ImGui::BeginDisabled();
					ImGui::BulletText("%s (not in the model)", name.c_str());
					ImGui::EndDisabled();
				}
			}
		}

		// the connections of the wires of the object, each as its own slot
		// and the slot of the object it reaches; a click on the object goes
		// to it. Nothing at all, if the object has no wires
		void draw_wires(application& app, size_t object_index, std::optional<size_t>& go_to) {
			auto const& objects = app.model().objects;
			auto const& object = objects[object_index].object;
			if (object.wires.empty()) return;

			ImGui::SeparatorText("Wires");
			for (size_t index = 0; index < object.wires.size(); ++index) {
				auto const& [from, target, slot] = object.wires[index];
				if (from >= object.slots.size() || target >= objects.size()) continue;
				auto const& other = objects[target].object;
				if (slot >= other.slots.size()) continue;

				ImGui::PushID(static_cast<int>(index));
				ImGui::Bullet();
				ImGui::TextUnformatted(std::format("{} ->", object.slots[from].name).c_str());
				ImGui::SameLine();
				if (ImGui::TextLink(other.name.c_str())) go_to = target;
				ImGui::SameLine(0.0f, 0.0f);
				ImGui::TextUnformatted(std::format(".{}", other.slots[slot].name).c_str());
				ImGui::PopID();
			}
		}

		// a tree node for every light source; the index keeps the IDs apart,
		// as the names of two objects may be the same
		void draw_objects(application& app,
		                  gfx_ia::object_kind kind,
		                  const char* no_items,
		                  std::optional<size_t>& go_to,
		                  std::optional<edited_slot>& edited) {
			auto const& model = app.model();
			bool any = false;
			for (size_t index = 0; index < model.objects.size() && index < app.storage().size(); ++index) {
				auto const& loaded = model.objects[index];
				if (loaded.object.kind != kind) continue;
				any = true;

				ImGui::PushID(static_cast<int>(index));
				auto const going = go_to == index;
				if (going) ImGui::SetNextItemOpen(true);
				auto const open =
				    ImGui::TreeNodeEx("object", ImGuiTreeNodeFlags_DefaultOpen, "%s", loaded.object.name.c_str());
				if (going) {
					// the header at the top of the window
					ImGui::SetScrollHereY(0.0f);
					go_to.reset();
				}
				if (open) {
					draw_slots(app, index, direction::input, "Inputs", edited);
					ImGui::BeginDisabled();
					draw_slots(app, index, direction::output, "Outputs", edited);
					ImGui::EndDisabled();
					draw_slots(app, index, direction::variable, "Variables", edited);
					draw_wires(app, index, go_to);
					draw_actions(app, index);
					if (loaded.object.kind == gfx_ia::object_kind::light) draw_glows(loaded);
					ImGui::BeginDisabled();
					draw_channels(app, index);
					ImGui::EndDisabled();
					ImGui::TreePop();
				}
				ImGui::PopID();
			}
			if (!any) ImGui::TextDisabled("%s", no_items);
		}
	}  // namespace

	void controls::draw(application& app) {
		// the window of the object, in front of the other tabs of its dock
		auto const& objects = app.model().objects;
		if (go_to_ && *go_to_ >= objects.size()) go_to_.reset();
		auto const going_to = [&](gfx_ia::object_kind kind) { return go_to_ && objects[*go_to_].object.kind == kind; };

		if (going_to(gfx_ia::object_kind::light)) ImGui::SetNextWindowFocus();
		if (ImGui::Begin("Lights")) {
			draw_objects(app, gfx_ia::object_kind::light, "no lights", go_to_, edited_);
		}
		ImGui::End();

		if (going_to(gfx_ia::object_kind::geometry)) ImGui::SetNextWindowFocus();
		if (ImGui::Begin("Objects")) {
			draw_objects(app, gfx_ia::object_kind::geometry, "no objects", go_to_, edited_);
		}
		ImGui::End();
	}
}  // namespace inspector::panels
