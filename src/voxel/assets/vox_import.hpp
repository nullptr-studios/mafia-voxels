/**
 * @file vox_import.hpp
 * @author dario
 * @date 12/09/2026
 */

#pragma once

#include <cstdint>
#include <glm/glm.hpp>
#include <optional>
#include <span>
#include <string>
#include <toast/export.hpp>
#include <toast/types.hpp>
#include <vector>
#include <voxel/brick_pool.hpp>
#include <voxel/palette.hpp>
#include <voxel/stamp.hpp>
#include <voxel/voxel_volume.hpp>

namespace voxel {

inline constexpr u32 k_vox_max_dim = 256;

struct VoxVoxel {
	u8 x = 0;
	u8 y = 0;
	u8 z = 0;

	u8 palette_index = 0;
};

struct VoxModel {
	glm::uvec3 dims {0};
	std::vector<VoxVoxel> voxels;
};

struct VoxTransform {
	voxel::LatticeOrientation orientation;
	glm::ivec3 translation {0};

	[[nodiscard]]
	auto operator==(const VoxTransform&) const noexcept -> bool = default;
};

struct VoxNode {
	std::string name;

	VoxTransform local;

	bool hidden = false;

	std::vector<u32> children;

	std::optional<u32> model;
};

struct VoxScene {
	std::vector<VoxModel> models;

	std::vector<VoxNode> nodes;

	voxel::Palette palette;

	std::vector<std::string> warnings;
};

[[nodiscard]]
VOXEL_API auto voxOrientationFromByte(u8 rotation) -> std::optional<voxel::LatticeOrientation>;

[[nodiscard]]
VOXEL_API auto voxOrientationToByte(const voxel::LatticeOrientation& orientation) -> u8;

[[nodiscard]]
VOXEL_API auto composeVoxTransforms(const VoxTransform& parent, const VoxTransform& local) -> VoxTransform;

[[nodiscard]]
VOXEL_API auto voxPlacementOf(const VoxTransform& world, glm::uvec3 model_dims) -> voxel::LatticePlacement;

struct VoxPlacement {
	u32 model = 0;
	std::string name;
	bool hidden = false;
	voxel::LatticePlacement placement;
};

[[nodiscard]]
VOXEL_API auto flattenVoxScene(const VoxScene& scene) -> std::vector<VoxPlacement>;

[[nodiscard]]
VOXEL_API auto buildVoxVolume(const VoxModel& model, voxel::BrickPool& pool) -> std::optional<voxel::Volume>;

[[nodiscard]]
VOXEL_API auto importVox(std::span<const u8> data) -> VoxScene;

}
