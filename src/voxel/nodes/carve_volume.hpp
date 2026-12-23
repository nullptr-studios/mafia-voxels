/**
 * @file carve_volume.hpp
 * @author Xein
 * @date 26 Sep 2026
 */

#pragma once

#include "voxel_volume.hpp"

#include <toast/types.hpp>

namespace voxel {

class [[ToastNode, Icon("BoxOccluder")]] VOXEL_API CarveVolume : public VoxelVolume {
public:
	[[nodiscard]]
	auto kind() const noexcept -> PieceKind override {
		return PieceKind::carve;
	}
};

}
