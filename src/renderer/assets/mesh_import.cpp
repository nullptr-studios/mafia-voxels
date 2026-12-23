#include "renderer/assets/gltf_importer.hpp"
#include "renderer/assets/mesh.hpp"

#include <algorithm>
#include <chrono>
#include <fstream>
#include <map>
#include <nlohmann/json.hpp>
#include <random>
#include <set>
#include <sstream>
#include <toast/assets/assets.hpp>
#include <toast/log.hpp>
#include <toast/uid.hpp>

namespace renderer {

namespace {

namespace fs = std::filesystem;

constexpr std::array<std::string_view, 4> k_linear_slots {"gNormal", "gMetallicMap", "gRoughnessMap", "gOcclusionMap"};

auto readText(const fs::path& path) -> std::string {
	std::ifstream file(path, std::ios::binary);
	std::stringstream buffer;
	buffer << file.rdbuf();
	return buffer.str();
}

void writeText(const fs::path& path, const std::string& text) {
	std::ofstream file(path, std::ios::binary);
	file << text;
}

auto replaceAll(std::string text, const std::string& from, const std::string& to) -> std::string {
	if (from.empty()) {
		return text;
	}
	for (usize at = text.find(from); at != std::string::npos; at = text.find(from, at + to.size())) {
		text.replace(at, from.size(), to);
	}
	return text;
}

auto collectLinearTextures(const std::vector<fs::path>& materials) -> std::set<std::string> {
	std::set<std::string> linear;
	for (const auto& material : materials) {
		const std::string text = readText(material);
		for (const auto slot : k_linear_slots) {
			const auto header = text.find("[" + std::string(slot) + "]");
			if (header == std::string::npos) {
				continue;
			}
			const auto key = text.find("texture", header);
			if (key == std::string::npos) {
				continue;
			}
			const auto line_end = text.find('\n', key);
			const std::string line = text.substr(key, line_end == std::string::npos ? std::string::npos : line_end - key);
			const auto open = line.find_first_of("'\"");
			if (open == std::string::npos) {
				continue;
			}
			const auto close = line.find(line[open], open + 1);
			if (close == std::string::npos || close <= open + 1) {
				continue;
			}
			linear.insert(line.substr(open + 1, close - open - 1));
		}
	}
	return linear;
}

auto replaceTextureNames(std::string toml, const std::map<std::string, toast::UID>& uids) -> std::string {
	for (const auto& [name, uid] : uids) {
		toml = replaceAll(std::move(toml), "'" + name + "'", "'" + uid.get() + "'");
		toml = replaceAll(std::move(toml), "\"" + name + "\"", "\"" + uid.get() + "\"");
	}
	return toml;
}

void patchScene(
    nlohmann::json& node, const std::map<std::string, toast::UID>& meshes, const std::map<std::string, toast::UID>& materials,
    const std::map<std::string, toast::UID>& skeletons, const std::map<std::string, toast::UID>& animations
) {
	const auto lookup = [](const std::map<std::string, toast::UID>& table,
	                       const nlohmann::json& name) -> std::optional<std::string> {
		if (!name.is_string()) {
			return std::nullopt;
		}
		const auto it = table.find(name.get<std::string>());
		return it != table.end() ? std::optional<std::string> {it->second.get()} : std::nullopt;
	};

	const std::string type = node.value("type", "");
	if (node.contains("params") && node["params"].is_object()) {
		auto& params = node["params"];
		if (type == "renderer::MeshNode") {
			if (const auto uid = lookup(meshes, params.value("mesh", nlohmann::json {}))) {
				params["mesh"] = *uid;
			}
			if (const auto uid = lookup(materials, params.value("material", nlohmann::json {}))) {
				params["material"] = *uid;
			}
		} else if (type == "renderer::AnimationPlayer" || type == "renderer::SkeletalNode") {
			if (const auto uid = lookup(skeletons, params.value("skeleton", nlohmann::json {}))) {
				params["skeleton"] = *uid;
			}
			// clips the import left out have no uid and drop out of the list
			if (params.contains("clips") && params["clips"].is_array()) {
				nlohmann::json clips = nlohmann::json::array();
				for (const auto& clip : params["clips"]) {
					if (const auto uid = lookup(animations, clip)) {
						clips.push_back(*uid);
					}
				}
				params["clips"] = std::move(clips);
			}
		}
	}

	if (node.contains("children") && node["children"].is_array()) {
		for (auto& child : node["children"]) {
			patchScene(child, meshes, materials, skeletons, animations);
		}
	}
}

void dropNodes(nlohmann::json& node, const std::set<std::string>& types) {
	if (!node.contains("children") || !node["children"].is_array()) {
		return;
	}
	nlohmann::json kept = nlohmann::json::array();
	for (auto& child : node["children"]) {
		if (!types.contains(child.value("type", ""))) {
			kept.push_back(std::move(child));
		}
	}
	node["children"] = std::move(kept);
	for (auto& child : node["children"]) {
		dropNodes(child, types);
	}
}

auto makeTempDir() -> fs::path {
	std::random_device random;
	const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
	return fs::temp_directory_path() / ("toast_gltf_" + std::to_string(stamp) + "_" + std::to_string(random()));
}

struct TempDir {
	fs::path path = makeTempDir();

	~TempDir() {
		std::error_code ec;
		fs::remove_all(path, ec);
	}
};

auto filesWithExtension(const fs::path& dir, std::string_view extension) -> std::vector<fs::path> {
	std::vector<fs::path> out;
	std::error_code ec;
	for (const auto& entry : fs::directory_iterator(dir, ec)) {
		if (entry.is_regular_file() && entry.path().extension() == extension) {
			out.push_back(entry.path());
		}
	}
	std::ranges::sort(out);
	return out;
}

}

auto Mesh::import(assets::ImportContext& ctx, const ImportSettings& settings) -> assets::ImportResult {
	TempDir temp;
	std::error_code ec;
	fs::create_directories(temp.path, ec);

	ctx.report(0.0F, "Reading " + ctx.source.filename().string());
	try {
		generateIntermediates(ctx.source, temp.path);
	} catch (const std::exception& error) {
		return assets::ImportResult::failure(std::string("glTF import failed: ") + error.what());
	}

	const auto meshes = filesWithExtension(temp.path, ".tmesh");
	if (meshes.empty() && filesWithExtension(temp.path, ".json").empty()) {
		return assets::ImportResult::failure("the glTF produced nothing, the editor log has the reason");
	}

	fs::path dest = ctx.dest_dir;
	const std::string name = ctx.source.stem().string();
	if (settings.create_subfolder && dest.filename().string() != name) {
		dest /= name;
	}
	fs::create_directories(dest, ec);

	std::map<std::string, toast::UID> mesh_uids;
	std::map<std::string, toast::UID> texture_uids;
	std::map<std::string, toast::UID> material_uids;
	std::map<std::string, toast::UID> animation_uids;
	std::map<std::string, toast::UID> skeleton_uids;

	const auto copyOut =
	    [&](const fs::path& from, std::string_view extension, std::string_view type, std::map<std::string, toast::UID>& uids) {
		    const std::string stem = from.stem().string();
		    const fs::path to = dest / (stem + std::string(extension));
		    fs::copy_file(from, to, fs::copy_options::overwrite_existing, ec);
		    if (ec) {
			    return false;
		    }
		    const toast::UID uid = toast::UID::make();
		    uids[stem] = uid;
		    ctx.wrote(to, std::string(type), uid);
		    return true;
	    };

	for (const auto& mesh : meshes) {
		if (!copyOut(mesh, ".tmesh", "mesh", mesh_uids)) {
			return assets::ImportResult::failure("cannot write " + mesh.filename().string() + ": " + ec.message());
		}
	}
	ctx.report(0.2F, "Meshes written");

	const auto materials = settings.import_materials ? filesWithExtension(temp.path, ".tmat") : std::vector<fs::path> {};
	std::vector<fs::path> textures;
	if (settings.import_textures) {
		for (const char* extension : {".png", ".jpg", ".ktx2"}) {
			for (auto& texture : filesWithExtension(temp.path, extension)) {
				textures.push_back(std::move(texture));
			}
		}
	}

	const auto linear = collectLinearTextures(materials);
	for (usize i = 0; i < textures.size(); ++i) {
		const auto& texture = textures[i];
		const std::string stem = texture.stem().string();
		ctx.report(0.2F + 0.4F * static_cast<f32>(i) / static_cast<f32>(textures.size()), "Texture " + stem);

		if (texture.extension() == ".ktx2") {
			if (!copyOut(texture, ".ktx2", "texture", texture_uids)) {
				return assets::ImportResult::failure("cannot write " + texture.filename().string() + ": " + ec.message());
			}
			continue;
		}

		assets::ImportContext texture_ctx;
		texture_ctx.source = texture;
		texture_ctx.dest_dir = dest;
		texture_ctx.source_uri = ctx.source_uri;
		Texture::ImportSettings texture_settings;
		texture_settings.generate_mipmaps = settings.texture_generate_mipmaps;
		texture_settings.compression = settings.texture_compression;
		texture_settings.max_resolution = settings.texture_max_resolution;
		texture_settings.super_compression = settings.texture_super_compression;
		if (linear.contains(stem)) {
			texture_settings.color_space = TextureColorSpace::linear;
		}
		if (const auto result = Texture::import(texture_ctx, texture_settings); !result.ok) {
			TOAST_WARN("Assets", "texture {} of {} was skipped: {}", stem, ctx.source.filename().string(), result.error);
			continue;
		}
		const toast::UID uid = toast::UID::make();
		texture_uids[stem] = uid;
		for (const auto& output : texture_ctx.outputs) {
			ctx.wrote(output.path, output.type, uid);
		}
	}

	for (const auto& material : materials) {
		const std::string stem = material.stem().string();
		const fs::path to = dest / (stem + ".tmat");
		writeText(to, replaceTextureNames(readText(material), texture_uids));
		const toast::UID uid = toast::UID::make();
		material_uids[stem] = uid;
		ctx.wrote(to, "material", uid);
	}
	ctx.report(0.7F, "Materials written");

	if (settings.import_animations) {
		for (const auto& animation : filesWithExtension(temp.path, ".tanim")) {
			copyOut(animation, ".tanim", "animation", animation_uids);
		}
	}
	for (const auto& skeleton : filesWithExtension(temp.path, ".tskel")) {
		copyOut(skeleton, ".tskel", "skeleton", skeleton_uids);
	}

	if (settings.generate_prefab) {
		std::set<std::string> dropped;
		if (!settings.import_cameras) {
			dropped.insert("renderer::Camera");
		}
		if (!settings.import_lights) {
			for (const char* light :
			     {"renderer::DirectionalLight", "renderer::PointLight", "renderer::Spotlight", "renderer::AmbientLight"}) {
				dropped.insert(light);
			}
		}

		for (const auto& scene : filesWithExtension(temp.path, ".json")) {
			nlohmann::json json;
			try {
				json = nlohmann::json::parse(readText(scene));
			} catch (const std::exception& error) {
				return assets::ImportResult::failure("cannot read the scene " + scene.filename().string() + ": " + error.what());
			}
			patchScene(json, mesh_uids, material_uids, skeleton_uids, animation_uids);
			dropNodes(json, dropped);

			const fs::path to = dest / (scene.stem().string() + ".tnode");
			try {
				jsonToTnode(json, to);
			} catch (const std::exception& error) {
				return assets::ImportResult::failure("cannot write " + to.filename().string() + ": " + error.what());
			}
			ctx.wrote(to, "node", toast::UID::make());
		}
	}

	ctx.report(1.0F, "Done");
	return assets::ImportResult::success();
}

}
