#include "voxel/assets/vox_intermediates.hpp"
#include "voxel/assets/voxel_model.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <random>
#include <sstream>
#include <toast/assets/assets.hpp>
#include <toast/log.hpp>

namespace voxel {

namespace {

namespace fs = std::filesystem;

class TempDir {
public:
	TempDir() {
		std::random_device random;
		m_path = fs::temp_directory_path() / ("toast_vox_import_" + std::to_string(random()) + std::to_string(random()));
		fs::create_directories(m_path);
	}

	~TempDir() {
		std::error_code ignored;
		fs::remove_all(m_path, ignored);
	}

	TempDir(const TempDir&) = delete;
	auto operator=(const TempDir&) -> TempDir& = delete;

	[[nodiscard]]
	auto path() const -> const fs::path& {
		return m_path;
	}

private:
	fs::path m_path;
};

[[nodiscard]]
auto readText(const fs::path& path) -> std::string {
	std::ifstream file(path, std::ios::binary);
	std::ostringstream out;
	out << file.rdbuf();
	return out.str();
}

void replaceAll(std::string& text, const std::string& from, const std::string& to) {
	for (usize at = text.find(from); at != std::string::npos; at = text.find(from, at + to.size())) {
		text.replace(at, from.size(), to);
	}
}

[[nodiscard]]
auto uidOfFile(const fs::path& dest, std::string_view type, bool staging) -> toast::UID {
	if (!staging && assets::isReady() && fs::exists(dest)) {
		const auto found = assets::findByName(dest.filename().string(), type);
		if (!found.empty()) {
			return found.front();
		}
	}
	return toast::UID::make();
}

[[nodiscard]]
auto filesWithExtension(const fs::path& dir, std::string_view extension) -> std::vector<fs::path> {
	std::vector<fs::path> out;
	for (const auto& entry : fs::directory_iterator(dir)) {
		if (entry.is_regular_file() && entry.path().extension() == extension) {
			out.push_back(entry.path());
		}
	}
	std::ranges::sort(out);
	return out;
}

}

auto VoxelModel::import(assets::ImportContext& ctx, const ImportSettings& settings) -> assets::ImportResult {
	try {
		const std::string name = ctx.source.stem().string();
		fs::path dest = ctx.dest_dir;
		if (settings.create_subfolder && dest.filename() != name) {
			dest /= name;
		}
		fs::create_directories(dest);

		const fs::path palette_dest = dest / (name + ".tpal");
		const bool palette_existed = fs::exists(palette_dest);
		// palette uid must exist before the models are written
		const toast::UID palette_uid = uidOfFile(palette_dest, "voxel_palette", ctx.staging);

		ctx.report(0.0F, "Reading " + ctx.source.filename().string());
		const TempDir temp;
		const VoxIntermediates result = writeVoxIntermediates(ctx.source, temp.path(), palette_uid.data());
		for (const std::string& warning : result.warnings) {
			TOAST_WARN("Voxel", "vox import: {}", warning);
		}

		const std::vector<fs::path> models = filesWithExtension(temp.path(), ".tvox");
		const std::vector<fs::path> manifests = filesWithExtension(temp.path(), ".json");
		const std::vector<fs::path> palettes = filesWithExtension(temp.path(), ".tpal");
		if (manifests.empty()) {
			return assets::ImportResult::failure("the import produced no manifest for " + ctx.source.string());
		}

		std::vector<std::pair<std::string, toast::UID>> model_uids;
		for (usize i = 0; i < models.size(); ++i) {
			ctx.report(0.2F + 0.5F * static_cast<f32>(i) / static_cast<f32>(models.size()), "Voxel model " + models[i].stem().string());
			const fs::path to = dest / models[i].filename();
			const toast::UID uid = uidOfFile(to, "voxel_model", ctx.staging);
			fs::copy_file(models[i], to, fs::copy_options::overwrite_existing);
			model_uids.emplace_back(models[i].filename().string(), uid);
			ctx.wrote(to, "voxel_model", uid);
		}

		const bool has_palette = !palettes.empty();
		if (settings.import_palette && has_palette) {
			if (palette_existed) {
				TOAST_INFO("Voxel", "keeping the existing palette {}.tpal, a reimport would discard its material assignments", name);
			} else {
				fs::copy_file(palettes.front(), palette_dest, fs::copy_options::overwrite_existing);
				ctx.wrote(palette_dest, "voxel_palette", palette_uid);
			}
		}
		ctx.report(0.8F, "Palette");

		if (settings.generate_prefab) {
			std::string json = readText(manifests.front());
			for (const auto& [file_name, uid] : model_uids) {
				replaceAll(json, "\"" + file_name + "\"", "\"" + uid.get() + "\"");
			}
			if (has_palette) {
				replaceAll(json, "\"" + palettes.front().filename().string() + "\"", "\"" + palette_uid.get() + "\"");
			}
			std::ofstream(manifests.front(), std::ios::binary | std::ios::trunc) << json;

			const fs::path prefab = dest / (name + ".tnode");
			voxManifestToPrefab(manifests.front(), prefab);
			ctx.wrote(prefab, "node", uidOfFile(prefab, "node", ctx.staging));
		}
		ctx.report(1.0F, "Done");
		return assets::ImportResult::success();
	} catch (const std::exception& e) { return assets::ImportResult::failure(std::string("vox import failed: ") + e.what()); }
}

}
