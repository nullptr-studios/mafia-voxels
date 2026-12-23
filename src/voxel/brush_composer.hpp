/**
 * @file brush_composer.hpp
 * @author Xein
 * @date 29 Oct 2026
 */

#pragma once

#include <memory>
#include <toast/export.hpp>
#include <toast/types.hpp>
#include <toast/uid.hpp>

namespace voxel {
class VoxelModel;
}

namespace voxel {
class ProceduralVoxel;
}

namespace voxel {

[[nodiscard]]
VOXEL_API auto isBrushPrefab(const assets::Prefab& prefab) -> bool;

[[nodiscard]]
VOXEL_API auto composeBrushTree(voxel::ProceduralVoxel& brush) -> std::unique_ptr<voxel::VoxelModel>;

[[nodiscard]]
VOXEL_API auto brushModel(const assets::Prefab& prefab, toast::UID uid) -> const voxel::VoxelModel*;

VOXEL_API void invalidateBrushes() noexcept;

}
