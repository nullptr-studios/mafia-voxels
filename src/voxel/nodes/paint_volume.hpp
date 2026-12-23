/**
 * @file paint_volume.hpp
 * @author Xein
 * @date 26 Sep 2026
 */

#pragma once

#include "voxel_volume.hpp"

#include <toast/types.hpp>

namespace voxel {

class [[ToastNode, Icon("Blend")]] VOXEL_API PaintVolume : public VoxelVolume {
public:
	[[nodiscard]]
	auto kind() const noexcept -> PieceKind override {
		return PieceKind::paint;
	}

	[[nodiscard]]
	auto writeMode() const noexcept -> voxel::WriteMode override {
		return voxel::WriteMode::solid_only;
	}
};

}
