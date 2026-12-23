/**
 * @file vox_intermediates.hpp
 * @author dario
 * @date 12/09/2026
 */

#pragma once

#include "voxel/assets/vox_import.hpp"

#include <cstdint>
#include <filesystem>
#include <string>
#include <toast/export.hpp>
#include <toast/types.hpp>
#include <vector>

namespace voxel {

struct VoxIntermediateModel {
	std::string file_name;

	u32 model = 0;

	u32 solid_voxels = 0;
};

struct VoxIntermediates {
	std::string base_name;

	std::vector<VoxIntermediateModel> models;

	std::string palette_file_name;

	std::string manifest_file_name;

	std::vector<std::string> warnings;
};

[[nodiscard]]
VOXEL_API auto writeVoxIntermediates(const std::filesystem::path& source, const std::filesystem::path& out_dir, u64 palette_uid)
    -> VoxIntermediates;

VOXEL_API void voxManifestToPrefab(const std::filesystem::path& manifest_path, const std::filesystem::path& out_path);

}
