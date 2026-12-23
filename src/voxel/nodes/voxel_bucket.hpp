/**
 * @file voxel_bucket.hpp
 * @author Xein
 * @date 26 Sep 2026
 */

#pragma once

#include "voxel.hpp"

#include <cstdint>
#include <toast/types.hpp>

namespace voxel {

class [[ToastNode, Icon("Bucket"), Color("Magenta")]] VOXEL_API VoxelBucket : public Voxel {
public:
	[[nodiscard, Reflect]]
	auto getId() const noexcept -> int {
		return id;
	}

	[[Reflect]]
	void setId(int value) noexcept {
		id = value;
	}

	[[nodiscard, Reflect]]
	auto getShape() -> toast::Box<toast::Node>;

	[[nodiscard]]
	auto colorId() const noexcept -> u8;

protected:
	void updateInspectorMessages() override;

	[[Reflect, Name("Color")]]
	int id = 1;
};

}
