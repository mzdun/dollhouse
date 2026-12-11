// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <assimp/texture.h>
#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include <array>
#include <assimp/DefaultLogger.hpp>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <numbers>
#include <optional>
#include <ostream>
#include <pyxel/base/str.hpp>
#include <pyxel/gfx/group.hpp>
#include <pyxel/gfx/interactions.hpp>
#include <pyxel/gfx/light.hpp>
#include <pyxel/gfx/materials.hpp>
#include <pyxel/gfx/sink.hpp>
#include <pyxel/gfx/solid_object.hpp>
#include <pyxel/io/export.hpp>
#include <pyxel/io/import.hpp>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// PNGs for the texture tests; static, so it cannot clash with any other copy
#define STBI_WRITE_NO_STDIO
#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>

#include "images.hpp"
#include "import_log.hpp"
#include "shininess.hpp"

namespace pyxel::io {
	// for the messages of failed expectations
	void PrintTo(source_file const& file, std::ostream* out) {
		*out << '{' << as_sv(file.path.u8string()) << (file.exists ? "" : ", missing");
		if (file.stats) *out << ", " << file.stats->size << " bytes";
		*out << '}';
	}
}  // namespace pyxel::io

namespace pyxel::io::testing {
	using namespace gfx::interactions;
	using gfx::rad;

	namespace {
		std::filesystem::path temp_file(std::string_view name) {
			auto const* info = ::testing::UnitTest::GetInstance()->current_test_info();
			auto dir = std::filesystem::temp_directory_path() / "pyxel-io-test" / info->test_suite_name();
			std::filesystem::create_directories(dir);
			auto test_name = std::string{info->name()};
			for (auto& c : test_name) {
				if (c == '/') c = '_';
			}
			return dir / std::format("{}-{}", test_name, name);
		}

		std::filesystem::path file_for(std::string const& format, std::string_view stem) {
			return temp_file(std::format("{}.{}", stem, format == "glb2" ? "glb" : "gltf"));
		}

		geo_active_object door() {
			return {
			    .name = "door",
			    .states = {state("closed"), state("opened").transform("hinge", channel::rotate_y(rad(1.5)))},
			    .actions = {{"Open", "closed", "opened"}, {"Close", "opened", "closed"}},
			};
		}

		// a frame, 10 x 200 x 10 cm, with a leaf in the hinge, 1 m to the
		// right, and a lamp in a group of its own
		gfx::sink door_sink() {
			gfx::group root{};
			auto& frame = root.add_group({.name = "frame"});
			frame.add<gfx::solid_object>(gfx::solid::cube(gfx::cm(10), gfx::cm(200), gfx::cm(10)));
			auto& hinge = frame.add_group({.pos = {.x = gfx::cm(100)}, .name = "hinge"});
			hinge.add<gfx::solid_object>(gfx::solid::cube(gfx::cm(80), gfx::cm(200), gfx::cm(4)));
			frame.add_group({.name = "lamp"}).add(gfx::light{.name = "lamp"});
			frame.add_active_object(door()).set_light_transition("lamp", "150ms");

			gfx::sink out{};
			root.output(out, glm::dmat4{1.0});
			return out;
		}

		// a glTF 2 file with no meshes, only the scene and its root nodes
		std::filesystem::path scene_file(std::string_view scene,
		                                 std::string_view nodes,
		                                 std::string_view node_list = R"({"name": "lamp"}, {"name": "switch"})") {
			auto path = temp_file("scene.gltf");
			std::ofstream{path} << std::format(
			    R"({{"asset": {{"version": "2.0"}}, "scene": 0, "scenes": [{{{}"nodes": [{}]}}], "nodes": [{}]}})",
			    scene, nodes, node_list);
			return path;
		}

		void expect_vec3(glm::vec3 const& actual, glm::vec3 const& expected) {
			EXPECT_NEAR(actual.x, expected.x, 1e-5);
			EXPECT_NEAR(actual.y, expected.y, 1e-5);
			EXPECT_NEAR(actual.z, expected.z, 1e-5);
		}
	}  // namespace

	class import_model_test : public ::testing::TestWithParam<std::string> {};

	TEST_P(import_model_test, nodes_come_in_depth_first_order) {
		auto const path = file_for(GetParam(), "door");
		export_scene("door", door_sink(), gfx::materials{}, GetParam(), path);
		auto const [model, log, notes, sources] = import_model(path);

		ASSERT_FALSE(model.nodes.empty());
		EXPECT_EQ(model.nodes[0].parent, std::nullopt);
		for (size_t index = 1; index < model.nodes.size(); ++index) {
			ASSERT_TRUE(model.nodes[index].parent) << index;
			EXPECT_LT(*model.nodes[index].parent, index);
		}

		auto const frame = model.find_node("frame");
		auto const hinge = model.find_node("hinge");
		auto const lamp = model.find_node("lamp");
		ASSERT_TRUE(frame && hinge && lamp);
		EXPECT_EQ(model.nodes[*hinge].parent, frame);
		EXPECT_EQ(model.nodes[*lamp].parent, frame);
		expect_vec3(model.world_matrices()[*hinge][3], {1.0f, 0.0f, 0.0f});
		EXPECT_EQ(notes, std::vector<interactions::note>{});
	}

	TEST_P(import_model_test, meshes_are_triangles_with_normals) {
		auto const path = file_for(GetParam(), "door");
		export_scene("door", door_sink(), gfx::materials{}, GetParam(), path);
		auto const model = import_model(path).model;

		auto const frame = model.find_node("frame");
		ASSERT_TRUE(frame);
		ASSERT_EQ(model.nodes[*frame].meshes.size(), 1u);
		auto const& mesh = model.meshes[model.nodes[*frame].meshes[0]];
		// six faces of two triangles each
		EXPECT_EQ(mesh.indices.size(), 36u);
		EXPECT_EQ(mesh.normals.size(), mesh.positions.size());
		ASSERT_LT(mesh.material, model.materials.size());

		auto const box = model.bounds();
		ASSERT_FALSE(box.empty());
		expect_vec3(box.size(), {1.8f, 2.0f, 0.1f});
	}

	TEST_P(import_model_test, paints_keep_their_opacity) {
		gfx::materials materials{};
		auto const glass = materials.register_paint("glass", {.color = gfx::rgb(40, 120, 200, 0.4f)});
		auto const wood = materials.register_paint("wood", {.color = gfx::rgb(160, 110, 60)});

		gfx::group root{};
		root.add_group({.name = "pane", .material = glass})
		    .add<gfx::solid_object>(gfx::solid::cube(gfx::cm(80), gfx::cm(120), gfx::cm(1)));
		root.add_group({.pos = {.x = gfx::cm(100)}, .name = "frame", .material = wood})
		    .add<gfx::solid_object>(gfx::solid::cube(gfx::cm(10), gfx::cm(120), gfx::cm(10)));
		gfx::sink out{};
		root.output(out, glm::dmat4{1.0});

		auto const path = file_for(GetParam(), "window");
		export_scene("window", out, materials, GetParam(), path);
		auto const model = import_model(path).model;

		auto const material = [&](std::string_view node) -> gfx::loaded_model::material const* {
			auto const index = model.find_node(node);
			if (!index || model.nodes[*index].meshes.empty()) return nullptr;
			auto const& mesh = model.meshes[model.nodes[*index].meshes[0]];
			if (mesh.material >= model.materials.size()) return nullptr;
			return &model.materials[mesh.material];
		};
		auto const* pane = material("pane");
		auto const* frame = material("frame");
		ASSERT_NE(pane, nullptr);
		ASSERT_NE(frame, nullptr);
		EXPECT_NEAR(pane->base_color.a, 0.4f, 1e-6);
		EXPECT_EQ(pane->alpha, gfx::loaded_model::alpha_mode::blend);
		EXPECT_EQ(frame->base_color.a, 1.0f);
		EXPECT_EQ(frame->alpha, gfx::loaded_model::alpha_mode::opaque);
	}

	TEST_P(import_model_test, paints_keep_their_emissive) {
		// one box for each paint, in a group named after it
		auto const write = [&](std::string_view stem,
		                       std::vector<std::pair<std::string, gfx::materials::paint_opts>> const& paints) {
			gfx::materials materials{};
			gfx::group root{};
			for (auto const& [name, paint] : paints) {
				root.add_group({.name = name, .material = materials.register_paint(name, paint)})
				    .add<gfx::solid_object>(gfx::solid::cube(gfx::cm(10), gfx::cm(10), gfx::cm(10)));
			}
			gfx::sink out{};
			root.output(out, glm::dmat4{1.0});
			auto const path = file_for(GetParam(), stem);
			export_scene(std::string{stem}, out, materials, GetParam(), path);
			return path;
		};
		auto const text_of = [](std::filesystem::path const& path) {
			std::ifstream file{path, std::ios::binary};
			// not through std::istreambuf_iterator: inlined at -O2 and up, it
			// trips GCC's -Wnull-dereference inside <streambuf>
			std::ostringstream buffer{};
			buffer << file.rdbuf();
			return std::move(buffer).str();
		};
		static constexpr std::string_view extension{"KHR_materials_emissive_strength"};

		// the alpha of the emissive color is not used
		auto const path =
		    write("lamp", {{"lamp", {.emissive = gfx::rgb(255, 128, 0, 0.25f), .emissive_strength = 4.0f}},
		                   {"wood", {.color = gfx::rgb(160, 110, 60)}}});
		auto const model = import_model(path).model;
		auto const material = [&](std::string_view name) -> gfx::loaded_model::material const* {
			for (auto const& candidate : model.materials) {
				if (candidate.name == name) return &candidate;
			}
			return nullptr;
		};
		auto const* lamp = material("lamp");
		auto const* wood = material("wood");
		ASSERT_NE(lamp, nullptr);
		ASSERT_NE(wood, nullptr);
		// in linear RGB: 128 in sRGB is about 0.2158
		expect_vec3(lamp->emissive, {1.0f, 0.2158605f, 0.0f});
		EXPECT_FLOAT_EQ(lamp->emissive_strength, 4.0f);
		expect_vec3(wood->emissive, {0.0f, 0.0f, 0.0f});
		EXPECT_FLOAT_EQ(wood->emissive_strength, 1.0f);
		EXPECT_NE(text_of(path).find(extension), std::string::npos);

		// a strength of 1 needs no extension
		auto const plain = write("sign", {{"sign", {.emissive = gfx::rgb(0, 255, 0)}}});
		EXPECT_EQ(text_of(plain).find(extension), std::string::npos);
		auto const sign = import_model(plain).model;
		ASSERT_FALSE(sign.materials.empty());
		expect_vec3(sign.materials[0].emissive, {0.0f, 1.0f, 0.0f});
		EXPECT_FLOAT_EQ(sign.materials[0].emissive_strength, 1.0f);
	}

	TEST_P(import_model_test, objects_find_their_nodes_and_lights) {
		auto const path = file_for(GetParam(), "door");
		export_scene("door", door_sink(), gfx::materials{}, GetParam(), path);
		auto const model = import_model(path).model;

		ASSERT_EQ(model.lights.size(), 1u);
		EXPECT_EQ(model.lights[0].name, "lamp");
		EXPECT_EQ(model.lights[0].node, model.find_node("lamp"));
		EXPECT_EQ(model.nodes[model.lights[0].node].lights, std::vector<size_t>{0u});

		ASSERT_EQ(model.objects.size(), 2u);
		auto const& swing = model.objects[0];
		EXPECT_EQ(swing.object.name, "door");
		ASSERT_EQ(swing.object.groups.size(), 1u);
		EXPECT_EQ(swing.nodes, (std::vector<std::optional<size_t>>{model.find_node("hinge")}));

		auto const& lamp = model.objects[1];
		EXPECT_EQ(lamp.object.kind, object_kind::light);
		EXPECT_EQ(lamp.light, 0u);
		EXPECT_DOUBLE_EQ(lamp.object.light.duration, 0.15);
	}

	TEST_P(import_model_test, area_lights_come_back) {
		gfx::sink out{};
		{
			auto const scope = out.scope("panel");
			out.add_light({.type = gfx::light_type::area,
			               .range = gfx::cm(250),
			               .area = {.shape = gfx::area_shape::rectangle,
			                        .width = gfx::cm(120),
			                        .height = gfx::cm(40),
			                        .spread = gfx::deg(120)}},
			              glm::dmat4{1.0});
		}
		auto const path = file_for(GetParam(), "panel");
		export_scene("panel", out, gfx::materials{}, GetParam(), path);
		auto const model = import_model(path).model;

		ASSERT_EQ(model.lights.size(), 1u);
		auto const& panel = model.lights[0];
		EXPECT_EQ(panel.name, "panel");
		EXPECT_EQ(panel.type, gfx::light_type::area);
		EXPECT_EQ(panel.shape, gfx::area_shape::rectangle);
		EXPECT_FLOAT_EQ(panel.width, 1.2f);
		EXPECT_FLOAT_EQ(panel.height, 0.4f);
		EXPECT_NEAR(panel.spread, std::numbers::pi * 2 / 3, 1e-6);
		ASSERT_TRUE(panel.range);
		EXPECT_FLOAT_EQ(*panel.range, 2.5f);
	}

	TEST(import_model, title_is_the_scene_name) {
		auto const model = import_model(scene_file(R"("name": "Lamp", )", "0")).model;
		EXPECT_EQ(model.title, "Lamp");
	}

	TEST(import_model, title_of_untitled_scene_is_the_root_name) {
		auto const model = import_model(scene_file(R"("name": "Scene", )", "0")).model;
		EXPECT_EQ(model.title, "lamp");
	}

	TEST(import_model, title_of_untitled_scene_with_no_root_is_empty) {
		// two nodes at the top, under the root Assimp makes up
		auto const model = import_model(scene_file("", "0, 1")).model;
		ASSERT_EQ(model.nodes.size(), 3u);
		EXPECT_EQ(model.nodes[0].name, "ROOT");
		EXPECT_EQ(model.title, "");
	}

	TEST(import_model, title_of_unnamed_root_is_the_name_of_its_only_child) {
		// the root the exporter adds, with the model under it
		auto const model = import_model(scene_file("", "0", R"({"children": [1]}, {"name": "Door"})")).model;
		ASSERT_EQ(model.nodes.size(), 2u);
		EXPECT_EQ(model.nodes[0].name, "nodes[0]");
		EXPECT_EQ(model.title, "Door");
	}

	TEST(import_model, title_of_unnamed_root_with_unnamed_child_is_empty) {
		auto const model = import_model(scene_file("", "0", R"({"children": [1]}, {})")).model;
		EXPECT_EQ(model.title, "");
	}

	TEST(import_model, title_of_unnamed_root_with_many_children_is_empty) {
		auto const model =
		    import_model(scene_file("", "0", R"({"children": [1, 2]}, {"name": "lamp"}, {"name": "switch"})")).model;
		EXPECT_EQ(model.title, "");
	}

	TEST(import_model, title_of_root_named_like_nodes_but_not_an_index_is_the_root_name) {
		auto const model =
		    import_model(scene_file("", "0", R"({"name": "nodes[a]", "children": [1]}, {"name": "Door"})")).model;
		EXPECT_EQ(model.title, "nodes[a]");
	}

	TEST_P(import_model_test, sources_are_the_model_and_its_buffers) {
		auto const path = file_for(GetParam(), "door");
		export_scene("door", door_sink(), gfx::materials{}, GetParam(), path);
		auto const sources = import_model(path).sources;

		ASSERT_FALSE(sources.empty());
		auto const model = std::filesystem::weakly_canonical(path);
		EXPECT_EQ(sources[0], (source_file{.path = model, .exists = true, .stats = stats_of(model)}));
		if (GetParam() == "glb2") {
			EXPECT_EQ(sources.size(), 1u);
			return;
		}
		// the buffers of a .gltf, next to it
		ASSERT_EQ(sources.size(), 2u);
		EXPECT_EQ(sources[1].path.extension(), ".bin");
		EXPECT_EQ(sources[1].path.parent_path(), sources[0].path.parent_path());
		EXPECT_TRUE(sources[1].exists);
		EXPECT_EQ(sources[1].stats, stats_of(sources[1].path));
	}

	INSTANTIATE_TEST_SUITE_P(formats, import_model_test, ::testing::Values("glb2", "gltf2"));

	TEST(import_model, sources_have_external_textures) {
		// the texture is looked for next to the model, with the space of
		// its URI decoded
		auto const texture = temp_file("base color.png");
		std::filesystem::remove(texture);
		auto uri = as_str(texture.filename().u8string());
		for (size_t pos = uri.find(' '); pos != std::string::npos; pos = uri.find(' ', pos))
			uri.replace(pos, 1, "%20");

		// one triangle for each of the two materials, or Assimp does not
		// read them; the buffer is a data URI, so no .bin comes up
		auto const path = temp_file("textured.gltf");
		std::ofstream{path} << std::format(
		    R"({{"asset": {{"version": "2.0"}}, "scene": 0, "scenes": [{{"nodes": [0]}}],
		    "nodes": [{{"name": "tile", "mesh": 0}}],
		    "meshes": [{{"primitives": [{{"attributes": {{"POSITION": 0}}, "material": 0}},
		                                {{"attributes": {{"POSITION": 0}}, "material": 1}}]}}],
		    "accessors": [{{"bufferView": 0, "componentType": 5126, "count": 3, "type": "VEC3",
		                   "min": [0, 0, 0], "max": [1, 1, 0]}}],
		    "bufferViews": [{{"buffer": 0, "byteLength": 36}}],
		    "buffers": [{{"byteLength": 36,
		                 "uri": "data:application/octet-stream;base64,AAAAAAAAAAAAAAAAAACAPwAAAAAAAAAAAAAAAAAAgD8AAAAA"}}],
		    "materials": [{{"pbrMetallicRoughness": {{"baseColorTexture": {{"index": 0}}}}}},
		                  {{"pbrMetallicRoughness": {{"baseColorTexture": {{"index": 1}}}}}}],
		    "textures": [{{"source": 0}}, {{"source": 1}}],
		    "images": [{{"uri": "{}"}}, {{"uri": "data:image/png;base64,AAAA"}}]}})",
		    uri);

		auto const model = std::filesystem::weakly_canonical(path);
		auto const expected = std::filesystem::weakly_canonical(texture);
		// the embedded image is no file to watch
		EXPECT_EQ(import_model(path).sources,
		          (std::vector<source_file>{{.path = model, .exists = true, .stats = stats_of(model)},
		                                    {.path = expected, .exists = false}}));

		std::ofstream{texture} << "not really a PNG";
		auto const imported = import_model(path);
		EXPECT_EQ(imported.sources,
		          (std::vector<source_file>{{.path = model, .exists = true, .stats = stats_of(model)},
		                                    {.path = expected, .exists = true, .stats = stats_of(expected)}}));
		// neither image decodes, so the materials keep their colors only
		EXPECT_TRUE(imported.model.images.empty());
		// the glTF 2 importer adds a default material after the ones of the file
		ASSERT_GE(imported.model.materials.size(), 2u);
		EXPECT_EQ(imported.model.materials[0].base_color_texture, std::nullopt);
		EXPECT_EQ(imported.model.materials[1].base_color_texture, std::nullopt);
	}

	namespace {
		// a 2 x 2 image: red, green / blue, half-transparent white
		std::vector<unsigned char> const checker_pixels{
		    255, 0, 0,   255, 0,   255, 0,   255,  //
		    0,   0, 255, 255, 255, 255, 255, 128,
		};

		std::string checker_png() {
			std::string result{};
			stbi_write_png_to_func(
			    [](void* context, void* data, int size) {
				    static_cast<std::string*>(context)->append(static_cast<char const*>(data),
				                                               static_cast<size_t>(size));
			    },
			    &result, 2, 2, 4, checker_pixels.data(), 2 * 4);
			return result;
		}

		std::string base64(std::string_view bytes) {
			static constexpr std::string_view digits{
			    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"};
			std::string result{};
			for (size_t index = 0; index < bytes.size(); index += 3) {
				auto const byte_at = [bytes](size_t at) -> std::uint32_t {
					return static_cast<unsigned char>(bytes[at]);
				};
				std::uint32_t chunk = byte_at(index) << 16;
				if (index + 1 < bytes.size()) chunk |= byte_at(index + 1) << 8;
				if (index + 2 < bytes.size()) chunk |= byte_at(index + 2);
				result.push_back(digits[chunk >> 18 & 63]);
				result.push_back(digits[chunk >> 12 & 63]);
				result.push_back(index + 1 < bytes.size() ? digits[chunk >> 6 & 63] : '=');
				result.push_back(index + 2 < bytes.size() ? digits[chunk & 63] : '=');
			}
			return result;
		}

		// One triangle for each of two materials, with the same texture
		// coordinates in both sets, and the buffer in a data URI. The first
		// material reads `image_uri` through a sampler, the second reads it
		// from the second set, with no sampler, and has the image as its
		// metallic-roughness map, from the second set, as its occlusion map,
		// at half the strength, as its emissive map, four times as strong as
		// its factor, and, from the second set, as its normal map, twice as
		// steep. `transform` goes, as the
		// KHR_texture_transform of the first texture, into its extensions.
		std::string textured_gltf(std::string_view image_uri, std::string_view transform = {}) {
			auto const extensions = transform.empty()
			                            ? std::string{}
			                            : std::format(R"(, "extensions": {{"KHR_texture_transform": {}}})", transform);
			std::array<float, 15> const vertices{
			    0, 0, 0, 1,     0, 0, 0, 1, 0,  // POSITION
			    0, 0, 1, 0.25f, 0, 1,           // TEXCOORD_0 and _1
			};
			std::string const buffer{reinterpret_cast<char const*>(vertices.data()), sizeof(vertices)};
			return std::format(
			    R"({{"asset": {{"version": "2.0"}}, "scene": 0, "scenes": [{{"nodes": [0]}}],
			    "nodes": [{{"name": "tile", "mesh": 0}}],
			    "meshes": [{{"primitives": [
			      {{"attributes": {{"POSITION": 0, "TEXCOORD_0": 1, "TEXCOORD_1": 1}}, "material": 0}},
			      {{"attributes": {{"POSITION": 0, "TEXCOORD_0": 1, "TEXCOORD_1": 1}}, "material": 1}}]}}],
			    "accessors": [
			      {{"bufferView": 0, "componentType": 5126, "count": 3, "type": "VEC3",
			        "min": [0, 0, 0], "max": [1, 1, 0]}},
			      {{"bufferView": 1, "componentType": 5126, "count": 3, "type": "VEC2"}}],
			    "bufferViews": [{{"buffer": 0, "byteLength": 36}},
			                    {{"buffer": 0, "byteOffset": 36, "byteLength": 24}}],
			    "buffers": [{{"byteLength": 60, "uri": "data:application/octet-stream;base64,{}"}}],
			    "extensionsUsed": ["KHR_texture_transform", "KHR_materials_emissive_strength"],
			    "materials": [{{"pbrMetallicRoughness": {{"baseColorTexture": {{"index": 0{}}}}}}},
			                  {{"pbrMetallicRoughness": {{"baseColorTexture": {{"index": 1, "texCoord": 1}},
			                                             "metallicRoughnessTexture": {{"index": 1}}}},
			                   "occlusionTexture": {{"index": 1, "texCoord": 1, "strength": 0.5}},
			                   "emissiveTexture": {{"index": 1}}, "emissiveFactor": [1, 0.5, 0.25],
			                   "normalTexture": {{"index": 1, "texCoord": 1, "scale": 2}},
			                   "extensions": {{"KHR_materials_emissive_strength": {{"emissiveStrength": 4}}}}}}],
			    "samplers": [{{"magFilter": 9728, "minFilter": 9985, "wrapS": 33071, "wrapT": 33648}}],
			    "textures": [{{"source": 0, "sampler": 0}}, {{"source": 0}}],
			    "images": [{{"uri": "{}"}}]}})",
			    base64(buffer), extensions, image_uri);
		}

		void expect_checker_model(gfx::loaded_model const& model) {
			using gfx::loaded_model;

			// one image, however many textures use it
			ASSERT_EQ(model.images.size(), 1u);
			EXPECT_EQ(model.images[0].width, 2u);
			EXPECT_EQ(model.images[0].height, 2u);
			EXPECT_EQ(model.images[0].pixels,
			          (std::vector<std::uint8_t>{checker_pixels.begin(), checker_pixels.end()}));

			ASSERT_GE(model.materials.size(), 2u);  // and the default one
			EXPECT_EQ(model.materials[0].base_color_texture,
			          (loaded_model::texture{.image = 0,
			                                 .uv_set = 0,
			                                 .sampling = {
			                                     .wrap_u = loaded_model::wrap::clamp_to_edge,
			                                     .wrap_v = loaded_model::wrap::mirrored_repeat,
			                                     .mag = loaded_model::filter::nearest,
			                                     .min = loaded_model::filter::linear,
			                                     .mip = loaded_model::filter::nearest,
			                                 }}));
			// with no sampler, the texture repeats, with the trilinear filtering
			EXPECT_EQ(model.materials[1].base_color_texture, (loaded_model::texture{.image = 0, .uv_set = 1}));
			// the other maps of the material, with the same image
			EXPECT_EQ(model.materials[1].metallic_roughness_texture, (loaded_model::texture{.image = 0}));
			EXPECT_EQ(model.materials[1].occlusion_texture, (loaded_model::texture{.image = 0, .uv_set = 1}));
			EXPECT_EQ(model.materials[1].occlusion_strength, 0.5f);
			EXPECT_EQ(model.materials[0].metallic_roughness_texture, std::nullopt);
			EXPECT_EQ(model.materials[0].occlusion_texture, std::nullopt);
			EXPECT_EQ(model.materials[0].occlusion_strength, 1.0f);
			EXPECT_EQ(model.materials[1].emissive_texture, loaded_model::texture{.image = 0});
			EXPECT_EQ(model.materials[1].emissive, (glm::vec3{1, 0.5f, 0.25f}));
			EXPECT_EQ(model.materials[1].emissive_strength, 4.0f);
			EXPECT_EQ(model.materials[0].emissive_texture, std::nullopt);
			EXPECT_EQ(model.materials[0].emissive, glm::vec3{0.0f});
			EXPECT_EQ(model.materials[0].emissive_strength, 1.0f);
			EXPECT_EQ(model.materials[1].normal_texture, (loaded_model::texture{.image = 0, .uv_set = 1}));
			EXPECT_EQ(model.materials[1].normal_scale, 2.0f);
			EXPECT_EQ(model.materials[0].normal_texture, std::nullopt);
			EXPECT_EQ(model.materials[0].normal_scale, 1.0f);

			// as the file has them: Assimp turns V upside down, and the
			// importer turns it back
			ASSERT_EQ(model.meshes.size(), 2u);
			std::vector<glm::vec2> const uvs{{0, 0}, {1, 0.25f}, {0, 1}};
			EXPECT_EQ(model.meshes[0].uvs[0], uvs);
			EXPECT_EQ(model.meshes[0].uvs[1], uvs);

			// no tangents in the file: the mesh with the normal map gets
			// them from its set; V goes up the triangle, so the bitangent,
			// up the image, goes down it, against cross(normal, tangent)
			EXPECT_TRUE(model.meshes[0].tangents.empty());
			auto const tangent = glm::normalize(glm::vec3{1, -0.25f, 0});
			ASSERT_EQ(model.meshes[1].tangents.size(), 3u);
			for (auto const& actual : model.meshes[1].tangents) {
				EXPECT_NEAR(actual.x, tangent.x, 1e-6f);
				EXPECT_NEAR(actual.y, tangent.y, 1e-6f);
				EXPECT_NEAR(actual.z, tangent.z, 1e-6f);
				EXPECT_EQ(actual.w, -1.0f);
			}
		}

		// One triangle with the normals and the tangents in the file, all of
		// them (0, 1, 0, -1), with `image_uri` as its normal map.
		std::string tangents_gltf(std::string_view image_uri) {
			std::array<float, 30> const vertices{
			    0, 0, 0, 1,  0, 0, 0, 1,  0,            // POSITION
			    0, 0, 1, 0,  0, 1, 0, 0,  1,            // NORMAL
			    0, 1, 0, -1, 0, 1, 0, -1, 0, 1, 0, -1,  // TANGENT
			};
			std::array<float, 6> const uvs{0, 0, 1, 0, 0, 1};
			std::string buffer{reinterpret_cast<char const*>(vertices.data()), sizeof(vertices)};
			buffer.append(reinterpret_cast<char const*>(uvs.data()), sizeof(uvs));
			return std::format(
			    R"({{"asset": {{"version": "2.0"}}, "scene": 0, "scenes": [{{"nodes": [0]}}],
			    "nodes": [{{"name": "tile", "mesh": 0}}],
			    "meshes": [{{"primitives": [{{"attributes":
			      {{"POSITION": 0, "NORMAL": 1, "TANGENT": 2, "TEXCOORD_0": 3}}, "material": 0}}]}}],
			    "accessors": [
			      {{"bufferView": 0, "componentType": 5126, "count": 3, "type": "VEC3",
			        "min": [0, 0, 0], "max": [1, 1, 0]}},
			      {{"bufferView": 1, "componentType": 5126, "count": 3, "type": "VEC3"}},
			      {{"bufferView": 2, "componentType": 5126, "count": 3, "type": "VEC4"}},
			      {{"bufferView": 3, "componentType": 5126, "count": 3, "type": "VEC2"}}],
			    "bufferViews": [{{"buffer": 0, "byteLength": 36}},
			                    {{"buffer": 0, "byteOffset": 36, "byteLength": 36}},
			                    {{"buffer": 0, "byteOffset": 72, "byteLength": 48}},
			                    {{"buffer": 0, "byteOffset": 120, "byteLength": 24}}],
			    "buffers": [{{"byteLength": 144, "uri": "data:application/octet-stream;base64,{}"}}],
			    "materials": [{{"normalTexture": {{"index": 0}}}}],
			    "textures": [{{"source": 0}}],
			    "images": [{{"uri": "{}"}}]}})",
			    base64(buffer), image_uri);
		}
	}  // namespace

	TEST(import_model, base_color_texture_from_a_file) {
		auto const image = temp_file("checker.png");
		std::ofstream{image, std::ios::binary} << checker_png();
		auto const path = temp_file("checker.gltf");
		std::ofstream{path} << textured_gltf(as_str(image.filename().u8string()));
		expect_checker_model(import_model(path).model);
	}

	TEST(import_model, tangents_as_the_file_has_them) {
		auto const image = temp_file("checker.png");
		std::ofstream{image, std::ios::binary} << checker_png();
		auto const path = temp_file("tangents.gltf");
		std::ofstream{path} << tangents_gltf(as_str(image.filename().u8string()));
		auto const model = import_model(path).model;

		ASSERT_GE(model.materials.size(), 1u);
		EXPECT_EQ(model.materials[0].normal_texture, gfx::loaded_model::texture{.image = 0});
		ASSERT_EQ(model.meshes.size(), 1u);
		EXPECT_EQ(model.meshes[0].tangents, (std::vector<glm::vec4>(3, {0, 1, 0, -1})));
	}

	TEST(import_model, texture_transform_as_the_file_has_it) {
		auto const image = temp_file("checker.png");
		std::ofstream{image, std::ios::binary} << checker_png();
		auto const uri = as_str(image.filename().u8string());

		struct transformed {
			std::string_view json;
			gfx::loaded_model::uv_transform expected;
		};
		transformed const cases[] = {
		    // V upside down, as some exporters write it
		    {R"({"offset": [0, 1], "scale": [1, -1]})", {.offset = {0, 1}, .scale = {1, -1}}},
		    {R"({"offset": [0.25, 0.5], "rotation": 0.3, "scale": [2, 0.5]})",
		     {.offset = {0.25f, 0.5f}, .rotation = 0.3f, .scale = {2, 0.5f}}},
		};
		for (auto const& [json, expected] : cases) {
			SCOPED_TRACE(json);
			auto const path = temp_file("transformed.gltf");
			std::ofstream{path} << textured_gltf(uri, json);
			auto const model = import_model(path).model;
			ASSERT_GE(model.materials.size(), 2u);
			ASSERT_TRUE(model.materials[0].base_color_texture);
			auto const& actual = model.materials[0].base_color_texture->transform;
			EXPECT_NEAR(actual.offset.x, expected.offset.x, 1e-6);
			EXPECT_NEAR(actual.offset.y, expected.offset.y, 1e-6);
			EXPECT_NEAR(actual.rotation, expected.rotation, 1e-6);
			EXPECT_NEAR(actual.scale.x, expected.scale.x, 1e-6);
			EXPECT_NEAR(actual.scale.y, expected.scale.y, 1e-6);
			// a texture without the extension keeps the identity
			ASSERT_TRUE(model.materials[1].base_color_texture);
			EXPECT_EQ(model.materials[1].base_color_texture->transform, gfx::loaded_model::uv_transform{});
		}
	}

	TEST(import_model, min_filter_as_the_sampler_has_it) {
		using enum gfx::loaded_model::filter;
		auto const image = temp_file("checker.png");
		std::ofstream{image, std::ios::binary} << checker_png();
		auto const uri = as_str(image.filename().u8string());

		struct filtered {
			int gl;
			gfx::loaded_model::filter min;
			std::optional<gfx::loaded_model::filter> mip;
		};
		filtered const cases[] = {
		    {9728, nearest, std::nullopt},  // NEAREST
		    {9729, linear, std::nullopt},   // LINEAR
		    {9984, nearest, nearest},       // NEAREST_MIPMAP_NEAREST
		    {9985, linear, nearest},        // LINEAR_MIPMAP_NEAREST
		    {9986, nearest, linear},        // NEAREST_MIPMAP_LINEAR
		    {9987, linear, linear},         // LINEAR_MIPMAP_LINEAR
		};
		for (auto const& [gl, min, mip] : cases) {
			SCOPED_TRACE(gl);
			auto text = textured_gltf(uri);
			auto const pos = text.find(R"("minFilter": 9985)");
			ASSERT_NE(pos, std::string::npos);
			text.replace(pos, 17, std::format(R"("minFilter": {})", gl));

			auto const path = temp_file("filtered.gltf");
			std::ofstream{path} << text;
			auto const model = import_model(path).model;
			ASSERT_GE(model.materials.size(), 1u);
			ASSERT_TRUE(model.materials[0].base_color_texture);
			auto const& sampling = model.materials[0].base_color_texture->sampling;
			EXPECT_EQ(sampling.min, min);
			EXPECT_EQ(sampling.mip, mip);
		}
	}

	TEST(images, embedded_texels_are_rgba) {
		aiTexture texture{};
		texture.mWidth = 2;
		texture.mHeight = 1;
		// freed by the texture
		texture.pcData = new aiTexel[2]{{.b = 3, .g = 2, .r = 1, .a = 4}, {.b = 7, .g = 6, .r = 5, .a = 8}};

		auto const image = images::from_embedded(texture, "raw");
		ASSERT_TRUE(image);
		EXPECT_EQ(image->name, "raw");
		EXPECT_EQ(image->width, 2u);
		EXPECT_EQ(image->height, 1u);
		EXPECT_EQ(image->pixels, (std::vector<std::uint8_t>{1, 2, 3, 4, 5, 6, 7, 8}));
	}

	TEST(import_model, base_color_texture_embedded) {
		auto const path = temp_file("embedded.gltf");
		std::ofstream{path} << textured_gltf("data:image/png;base64," + base64(checker_png()));
		expect_checker_model(import_model(path).model);
	}

	TEST(import_model, alpha_follows_the_alpha_mode) {
		// one triangle for each material, or Assimp does not read them
		auto const path = temp_file("alpha.gltf");
		std::ofstream{path} << R"({"asset": {"version": "2.0"}, "scene": 0, "scenes": [{"nodes": [0]}],
		    "nodes": [{"name": "tile", "mesh": 0}],
		    "meshes": [{"primitives": [{"attributes": {"POSITION": 0}, "material": 0},
		                               {"attributes": {"POSITION": 0}, "material": 1},
		                               {"attributes": {"POSITION": 0}, "material": 2},
		                               {"attributes": {"POSITION": 0}, "material": 3},
		                               {"attributes": {"POSITION": 0}, "material": 4},
		                               {"attributes": {"POSITION": 0}, "material": 5}]}],
		    "accessors": [{"bufferView": 0, "componentType": 5126, "count": 3, "type": "VEC3",
		                   "min": [0, 0, 0], "max": [1, 1, 0]}],
		    "bufferViews": [{"buffer": 0, "byteLength": 36}],
		    "buffers": [{"byteLength": 36,
		                 "uri": "data:application/octet-stream;base64,AAAAAAAAAAAAAAAAAACAPwAAAAAAAAAAAAAAAAAAgD8AAAAA"}],
		    "materials": [
		      {"name": "default", "pbrMetallicRoughness": {"baseColorFactor": [1, 0, 0, 0.5]}},
		      {"name": "opaque", "alphaMode": "OPAQUE", "pbrMetallicRoughness": {"baseColorFactor": [1, 0, 0, 0.5]}},
		      {"name": "blend", "alphaMode": "BLEND", "pbrMetallicRoughness": {"baseColorFactor": [1, 0, 0, 0.5]}},
		      {"name": "kept", "alphaMode": "MASK", "pbrMetallicRoughness": {"baseColorFactor": [1, 0, 0, 0.5]}},
		      {"name": "cut", "alphaMode": "MASK", "pbrMetallicRoughness": {"baseColorFactor": [1, 0, 0, 0.4]}},
		      {"name": "low cutoff", "alphaMode": "MASK", "alphaCutoff": 0.25,
		       "pbrMetallicRoughness": {"baseColorFactor": [1, 0, 0, 0.3]}}]})";

		auto const model = import_model(path).model;
		using enum gfx::loaded_model::alpha_mode;
		struct alpha_of {
			gfx::loaded_model::alpha_mode mode;
			float alpha;
			float cutoff;
			bool operator==(alpha_of const&) const = default;
		};
		auto const alpha = [&](std::string_view name) -> std::optional<alpha_of> {
			for (auto const& material : model.materials) {
				if (material.name == name)
					return alpha_of{material.alpha, material.base_color.a, material.alpha_cutoff};
			}
			return std::nullopt;
		};

		// the alpha stays as the file has it, whatever the mode does with it
		EXPECT_EQ(alpha("default"), (alpha_of{opaque, 0.5f, 0.5f}));
		EXPECT_EQ(alpha("opaque"), (alpha_of{opaque, 0.5f, 0.5f}));
		EXPECT_EQ(alpha("blend"), (alpha_of{blend, 0.5f, 0.5f}));
		EXPECT_EQ(alpha("kept"), (alpha_of{mask, 0.5f, 0.5f}));
		EXPECT_EQ(alpha("cut"), (alpha_of{mask, 0.4f, 0.5f}));
		EXPECT_EQ(alpha("low cutoff"), (alpha_of{mask, 0.3f, 0.25f}));
	}

	TEST(import_model, sources_have_missing_material_library) {
		auto const path = temp_file("triangle.obj");
		auto const library = temp_file("missing.mtl");
		std::filesystem::remove(library);
		std::ofstream{path} << std::format("mtllib {}\nv 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n",
		                                   as_str(library.filename().u8string()));

		auto const sources = import_model(path).sources;
		ASSERT_FALSE(sources.empty());
		EXPECT_EQ(sources[0].path, std::filesystem::weakly_canonical(path));
		EXPECT_THAT(sources, ::testing::Contains(
		                         source_file{.path = std::filesystem::weakly_canonical(library), .exists = false}));
	}

	TEST(import_model, shininess_turns_into_roughness) {
		auto const library = temp_file("phong.mtl");
		std::ofstream{library} << "newmtl shiny\nKd 1 0 0\nNs 250\n"
		                          "newmtl dull\nKd 0 1 0\nNs 0\n";
		auto const path = temp_file("phong.obj");
		std::ofstream{path} << std::format(
		    "mtllib {}\nv 0 0 0\nv 1 0 0\nv 0 1 0\nusemtl shiny\nf 1 2 3\nusemtl dull\nf 1 3 2\n",
		    as_str(library.filename().u8string()));

		auto const model = import_model(path).model;
		auto const roughness = [&](std::string_view name) -> std::optional<float> {
			for (auto const& material : model.materials) {
				if (material.name == name) return material.roughness;
			}
			return std::nullopt;
		};
		// 1 - sqrt(250 / 1000)
		ASSERT_TRUE(roughness("shiny"));
		EXPECT_NEAR(*roughness("shiny"), 0.5f, 1e-6);
		EXPECT_EQ(roughness("dull"), 1.0f);
	}

	TEST(shininess, inverts_roughness) {
		for (auto const roughness : {0.0f, 0.25f, 0.5f, 0.8f, 1.0f})
			EXPECT_NEAR(shininess::to_roughness(shininess::from_roughness(roughness)), roughness, 1e-6) << roughness;
		EXPECT_EQ(shininess::from_roughness(0.0f), shininess::max);
		EXPECT_EQ(shininess::from_roughness(1.0f), 0.0f);
		// out of range
		EXPECT_EQ(shininess::from_roughness(-1.0f), shininess::max);
		EXPECT_EQ(shininess::to_roughness(5000.0f), 0.0f);
	}

	TEST(import_model, missing_file_throws_with_the_file_as_source) {
		auto const path = temp_file("missing.glb");
		std::filesystem::remove(path);
		try {
			import_model(path);
			FAIL() << "import_model() did not throw";
		} catch (import_error const& error) {
			EXPECT_EQ(error.sources(),
			          (std::vector<source_file>{{.path = std::filesystem::weakly_canonical(path), .exists = false}}));
		}
	}

	// Assimp validates the scene, and refuses one with two lights of one
	// name: the whole import fails, before the rules could drop anything
	// (see Names in docs/model-interactions.md)
	TEST(import_model, lights_sharing_a_name_fail_the_import) {
		auto const path = temp_file("twin-lights.gltf");
		std::ofstream{path} << R"({"asset": {"version": "2.0"}, "scene": 0, "scenes": [{"nodes": [0, 1]}],
	"extensionsUsed": ["KHR_lights_punctual"],
	"extensions": {"KHR_lights_punctual": {"lights": [{"type": "point"}, {"type": "point"}]}},
	"nodes": [
		{"name": "lamp", "extensions": {"KHR_lights_punctual": {"light": 0}}},
		{"name": "lamp", "extensions": {"KHR_lights_punctual": {"light": 1}}}
	]})";

		try {
			import_model(path);
			FAIL() << "import_model() did not throw";
		} catch (import_error const& error) {
			// Assimp names the lights by their indices only
			EXPECT_THAT(error.what(), ::testing::HasSubstr("has the same name as"));
		}
	}

	TEST(import_model, missing_buffer_throws_with_the_buffer_as_source) {
		auto const path = file_for("gltf2", "door");
		export_scene("door", door_sink(), gfx::materials{}, "gltf2", path);
		auto const sources = import_model(path).sources;
		ASSERT_EQ(sources.size(), 2u);
		std::filesystem::remove(sources[1].path);

		try {
			import_model(path);
			FAIL() << "import_model() did not throw";
		} catch (import_error const& error) {
			// the buffer shows up again, and the copy of the exception
			// shares the list
			auto const copy = error;
			EXPECT_EQ(copy.sources(),
			          (std::vector<source_file>{sources[0], {.path = sources[1].path, .exists = false}}));
		}
	}

	TEST(import_log, takes_no_streams) {
		std::vector<log_line> lines{};
		import_log::capture const capture{lines};
		auto* logger = Assimp::DefaultLogger::get();
		EXPECT_FALSE(logger->attachStream(nullptr, Assimp::Logger::Warn));
		EXPECT_FALSE(logger->detachStream(nullptr, Assimp::Logger::Warn));

		logger->warn("captured");
		auto const severity = logger->getLogSeverity();
		logger->setLogSeverity(Assimp::Logger::VERBOSE);
		logger->verboseDebug("verbose");
		logger->setLogSeverity(severity);
		EXPECT_EQ(lines, (std::vector<log_line>{{.level = log_line::warning, .text = "captured"},
		                                        {.level = log_line::verbose, .text = "verbose"}}));
	}
}  // namespace pyxel::io::testing
