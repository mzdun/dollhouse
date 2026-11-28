// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include "panels/controls.hpp"

#include <imgui.h>
#include <algorithm>
#include <cstddef>
#include <pyxel/gfx/loaded_model.hpp>
#include <variant>

#include "application.hpp"

namespace inspector::panels {
	namespace {
		namespace gfx_ia = pyxel::gfx::interactions;
		using gfx_ia::direction;

		// the control of a slot, for each type of its value; a change goes
		// to the application at once
		struct slot_widget {
			application& app;
			size_t object;
			size_t slot;
			char const* label;

			void no_control() const { ImGui::TextDisabled("%s", label); }

			void operator()(bool check) const {
				if (ImGui::Checkbox(label, &check)) app.next_slot_value(object, slot, check);
			}
			void operator()(gfx_ia::floating_t) const { no_control(); }
			void operator()(gfx_ia::factor_t factor) const {
				auto value = static_cast<float>(factor.value);
				if (ImGui::SliderFloat(label, &value, 0.0f, 1.0f, "%.3f", ImGuiSliderFlags_AlwaysClamp))
					app.next_slot_value(object, slot, gfx_ia::factor_t{static_cast<double>(value)});
			}
			void operator()(pyxel::gfx::angle) const { no_control(); }
			void operator()(pyxel::gfx::length) const { no_control(); }
			void operator()(pyxel::gfx::offset const&) const { no_control(); }
		};

		// the slots of one direction, under a separator; nothing at all, if
		// the object has none
		void draw_slots(application& app, size_t object_index, direction which, char const* title) {
			auto const& object = app.model().objects[object_index].object;
			auto const& storage = app.storage()[object_index];
			if (std::ranges::find(object.slots, which, &gfx_ia::slot::direction) == object.slots.end()) return;

			ImGui::SeparatorText(title);
			for (size_t index = 0; index < object.slots.size() && index < storage.slots.size(); ++index) {
				auto const& slot = object.slots[index];
				if (slot.direction != which) continue;
				std::visit(slot_widget{.app = app, .object = object_index, .slot = index, .label = slot.name.c_str()},
				           storage.slots[index]);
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

		// a tree node for every light source; the index keeps the IDs apart,
		// as the names of two objects may be the same
		void draw_lights(application& app) {
			auto const& model = app.model();
			bool any = false;
			for (size_t index = 0; index < model.objects.size() && index < app.storage().size(); ++index) {
				auto const& loaded = model.objects[index];
				if (loaded.object.kind != gfx_ia::object_kind::light) continue;
				any = true;

				ImGui::PushID(static_cast<int>(index));
				if (ImGui::TreeNode("object", "%s", loaded.object.name.c_str())) {
					draw_slots(app, index, direction::input, "Inputs");
					ImGui::BeginDisabled();
					draw_slots(app, index, direction::output, "Outputs");
					ImGui::EndDisabled();
					draw_slots(app, index, direction::variable, "Variables");
					draw_glows(loaded);
					ImGui::TreePop();
				}
				ImGui::PopID();
			}
			if (!any) ImGui::TextDisabled("no lights");
		}
	}  // namespace

	void controls::draw(application& app) {
		if (ImGui::Begin("Controls")) {
			if (ImGui::CollapsingHeader("Lights")) draw_lights(app);
		}
		ImGui::End();
	}
}  // namespace inspector::panels
