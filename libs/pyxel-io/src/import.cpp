// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <assimp/GltfMaterial.h>
#include <assimp/config.h>
#include <assimp/material.h>
#include <assimp/postprocess.h>
#include <assimp/scene.h>
#include <assimp/Importer.hpp>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <format>
#include <map>
#include <memory>
#include <numbers>
#include <optional>
#include <pyxel/base/str.hpp>
#include <pyxel/gfx/loaded_model.hpp>
#include <pyxel/io/import.hpp>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>
#include "gltf2.hpp"
#include "images.hpp"
#include "import_log.hpp"
#include "shininess.hpp"
#include "sources.hpp"
#include "tangents.hpp"

namespace pyxel::io {
	namespace {
		using gfx::loaded_model;

		// Assimp is row-major, glm is column-major (m[column][row])
		glm::mat4 to_glm(aiMatrix4x4 const& m) noexcept {
			return {m.a1, m.b1, m.c1, m.d1,  //
			        m.a2, m.b2, m.c2, m.d2,  //
			        m.a3, m.b3, m.c3, m.d3,  //
			        m.a4, m.b4, m.c4, m.d4};
		}

		glm::vec3 to_glm(aiVector3D const& v) noexcept { return {v.x, v.y, v.z}; }
		glm::vec3 to_glm(aiColor3D const& c) noexcept { return {c.r, c.g, c.b}; }

		template <typename Value>
		std::optional<Value> meta(aiNode const& node, char const* key) {
			Value result{};
			if (!node.mMetaData || !node.mMetaData->Get(key, result)) return std::nullopt;
			return result;
		}

		// the root first, every parent before its children, the children in
		// their order
		void add_nodes(aiNode const& root, loaded_model& model, std::vector<aiNode const*>& sources) {
			struct pending {
				aiNode const* node;
				std::optional<size_t> parent;
			};
			std::vector<pending> stack{{&root, std::nullopt}};
			while (!stack.empty()) {
				auto const [source, parent] = stack.back();
				stack.pop_back();

				auto const index = model.nodes.size();
				auto& node = model.nodes.emplace_back();
				node.parent = parent;
				node.name = source->mName.C_Str();
				node.local = to_glm(source->mTransformation);
				node.meshes.assign(source->mMeshes, source->mMeshes + source->mNumMeshes);
				sources.push_back(source);

				for (auto child = source->mNumChildren; child-- > 0;)
					stack.push_back({source->mChildren[child], index});
			}
		}

		loaded_model::mesh to_mesh(aiMesh const& source) {
			loaded_model::mesh result{.material = source.mMaterialIndex};
			result.positions.reserve(source.mNumVertices);
			for (unsigned index = 0; index < source.mNumVertices; ++index)
				result.positions.push_back(to_glm(source.mVertices[index]));
			if (source.mNormals) {
				result.normals.reserve(source.mNumVertices);
				for (unsigned index = 0; index < source.mNumVertices; ++index)
					result.normals.push_back(to_glm(source.mNormals[index]));
			}
			// The glTF 2 importer keeps the TANGENT of the file as it is,
			// with a bitangent of cross(normal, tangent) · w next to it.
			// Its own CalcTangentSpace is not used: it runs after FlipUVs,
			// with the bitangents going down the image, not up.
			if (source.mNormals && source.mTangents && source.mBitangents) {
				result.tangents.reserve(source.mNumVertices);
				for (unsigned index = 0; index < source.mNumVertices; ++index) {
					auto const normal = to_glm(source.mNormals[index]);
					auto const tangent = to_glm(source.mTangents[index]);
					auto const bitangent = to_glm(source.mBitangents[index]);
					result.tangents.emplace_back(tangent, tangents::handedness(normal, tangent, bitangent));
				}
			}
			for (size_t channel = 0; channel < loaded_model::uv_sets; ++channel) {
				auto const* uvs = source.mTextureCoords[channel];
				if (!uvs) continue;
				auto& target = result.uvs[channel];
				target.reserve(source.mNumVertices);
				for (unsigned index = 0; index < source.mNumVertices; ++index)
					target.push_back({uvs[index].x, uvs[index].y});
			}
			// points and lines are left out
			for (unsigned index = 0; index < source.mNumFaces; ++index) {
				auto const& face = source.mFaces[index];
				if (face.mNumIndices != 3) continue;
				result.indices.insert(result.indices.end(), face.mIndices, face.mIndices + 3);
			}
			return result;
		}

		loaded_model::wrap to_wrap(int mode) noexcept {
			switch (mode) {
				case aiTextureMapMode_Clamp:
					return loaded_model::wrap::clamp_to_edge;
				case aiTextureMapMode_Mirror:
					return loaded_model::wrap::mirrored_repeat;
				default:
					break;
			}
			return loaded_model::wrap::repeat;
		}

		// the filters of glTF 2, as the samplers have them
		namespace gl {
			inline constexpr int nearest = 9728;
			inline constexpr int nearest_mipmap_nearest = 9984;
			inline constexpr int linear_mipmap_nearest = 9985;
			inline constexpr int nearest_mipmap_linear = 9986;
			inline constexpr int linear_mipmap_linear = 9987;
		}  // namespace gl

		loaded_model::sampler to_sampler(aiMaterial const& source, aiTextureType type, unsigned index) {
			using enum loaded_model::filter;
			loaded_model::sampler result{};
			if (int mode{}; source.Get(AI_MATKEY_MAPPINGMODE_U(type, index), mode) == aiReturn_SUCCESS)
				result.wrap_u = to_wrap(mode);
			if (int mode{}; source.Get(AI_MATKEY_MAPPINGMODE_V(type, index), mode) == aiReturn_SUCCESS)
				result.wrap_v = to_wrap(mode);
			if (int mag{}; source.Get(AI_MATKEY_GLTF_MAPPINGFILTER_MAG(type, index), mag) == aiReturn_SUCCESS)
				result.mag = mag == gl::nearest ? nearest : linear;
			if (int min{}; source.Get(AI_MATKEY_GLTF_MAPPINGFILTER_MIN(type, index), min) == aiReturn_SUCCESS) {
				switch (min) {
					case gl::nearest:
						result.min = nearest;
						result.mip = std::nullopt;
						break;
					case gl::nearest_mipmap_nearest:
						result.min = nearest;
						result.mip = nearest;
						break;
					case gl::linear_mipmap_nearest:
						result.min = linear;
						result.mip = nearest;
						break;
					case gl::nearest_mipmap_linear:
						result.min = nearest;
						result.mip = linear;
						break;
					case gl::linear_mipmap_linear:
						result.min = linear;
						result.mip = linear;
						break;
					default:  // LINEAR
						result.min = linear;
						result.mip = std::nullopt;
						break;
				}
			}
			return result;
		}

		// KHR_texture_transform, from what Assimp makes of it. Its glTF 2
		// importer keeps the scale, negates the rotation, and moves the
		// offset to Assimp's bottom-left origin, with the rotation around
		// the middle of the image; FlipUVs then negates the rotation and
		// the Y of the translation again. This undoes both (see
		// SetMaterialTextureProperty in glTF2Importer.cpp and
		// FlipUVsProcess::ProcessMaterial in ConvertToLHProcess.cpp).
		loaded_model::uv_transform from_assimp(aiUVTransform const& source) noexcept {
			auto const sx = static_cast<float>(source.mScaling.x);
			auto const sy = static_cast<float>(source.mScaling.y);
			auto const rotation = static_cast<float>(source.mRotation);
			auto const cos = std::cos(rotation);
			auto const sin = std::sin(rotation);
			return {
			    .offset = {static_cast<float>(source.mTranslation.x) - 0.5f * sx * (-cos + sin + 1.0f),
			               0.5f * sy * (sin + cos - 1.0f) + 1.0f - sy + static_cast<float>(source.mTranslation.y)},
			    .rotation = rotation,
			    .scale = {sx, sy},
			};
		}

		// Reads the images of the textures, each one once, however many
		// materials use it.
		class texture_reader {
		public:
			texture_reader(aiScene const& scene,
			               std::filesystem::path model_dir,
			               bool uri_paths,
			               std::vector<loaded_model::image>& images)
			    : scene_{scene}, model_dir_{std::move(model_dir)}, uri_paths_{uri_paths}, images_{images} {}

			// the texts are glTF 2 URIs, and the material keys are the ones
			// of its importer
			bool gltf() const noexcept { return uri_paths_; }

			// the texture of the type at the index; empty, if there is none,
			// or if its image cannot be read
			std::optional<loaded_model::texture> read(aiMaterial const& source,
			                                          aiTextureType type,
			                                          unsigned index = 0) {
				aiString name{};
				if (source.GetTexture(type, index, &name) != aiReturn_SUCCESS) return std::nullopt;
				auto const image = image_of(name.C_Str());
				if (!image) return std::nullopt;

				loaded_model::texture result{.image = *image, .sampling = to_sampler(source, type, index)};
				if (int set{}; source.Get(AI_MATKEY_UVWSRC(type, index), set) == aiReturn_SUCCESS && set > 0)
					result.uv_set = static_cast<size_t>(set);
				// the other formats mean something else by it
				if (aiUVTransform transform{};
				    uri_paths_ && source.Get(AI_MATKEY_UVTRANSFORM(type, index), transform) == aiReturn_SUCCESS)
					result.transform = from_assimp(transform);
				return result;
			}

		private:
			std::optional<size_t> image_of(std::string const& name) {
				if (auto const it = known_.find(name); it != known_.end()) return it->second;

				std::optional<loaded_model::image> image{};
				if (auto const* embedded = scene_.GetEmbeddedTexture(name.c_str())) {
					image = images::from_embedded(*embedded, name);
				} else if (auto const path = sources::texture_file(scene_, name, model_dir_, uri_paths_)) {
					image = images::read(*path, name);
				}

				std::optional<size_t> index{};
				if (image) {
					index = images_.size();
					images_.push_back(std::move(*image));
				}
				known_.emplace(name, index);
				return index;
			}

			aiScene const& scene_;
			std::filesystem::path model_dir_;
			bool uri_paths_;
			std::vector<loaded_model::image>& images_;
			// by the name the materials use, with the images which cannot be
			// read, too, so they are tried once
			std::map<std::string, std::optional<size_t>> known_{};
		};

		loaded_model::material to_material(aiMaterial const& source, texture_reader& textures) {
			loaded_model::material result{};
			if (aiString name{}; source.Get(AI_MATKEY_NAME, name) == aiReturn_SUCCESS) result.name = name.C_Str();

			// the base color of glTF 2 carries the opacity; other formats
			// have a diffuse color and an opacity of their own
			if (aiColor4D base{}; source.Get(AI_MATKEY_BASE_COLOR, base) == aiReturn_SUCCESS) {
				result.base_color = {base.r, base.g, base.b, base.a};
			} else {
				if (aiColor4D diffuse{}; source.Get(AI_MATKEY_COLOR_DIFFUSE, diffuse) == aiReturn_SUCCESS)
					result.base_color = {diffuse.r, diffuse.g, diffuse.b, 1.0f};
				if (float opacity{}; source.Get(AI_MATKEY_OPACITY, opacity) == aiReturn_SUCCESS)
					result.base_color.a = opacity;
			}

			// The alpha stays as the file has it; the mode says what it
			// does. The glTF 2 importer always gives the mode, OPAQUE when
			// the file has none; the other formats blend a material which
			// is not fully opaque.
			using enum loaded_model::alpha_mode;
			if (aiString mode{}; source.Get(AI_MATKEY_GLTF_ALPHAMODE, mode) == aiReturn_SUCCESS) {
				std::string_view const name{mode.C_Str()};
				result.alpha = name == "MASK" ? mask : name == "BLEND" ? blend : opaque;
				source.Get(AI_MATKEY_GLTF_ALPHACUTOFF, result.alpha_cutoff);
			} else {
				result.alpha = result.base_color.a < 1.0f ? blend : opaque;
			}
			source.Get(AI_MATKEY_METALLIC_FACTOR, result.metallic);
			// the formats with no roughness of their own (OBJ, FBX, 3DS,
			// Collada) have the Phong shininess, which paints are written
			// with, too; the glTF 2 importer always gives the roughness
			if (source.Get(AI_MATKEY_ROUGHNESS_FACTOR, result.roughness) != aiReturn_SUCCESS) {
				if (float value{}; source.Get(AI_MATKEY_SHININESS, value) == aiReturn_SUCCESS)
					result.roughness = shininess::to_roughness(value);
			}

			// the glTF 2 importer puts the base color texture under both
			// types; other formats have the diffuse one only
			result.base_color_texture = textures.read(source, aiTextureType_BASE_COLOR);
			if (!result.base_color_texture) result.base_color_texture = textures.read(source, aiTextureType_DIFFUSE);
			// glTF 2 only: the other formats have no such packed map; the
			// type is aiTextureType_UNKNOWN up to Assimp 5.4, and one of its
			// own after that, which the key names in either
			if (textures.gltf())
				result.metallic_roughness_texture =
				    textures.read(source, AI_MATKEY_GLTF_PBRMETALLICROUGHNESS_METALLICROUGHNESS_TEXTURE);
			// The glTF 2 importer keeps the occlusion as a light map; in the
			// other formats, a light map is baked lighting, which has no
			// place here. Assimp 5.4 puts the strength under a key of its
			// own, not the one its header names.
			if (textures.gltf()) {
				result.occlusion_texture = textures.read(source, aiTextureType_LIGHTMAP);
				if (source.Get(AI_MATKEY_GLTF_TEXTURE_STRENGTH(aiTextureType_LIGHTMAP, 0), result.occlusion_strength) !=
				    aiReturn_SUCCESS)
					source.Get("$tex.file.strength", aiTextureType_LIGHTMAP, 0, result.occlusion_strength);
			}

			// every format has an emissive color (Ke in an MTL file) and its
			// texture; only glTF 2 has the strength
			if (aiColor3D emissive{}; source.Get(AI_MATKEY_COLOR_EMISSIVE, emissive) == aiReturn_SUCCESS)
				result.emissive = to_glm(emissive);
			source.Get(AI_MATKEY_EMISSIVE_INTENSITY, result.emissive_strength);
			result.emissive_texture = textures.read(source, aiTextureType_EMISSIVE);

			// a normal map in every format (the norm of an MTL file); the
			// bump maps, which are heights, are left out; only glTF 2 has
			// the scale
			result.normal_texture = textures.read(source, aiTextureType_NORMALS);
			source.Get(AI_MATKEY_GLTF_TEXTURE_SCALE(aiTextureType_NORMALS, 0), result.normal_scale);
			return result;
		}

		gfx::light_type to_type(aiLightSourceType type) noexcept {
			switch (type) {
				case aiLightSource_DIRECTIONAL:
					return gfx::light_type::directional;
				case aiLightSource_SPOT:
					return gfx::light_type::spot;
				case aiLightSource_AREA:
					return gfx::light_type::area;
				default:
					break;
			}
			return gfx::light_type::point;
		}

		// The light goes to the first node of its name; Assimp finds it the
		// same way. A light with no node of its name is left out, as there is
		// nothing to place it by.
		void add_light(aiLight const& source, loaded_model& model, std::vector<aiNode const*> const& sources) {
			auto const node = model.find_node(source.mName.C_Str());
			if (!node) return;

			auto const& tags = *sources[*node];
			loaded_model::light result{
			    .name = source.mName.C_Str(),
			    .node = *node,
			    .type = to_type(source.mType),
			    .color = to_glm(source.mColorDiffuse),
			    .range = meta<float>(tags, gltf2::range_key),
			};
			if (result.type == gfx::light_type::spot) {
				result.inner_cone = source.mAngleInnerCone;
				result.outer_cone = source.mAngleOuterCone;
			}
			if (result.type == gfx::light_type::area) {
				result.width = source.mSize.x;
				result.height = source.mSize.y;
				// squares and disks come back as rectangles and ellipses
				// with both sides the same
				auto const shape = meta<int32_t>(tags, gltf2::area_shape_key);
				result.shape = shape == gltf2::area_ellipse ? gfx::area_shape::ellipse : gfx::area_shape::rectangle;
				result.spread = meta<float>(tags, gltf2::area_spread_key).value_or(std::numbers::pi_v<float>);
			}

			model.nodes[*node].lights.push_back(model.lights.size());
			model.lights.push_back(std::move(result));
		}

		// The glTF 2 importer names an unnamed node after its place in the
		// file, e.g. "nodes[0]"
		bool is_generated_gltf_name(std::string_view name) noexcept {
			static constexpr std::string_view prefix{"nodes["};
			if (!name.starts_with(prefix) || !name.ends_with(']')) return false;
			auto const index = name.substr(prefix.size(), name.size() - prefix.size() - 1);
			return !index.empty() && index.find_first_not_of("0123456789") == std::string_view::npos;
		}

		// The name of the scene, unless it is the default one, then the name
		// of the root node, unless Assimp made the root up. An unnamed root
		// with a single child (the one the exporter adds) gives way to the
		// name of that child.
		std::string title_of(aiScene const& scene) {
			std::string_view const scene_name{scene.mName.C_Str()};
			if (!scene_name.empty() && scene_name != "Scene") return std::string{scene_name};
			auto const& root = *scene.mRootNode;
			std::string_view const root_name{root.mName.C_Str()};
			if (root_name == "ROOT") return {};
			if (!is_generated_gltf_name(root_name)) return std::string{root_name};
			if (root.mNumChildren != 1) return {};
			std::string_view const child_name{root.mChildren[0]->mName.C_Str()};
			if (is_generated_gltf_name(child_name)) return {};
			return std::string{child_name};
		}

		// glTF 2 names its files with URIs
		bool is_gltf2(std::filesystem::path const& path) {
			auto ext = as_str(path.extension().u8string());
			for (auto& c : ext) {
				if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
			}
			return ext == ".gltf" || ext == ".glb";
		}
	}  // namespace

	import_error::import_error(std::string const& message, std::vector<source_file> sources)
	    : std::runtime_error{message}, sources_{std::make_shared<std::vector<source_file> const>(std::move(sources))} {}

	imported_model import_model(std::filesystem::path const& path) {
		// the model itself comes first, whatever Assimp does with it
		sources::file_list files{};
		{
			std::error_code ec{};
			files.add(path, std::filesystem::is_regular_file(path, ec));
		}

		Assimp::Importer importer{};
		gltf2::register_importer(importer);
		importer.SetPropertyBool(AI_CONFIG_FBX_CONVERT_TO_M, true);
		// owned by the importer from now on
		importer.SetIOHandler(new sources::recording_io_system{files});
		// from here on: what the importer was set up with is ours, and so
		// are the warnings of Assimp's debug build about the extensions
		// both glTF importers read
		std::vector<log_line> log{};
		import_log::capture const logging{log};

		// Assimp takes the path as UTF-8 (see export_scene)
		auto const path_u8 = as_str(path.u8string());
		// The glTF 2 importer turns V upside down, to the bottom-left origin
		// of Assimp; FlipUVs takes every format back to the top-left origin
		// of glTF 2, where the first row of an image is.
		auto const* scene = importer.ReadFile(path_u8, aiProcess_Triangulate | aiProcess_GenNormals |
		                                                   aiProcess_FlipUVs | aiProcess_ValidateDataStructure);
		if (!scene || !scene->mRootNode) {
			throw import_error(std::format("cannot read {}: {}", path_u8, importer.GetErrorString()),
			                   std::move(files).take());
		}

		imported_model result{};
		auto& model = result.model;

		auto const model_dir = std::filesystem::absolute(path).parent_path();
		sources::add_textures(*scene, model_dir, is_gltf2(path), files);
		result.sources = std::move(files).take();

		std::vector<aiNode const*> sources{};
		add_nodes(*scene->mRootNode, model, sources);
		model.title = title_of(*scene);

		model.meshes.reserve(scene->mNumMeshes);
		for (unsigned index = 0; index < scene->mNumMeshes; ++index)
			model.meshes.push_back(to_mesh(*scene->mMeshes[index]));
		texture_reader textures{*scene, model_dir, is_gltf2(path), model.images};
		model.materials.reserve(scene->mNumMaterials);
		for (unsigned index = 0; index < scene->mNumMaterials; ++index)
			model.materials.push_back(to_material(*scene->mMaterials[index], textures));
		// the tangents the file does not have, for the meshes with a normal
		// texture, from the texture coordinates it is read with
		for (auto& mesh : model.meshes) {
			if (!mesh.tangents.empty() || mesh.material >= model.materials.size()) continue;
			if (auto const& normal = model.materials[mesh.material].normal_texture)
				mesh.tangents = tangents::generate(mesh, normal->uv_set);
		}
		for (unsigned index = 0; index < scene->mNumLights; ++index)
			add_light(*scene->mLights[index], model, sources);

		gfx::interactions::active_objects declared{};
		if (auto const* found = gltf2::interactions_of(importer, scene)) {
			declared = found->objects;
			result.notes = found->notes;
		}
		std::vector<std::string> light_names{};
		light_names.reserve(model.lights.size());
		for (auto const& light : model.lights)
			light_names.push_back(light.name);
		model.resolve(gfx::interactions::load(declared, light_names));

		result.log = std::move(log);
		return result;
	}
}  // namespace pyxel::io
