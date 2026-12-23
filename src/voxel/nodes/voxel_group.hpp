/**
 * @file voxel_group.hpp
 * @author Xein
 * @date 26 Sep 2026
 */

#pragma once

#include "voxel.hpp"

#include <toast/types.hpp>

namespace voxel {

class [[ToastNode, Icon("Container"), Color("Magenta")]] VOXEL_API VoxelGroup : public Voxel {
public:
	[[nodiscard, Reflect]]
	auto getShape() -> toast::Box<toast::Node>;

	[[nodiscard, Reflect]]
	auto mergesVolumes() const noexcept -> bool {
		return m_merge_volumes;
	}

protected:
	void updateInspectorMessages() override;

	[[Reflect, Name("Merge Volumes")]]
	bool m_merge_volumes = false;
};

}
