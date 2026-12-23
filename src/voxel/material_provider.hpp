/**
 * @file material_provider.hpp
 * @author Xein
 * @date 7 Dec 2026
 * @api VOXEL_API
 */

#pragma once

#include <string_view>
#include <toast/types.hpp>
#include <toast/uid.hpp>
#include <voxel/palette.hpp>

namespace voxel {

struct IMaterialProvider {
	static constexpr std::string_view service_name = "voxel.material_provider";

	virtual ~IMaterialProvider() = default;

	virtual auto readPhysicsMaterial(toast::UID uid, PhysicalMaterial& out) -> bool = 0;

	virtual auto readDestructionMaterial(toast::UID uid, PhysicalMaterial& out) -> bool = 0;
};

}
